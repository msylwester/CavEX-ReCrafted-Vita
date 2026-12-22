/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* The miniaudio device calls that platform/pc/audio.c makes, on SceAudioOut.
 * miniaudio has no Vita backend. Included by that file only. */
#ifndef CAVEX_VITA_AUDIO_DEVICE_H
#define CAVEX_VITA_AUDIO_DEVICE_H

#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>

#define VITA_AUDIO_FRAMES 512 /* about 11 ms at 48 kHz */

typedef uint32_t ma_uint32;
typedef enum { MA_SUCCESS = 0, MA_ERROR = -1 } ma_result;
enum { ma_device_type_playback, ma_format_f32 };
typedef struct ma_device ma_device;
typedef void (*ma_device_data_proc)(ma_device* dev, void* out, const void* in,
									ma_uint32 frame_count);

typedef struct {
	struct {
		int format;
		ma_uint32 channels;
	} playback;
	ma_uint32 sampleRate;
	ma_device_data_proc dataCallback;
} ma_device_config;

struct ma_device {
	ma_device_data_proc callback;
	int port;
	SceUID thread;
	bool stop;
};

static ma_device_config ma_device_config_init(int type) {
	(void)type;
	return (ma_device_config) {0};
}

static int vita_audio_thread(SceSize size, void* argp) {
	(void)size;
	ma_device* dev = *(ma_device**)argp;
	/* The port plays one buffer while the next is mixed. */
	static float mix[VITA_AUDIO_FRAMES * 2];
	static int16_t pcm[2][VITA_AUDIO_FRAMES * 2] __attribute__((aligned(64)));
	for(int turn = 0; !__atomic_load_n(&dev->stop, __ATOMIC_ACQUIRE);
		turn ^= 1) {
		dev->callback(dev, mix, NULL, VITA_AUDIO_FRAMES);
		for(size_t k = 0; k < VITA_AUDIO_FRAMES * 2; k++)
			pcm[turn][k] = (int16_t)(mix[k] * 32767.0F);
		sceAudioOutOutput(dev->port, pcm[turn]); /* waits for a free slot */
	}
	return 0;
}

static ma_result ma_device_init(void* context, const ma_device_config* cfg,
								ma_device* dev) {
	(void)context;
	*dev = (ma_device) {.callback = cfg->dataCallback, .thread = -1};
	dev->port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,
									VITA_AUDIO_FRAMES, (int)cfg->sampleRate,
									SCE_AUDIO_OUT_MODE_STEREO);
	if(dev->port < 0) {
		fprintf(stderr, "[audio] sceAudioOutOpenPort: 0x%08x\n",
				(unsigned)dev->port);
		return MA_ERROR;
	}
	return MA_SUCCESS;
}

static ma_result ma_device_start(ma_device* dev) {
	/* Above every engine thread: it runs for microseconds per buffer. */
	dev->thread = sceKernelCreateThread("cavex_audio", vita_audio_thread, 96,
										64 * 1024, 0,
										SCE_KERNEL_CPU_MASK_USER_2, NULL);
	if(dev->thread < 0)
		return MA_ERROR;
	if(sceKernelStartThread(dev->thread, sizeof(dev), &dev) < 0) {
		sceKernelDeleteThread(dev->thread);
		dev->thread = -1;
		return MA_ERROR;
	}
	return MA_SUCCESS;
}

static void ma_device_uninit(ma_device* dev) {
	if(dev->thread >= 0) {
		__atomic_store_n(&dev->stop, true, __ATOMIC_RELEASE);
		sceKernelWaitThreadEnd(dev->thread, NULL, NULL);
		sceKernelDeleteThread(dev->thread);
	}
	if(dev->port >= 0)
		sceAudioOutReleasePort(dev->port);
}

#endif
