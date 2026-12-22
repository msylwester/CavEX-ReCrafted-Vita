/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Vita process setup: memory sizes, clocks, data folder, log, threads. */
#include <errno.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/sysmodule.h>

#include <debugScreen.h>

#include "boot.h"

/* Read by the SDK's startup code. The app asks for the 365 MB memory mode
 * (ATTRIBUTE2 in vita/CMakeLists.txt); vitaGL takes what this heap leaves. */
int _newlib_heap_size_user = 192 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;

#define DATA_DIR "ux0:data/cavex-recrafted"
#define STAMP_FILE DATA_DIR "/.installed-build"
#define COPY_BUFFER (256 * 1024)

/* newlib declares it, but the SDK's libc has no definition. */
int posix_memalign(void** out, size_t alignment, size_t size) {
	void* p = memalign(alignment, size);
	if(!p)
		return ENOMEM;
	*out = p;
	return 0;
}

static void* s_copy_buffer;

static bool copy_file(const char* from, const char* to) {
	SceUID in = sceIoOpen(from, SCE_O_RDONLY, 0);
	if(in < 0)
		return false;
	SceUID out = sceIoOpen(to, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
	if(out < 0) {
		sceIoClose(in);
		return false;
	}
	bool ok = true;
	for(;;) {
		int n = sceIoRead(in, s_copy_buffer, COPY_BUFFER);
		if(n <= 0) {
			ok = n == 0;
			break;
		}
		if(sceIoWrite(out, s_copy_buffer, n) != n) {
			ok = false;
			break;
		}
	}
	sceIoClose(in);
	if(sceIoClose(out) < 0)
		ok = false;
	return ok;
}

static bool copy_tree(const char* from, const char* to) {
	SceUID dir = sceIoDopen(from);
	if(dir < 0)
		return false;
	sceIoMkdir(to, 0777); /* already there on an update */
	bool ok = true;
	SceIoDirent entry;
	memset(&entry, 0, sizeof(entry));
	int more;
	while(ok && (more = sceIoDread(dir, &entry)) > 0) {
		char a[512], b[512];
		int na = snprintf(a, sizeof(a), "%s/%s", from, entry.d_name);
		int nb = snprintf(b, sizeof(b), "%s/%s", to, entry.d_name);
		if(na >= (int)sizeof(a) || nb >= (int)sizeof(b))
			ok = false;
		else if(SCE_S_ISDIR(entry.d_stat.st_mode))
			ok = copy_tree(a, b);
		else
			ok = copy_file(a, b);
		if(!ok)
			psvDebugScreenPrintf("Could not copy %s\n", a);
		memset(&entry, 0, sizeof(entry));
	}
	sceIoDclose(dir);
	return ok && more == 0;
}

static bool stamp_matches(const char* build_id) {
	char have[128] = {0};
	SceUID f = sceIoOpen(STAMP_FILE, SCE_O_RDONLY, 0);
	if(f < 0)
		return false;
	int n = sceIoRead(f, have, sizeof(have) - 1);
	sceIoClose(f);
	return n > 0 && strcmp(have, build_id) == 0;
}

static bool stamp_write(const char* build_id) {
	SceUID f = sceIoOpen(STAMP_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC,
						 0777);
	if(f < 0)
		return false;
	int len = (int)strlen(build_id);
	bool ok = sceIoWrite(f, build_id, len) == len;
	return sceIoClose(f) >= 0 && ok;
}

/* The engine reads and writes one folder through relative paths, and app0: is
 * read-only, so the shipped files are copied to ux0:data once per build.
 * Only files the VPK ships are written: worlds, config.json, stats, skins and
 * imported packs are never touched. */
static bool install_data(const char* build_id) {
	static const char* const trees[]
		= {"assets", "packs", "texturepacks", "resources"};
	if(stamp_matches(build_id))
		return true;
	psvDebugScreenPrintf("Copying game files to " DATA_DIR "...\n");
	s_copy_buffer = malloc(COPY_BUFFER);
	if(!s_copy_buffer)
		return false;
	bool ok = true;
	for(size_t k = 0; ok && k < sizeof(trees) / sizeof(*trees); k++) {
		char from[64], to[128];
		snprintf(from, sizeof(from), "app0:%s", trees[k]);
		snprintf(to, sizeof(to), DATA_DIR "/%s", trees[k]);
		psvDebugScreenPrintf("  %s\n", trees[k]);
		ok = copy_tree(from, to);
	}
	ok = ok && copy_file("app0:config_vita.json", DATA_DIR "/config_vita.json");
	free(s_copy_buffer);
	s_copy_buffer = NULL;
	return ok && stamp_write(build_id);
}

static bool file_exists(const char* path) {
	SceIoStat st;
	return sceIoGetstat(path, &st) >= 0;
}

static bool fail(const char* message) {
	psvDebugScreenPrintf("\n%s\n\nPress X to exit.\n", message);
	SceCtrlData pad;
	do {
		memset(&pad, 0, sizeof(pad));
		sceKernelDelayThread(50 * 1000);
		sceCtrlPeekBufferPositive(0, &pad, 1);
	} while(!(pad.buttons & SCE_CTRL_CROSS));
	psvDebugScreenFinish();
	return false;
}

/* Multiplayer is optional, so a failure here is only logged. */
static void network_init(void) {
	static uint8_t memory[1024 * 1024];
	if(sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0) {
		printf("[vita] network module not loaded\n");
		return;
	}
	SceNetInitParam param = {.memory = memory, .size = sizeof(memory)};
	int net = sceNetInit(&param);
	int ctl = sceNetCtlInit();
	printf("[vita] network init: net 0x%08x ctl 0x%08x\n", (unsigned)net,
		   (unsigned)ctl);
}

bool vita_boot(const char* build_id) {
	scePowerSetArmClockFrequency(444);
	scePowerSetBusClockFrequency(222);
	scePowerSetGpuClockFrequency(222);
	scePowerSetGpuXbarClockFrequency(166);
	/* Core 0 belongs to the main thread; vita_thread_configure places the
	 * rest. The fourth core is reserved for the system. */
	sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),
										 SCE_KERNEL_CPU_MASK_USER_0);

	psvDebugScreenInit();
	psvDebugScreenPrintf("CavEX: ReCrafted for PS Vita\n%s\n\n", build_id);

	if(!file_exists("ur0:/data/libshacccg.suprx"))
		return fail("The shader compiler is missing:\n"
					"  ur0:data/libshacccg.suprx\n\n"
					"Install it with ShaRKBR33D or by hand, then start again.");

	sceIoMkdir("ux0:data", 0777);
	sceIoMkdir(DATA_DIR, 0777);
	if(!install_data(build_id))
		return fail("The game files could not be copied to\n"
					"  " DATA_DIR "\n\nCheck the free space on ux0:.");
	if(chdir(DATA_DIR) != 0)
		return fail("Cannot open " DATA_DIR ".");

	/* New logs on every start. Line-buffered, so a crash keeps what was printed. */
	if(freopen("cavex.log", "w", stdout))
		setvbuf(stdout, NULL, _IOLBF, 1024);
	if(freopen("cavex-errors.log", "w", stderr))
		setvbuf(stderr, NULL, _IOLBF, 1024);
	printf("[vita] build %s, clocks: cpu %d bus %d gpu %d\n", build_id,
		   scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
		   scePowerGetGpuClockFrequency());
	network_init();

	psvDebugScreenPrintf("Starting...\n");
	psvDebugScreenFinish(); /* vitaGL takes over the display */
	return true;
}

void vita_thread_configure(unsigned char priority) {
	SceUID self = sceKernelGetThreadId();
	/* server_tick_pacing.h's SERVER_THREAD_PRIORITY is 63: the world tick gets
	 * core 1. Meshing (32), music (48) and disk work (64) share core 2. */
	int mask = priority == 63 ? SCE_KERNEL_CPU_MASK_USER_1
							  : SCE_KERNEL_CPU_MASK_USER_2;
	/* Vita: a lower number runs first, 160 is the default. Threads of equal
	 * priority are not time-sliced, so keep the engine's order. */
	int vita_priority = 176 - (priority > 127 ? 127 : priority) / 2;
	int a = sceKernelChangeThreadCpuAffinityMask(self, mask);
	int b = sceKernelChangeThreadPriority(self, vita_priority);
	if(a < 0 || b < 0)
		printf("[vita] thread setup failed: affinity 0x%08x priority 0x%08x\n",
			   (unsigned)a, (unsigned)b);
}
