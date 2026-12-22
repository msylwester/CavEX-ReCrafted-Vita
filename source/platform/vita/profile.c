/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <vitaGL.h>

#include "../../chunk_mesher.h"
#include "../watchdog.h"
#include "boot.h"
#include "profile.h"

_Static_assert(WDM_MAX <= VITA_PROFILE_DRAW
				   && VITA_PROFILE_DRAW + WDB_MAX <= VITA_PROFILE_SWAP,
			   "the section numbers overlap");

static const char* const names[VITA_PROFILE_SECTIONS] = {
	[WDM_IDLE] = "other",
	[WDM_CLIN_UPDATE] = "network",
	[WDM_CLIENT_TICK] = "tick",
	[WDM_PRERENDER] = "visibility",
	[WDM_LIGHTING] = "light",
	[WDM_LOD] = "lod",
	[WDM_BUILD_CHUNKS] = "send meshes",
	[WDM_SCREEN_UPDATE] = "screen",
	[WDM_GFX_FLIP] = "flip",
	[WDM_MESH_RECV] = "receive meshes",
	[WDM_RENDER] = "render",
	[WDM_GFX_FINISH] = "finish",
	[VITA_PROFILE_DRAW + WDB_SKY] = "sky",
	[VITA_PROFILE_DRAW + WDB_WORLD] = "draw world",
	[VITA_PROFILE_DRAW + WDB_SCREEN3D] = "hand",
	[VITA_PROFILE_DRAW + WDB_PARTICLES] = "particles",
	[VITA_PROFILE_DRAW + WDB_ENTITY] = "entities",
	[VITA_PROFILE_DRAW + WDB_WORLD_T] = "draw water",
	[VITA_PROFILE_DRAW + WDB_CLOUDS] = "clouds",
	[VITA_PROFILE_DRAW + WDB_GUI] = "hud",
	[VITA_PROFILE_DRAW + WDB_WEATHER] = "weather",
	[VITA_PROFILE_SWAP] = "wait for gpu",
	[VITA_PROFILE_TEXTURES] = "textures",
};

static uint64_t sums[VITA_PROFILE_SECTIONS];
static uint32_t frame[VITA_PROFILE_SECTIONS]; /* the frame in progress */
static uint32_t slowest[VITA_PROFILE_SECTIONS]; /* since the last print */
static uint32_t slowest_work;
static unsigned current;
static uint64_t since;

/* One frame in this many is measured; the waits cost that frame its overlap of
 * CPU and GPU work. */
#define GPU_SAMPLE_FRAMES 90
static unsigned frame_number, gpu_samples;
static uint64_t gpu_sum;

#define WATCH_STALL_SECONDS 6
/* Lines for the log, written by the watch thread: writing to the memory card
 * takes the main thread tens of milliseconds. */
static char report[2048];
static size_t report_used; /* main thread */
static bool report_ready; /* the watch thread may read it */

static uint32_t swaps; /* written by the main thread, read by the watch thread */

void vita_profile_report(const char* format, ...) {
	if(__atomic_load_n(&report_ready, __ATOMIC_ACQUIRE))
		return; /* the last one is not written yet */
	va_list args;
	va_start(args, format);
	int n = vsnprintf(report + report_used, sizeof(report) - report_used, format,
					  args);
	va_end(args);
	if(n > 0 && (size_t)n < sizeof(report) - report_used)
		report_used += (size_t)n;
	report[report_used] = 0;
}

void vita_profile_report_end(void) {
	if(__atomic_load_n(&report_ready, __ATOMIC_ACQUIRE))
		return;
	report_used = 0;
	__atomic_store_n(&report_ready, true, __ATOMIC_RELEASE);
}

void vita_profile_section(unsigned section) {
	uint64_t now = sceKernelGetProcessTimeWide();
	if(since) {
		sums[current] += now - since;
		frame[current] += (uint32_t)(now - since);
	}
	since = now;
	current = section < VITA_PROFILE_SECTIONS ? section : WDM_IDLE;
}

void vita_profile_frame(uint32_t work_us) {
	if(work_us > slowest_work) {
		slowest_work = work_us;
		memcpy(slowest, frame, sizeof(slowest));
	}
	memset(frame, 0, sizeof(frame));
}

/* The sections that take at least min_ms, each with its time. */
static void list_sections(char* line, size_t size, const double* ms,
						  double min_ms) {
	size_t used = 0;
	line[0] = 0;
	for(unsigned k = 0; k < VITA_PROFILE_SECTIONS; k++) {
		if(ms[k] < min_ms)
			continue;
		int n = snprintf(line + used, size - used, "%s%s %.1f",
						 used ? ", " : "", names[k] ? names[k] : "unnamed",
						 ms[k]);
		if(n < 0 || (size_t)n >= size - used)
			break;
		used += (size_t)n;
	}
}

void vita_profile_print(unsigned frames) {
	char line[640];
	double ms[VITA_PROFILE_SECTIONS];
	for(unsigned k = 0; k < VITA_PROFILE_SECTIONS; k++)
		ms[k] = sums[k] / 1e3 / frames;
	list_sections(line, sizeof(line), ms, 0.05);
	memset(sums, 0, sizeof(sums));
	static unsigned sent;
	vita_profile_report("[time] ms per frame: %s; %d chunk meshes in the queue, %u sent\n", line,
		   chunk_mesher_pending(), chunk_mesher_sent - sent);
	sent = chunk_mesher_sent;
	for(unsigned k = 0; k < VITA_PROFILE_SECTIONS; k++)
		ms[k] = slowest[k] / 1e3;
	list_sections(line, sizeof(line), ms, 1.0);
	vita_profile_report("[slowest] frame of %.1f ms: %s\n", slowest_work / 1e3, line);
	slowest_work = 0;
	if(gpu_samples)
		vita_profile_report("[gpu] %.1f ms per frame (%u measured)\n",
			   gpu_sum / 1e3 / gpu_samples, gpu_samples);
	gpu_sum = gpu_samples = 0;
}

void vita_profile_before_swap(void) {
	if(frame_number % GPU_SAMPLE_FRAMES != 1)
		return;
	/* The GPU was idle when this frame began, and starts on it here. */
	uint64_t start = sceKernelGetProcessTimeWide();
	glFinish();
	gpu_sum += sceKernelGetProcessTimeWide() - start;
	gpu_samples++;
}

void vita_profile_after_swap(void) {
	__atomic_fetch_add(&swaps, 1, __ATOMIC_RELAXED);
	if(++frame_number % GPU_SAMPLE_FRAMES == 1)
		glFinish();
}

/* Does not use printf: the main thread may have stopped inside it. */
static int watch(SceSize size, void* args) {
	(void)size;
	(void)args;
	uint32_t last = 0;
	unsigned seconds = 0;
	while(true) {
		/* The console stops this thread together with the game, so standby and
		 * the home screen do not count. */
		sceKernelDelayThread(1000000);
		if(__atomic_load_n(&report_ready, __ATOMIC_ACQUIRE)) {
			vita_log_direct(report);
			__atomic_store_n(&report_ready, false, __ATOMIC_RELEASE);
		}
		const uint32_t now = __atomic_load_n(&swaps, __ATOMIC_RELAXED);
		if(now != last) {
			if(seconds >= WATCH_STALL_SECONDS)
				vita_log_direct("[stall] the picture moves again\n");
			last = now;
			seconds = 0;
		} else if(now && ++seconds == WATCH_STALL_SECONDS) {
			const unsigned section = __atomic_load_n(&current, __ATOMIC_RELAXED);
			char line[128];
			sceClibSnprintf(line, sizeof(line),
							"[stall] no new picture for %d s, at step %u (%s)\n",
							WATCH_STALL_SECONDS, section,
							names[section] ? names[section] : "unnamed");
			vita_log_direct(line);
		}
	}
	return 0;
}

void vita_profile_watch(void) {
	SceUID thread = sceKernelCreateThread("cavex watch", watch, 0x40, 0x1000, 0,
										  SCE_KERNEL_CPU_MASK_USER_2, NULL);
	if(thread >= 0)
		sceKernelStartThread(thread, 0, NULL);
}
