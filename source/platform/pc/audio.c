/*
	Copyright (c) 2026 CaveWii_v2 contributors

	This file is part of CavEX.

	CavEX is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.

	CavEX is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with CavEX.  If not, see <http://www.gnu.org/licenses/>.
*/

/*
	PC audio backend: miniaudio LOW-LEVEL ma_device + a manual mixer that
	replicates the Wii voice model exactly (fixed slots, per-voice cursor at
	native_rate*pitch, L/R gains from the shared audio_mix.h math). NO
	ma_engine / node graph — deliberately compiled out (MA_NO_ENGINE etc.,
	third_party/miniaudio/PATCHES.md) so the two platforms cannot drift
	behaviorally. #included by platform/audio.c (the gfx.c pattern);
	MA_IMPLEMENTATION lives in THIS translation unit only.

	Threading: the engine half (voice_start/gain/playing) runs on the main
	thread; the miniaudio data callback runs on the device thread. The
	voice array is guarded by one mutex held for microseconds per 2-4ms
	period — uncontended in practice.
*/

#include <pthread.h>

#ifdef PLATFORM_VITA
#include "../vita/audio_device.h" /* the few ma_device calls used below */
#else
#define MA_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include <miniaudio/miniaudio.h>
#pragma GCC diagnostic pop
#endif

#define PC_AUDIO_OUT_RATE 48000 /* matches the Wii DSP 48kHz output rate */

struct pc_voice {
	bool playing;
	const int16_t* pcm;
	uint32_t frames;
	double cursor; /* fractional source-frame position */
	double step;   /* source frames per output frame = rate_hz / out_rate */
	float l, r;
};

static struct pc_voice s_pcv[AUDIO_VOICES];
static pthread_mutex_t s_pc_lock = PTHREAD_MUTEX_INITIALIZER;
static ma_device s_pc_dev;
static bool s_pc_dev_open = false;

/* S3: the ONE dedicated streaming-music voice, mixed into the SAME device
   callback under the SAME lock. The decoder hands over short chunks (about 0.1
   to 0.2 s), and only between two frames of the game, so several wait here and
   the callback goes from one to the next by itself. With a single chunk the
   music stopped after each one until the next frame, which was audible. */
#define PC_MUSIC_CHUNKS 8
#define PC_MUSIC_CHUNK_FRAMES 4096
static struct {
	int16_t pcm[PC_MUSIC_CHUNKS][PC_MUSIC_CHUNK_FRAMES];
	uint32_t frames[PC_MUSIC_CHUNKS];
	double step[PC_MUSIC_CHUNKS]; /* source frames per output frame */
	unsigned head, count;		  /* the chunk that plays, and how many wait */
	double cursor;				  /* in the chunk that plays */
	float gain;
} s_pc_music;

/* The next output sample; false when nothing is left. Lock held. */
static bool pc_music_sample(float* out) {
	while(s_pc_music.count > 0
		  && s_pc_music.cursor >= (double)s_pc_music.frames[s_pc_music.head]) {
		s_pc_music.cursor -= (double)s_pc_music.frames[s_pc_music.head];
		s_pc_music.head = (s_pc_music.head + 1) % PC_MUSIC_CHUNKS;
		s_pc_music.count--;
	}
	if(s_pc_music.count == 0) {
		s_pc_music.cursor = 0.0;
		return false;
	}
	const unsigned h = s_pc_music.head;
	const uint32_t i0 = (uint32_t)s_pc_music.cursor;
	const float frac = (float)(s_pc_music.cursor - (double)i0);
	const float s0 = (float)s_pc_music.pcm[h][i0];
	float s1 = 0.0F; /* the last chunk fades to silence */
	if(i0 + 1 < s_pc_music.frames[h])
		s1 = (float)s_pc_music.pcm[h][i0 + 1];
	else if(s_pc_music.count > 1)
		s1 = (float)s_pc_music.pcm[(h + 1) % PC_MUSIC_CHUNKS][0];
	*out = (s0 + (s1 - s0) * frac) * (1.0F / 32768.0F) * s_pc_music.gain;
	s_pc_music.cursor += s_pc_music.step[h];
	return true;
}

static void pc_audio_callback(ma_device* dev, void* out, const void* in,
							  ma_uint32 frame_count) {
	(void)dev;
	(void)in;
	float* dst = out;
	memset(dst, 0, sizeof(float) * 2 * frame_count);

	pthread_mutex_lock(&s_pc_lock);
	for(int k = 0; k < AUDIO_VOICES; k++) {
		struct pc_voice* v = &s_pcv[k];
		if(!v->playing)
			continue;
		for(ma_uint32 f = 0; f < frame_count; f++) {
			if(v->cursor >= (double)v->frames - 1.0) {
				v->playing = false;
				break;
			}
			/* Linear-interp resample at the unclamped Beta pitch rate. */
			uint32_t i0 = (uint32_t)v->cursor;
			float frac = (float)(v->cursor - (double)i0);
			float s0 = (float)v->pcm[i0];
			float s1 = (float)v->pcm[i0 + 1];
			float smp = (s0 + (s1 - s0) * frac) * (1.0F / 32768.0F);
			dst[2 * f] += smp * v->l;
			dst[2 * f + 1] += smp * v->r;
			v->cursor += v->step;
		}
	}
	float music;
	for(ma_uint32 f = 0; f < frame_count && pc_music_sample(&music); f++) {
		dst[2 * f] += music;
		dst[2 * f + 1] += music;
	}
	pthread_mutex_unlock(&s_pc_lock);

	/* Hard clip the mix bus — the voice gains are each <= 1, but multiple
	   simultaneous one-shots can sum past full scale. */
	for(ma_uint32 f = 0; f < 2 * frame_count; f++) {
		if(dst[f] > 1.0F)
			dst[f] = 1.0F;
		else if(dst[f] < -1.0F)
			dst[f] = -1.0F;
	}
}

static bool audio_backend_init(void) {
	ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
	cfg.playback.format = ma_format_f32;
	cfg.playback.channels = 2;
	cfg.sampleRate = PC_AUDIO_OUT_RATE;
	cfg.dataCallback = pc_audio_callback;

	if(ma_device_init(NULL, &cfg, &s_pc_dev) != MA_SUCCESS)
		return false;
	if(ma_device_start(&s_pc_dev) != MA_SUCCESS) {
		ma_device_uninit(&s_pc_dev);
		return false;
	}
	s_pc_dev_open = true;
	return true;
}

static void audio_backend_shutdown(void) {
	if(!s_pc_dev_open)
		return;
	ma_device_uninit(&s_pc_dev); /* stops + joins the device thread */
	s_pc_dev_open = false;
	memset(s_pcv, 0, sizeof(s_pcv));
	memset(&s_pc_music, 0, sizeof(s_pc_music));
}

static void audio_backend_voice_start(int slot, const struct audio_sample* smp,
									  float rate_hz, float l, float r) {
	/* NaN-rejecting guard form (review F4): (rate <= 0) is FALSE for NaN; a
	 * NaN step makes the callback's float->u32 cursor cast UB (x86 yields
	 * 0x80000000 -> a wild pcm[] read) and the voice never terminates. */
	if(!s_pc_dev_open || !(rate_hz > 0.0F))
		return;
	/* The device may have negotiated a different native rate; miniaudio
	   converts from cfg.sampleRate, so out_rate is always our request. */
	pthread_mutex_lock(&s_pc_lock);
	s_pcv[slot].pcm = smp->pcm;
	s_pcv[slot].frames = smp->frames;
	s_pcv[slot].cursor = 0.0;
	s_pcv[slot].step = (double)rate_hz / (double)PC_AUDIO_OUT_RATE;
	s_pcv[slot].l = l;
	s_pcv[slot].r = r;
	s_pcv[slot].playing = true;
	pthread_mutex_unlock(&s_pc_lock);
}

static void audio_backend_voice_gain(int slot, float l, float r) {
	pthread_mutex_lock(&s_pc_lock);
	s_pcv[slot].l = l;
	s_pcv[slot].r = r;
	pthread_mutex_unlock(&s_pc_lock);
}

static bool audio_backend_voice_playing(int slot) {
	pthread_mutex_lock(&s_pc_lock);
	bool p = s_pcv[slot].playing;
	pthread_mutex_unlock(&s_pc_lock);
	return p;
}

static void audio_backend_stop_all(void) {
	/* S1 reload drain: zero EVERY voice under the mixer lock. The device
	   callback holds the same lock for its whole mix pass, so after this
	   unlocks it can never read a voice's (about-to-be-rewritten) arena
	   pointer again. */
	pthread_mutex_lock(&s_pc_lock);
	memset(s_pcv, 0, sizeof(s_pcv));
	pthread_mutex_unlock(&s_pc_lock);
}

/* ===== S3 streaming-music voice ========================================
   Same lock as the one-shot pool, mixed by the SAME callback above. As on the
   Wii, "playing" means that no further chunk fits, and "drained" that all of
   them have been heard. Main thread only. */
static void audio_backend_music_start(const int16_t* pcm, uint32_t frames,
									  float rate_hz, float gain) {
	if(!s_pc_dev_open || !(rate_hz > 0.0F) || frames == 0 || !pcm)
		return;
	if(frames > PC_MUSIC_CHUNK_FRAMES)
		frames = PC_MUSIC_CHUNK_FRAMES;
	pthread_mutex_lock(&s_pc_lock);
	const bool full = s_pc_music.count == PC_MUSIC_CHUNKS;
	const unsigned slot = (s_pc_music.head + s_pc_music.count) % PC_MUSIC_CHUNKS;
	pthread_mutex_unlock(&s_pc_lock);
	if(full)
		return;
	/* The callback only takes chunks out, so this slot stays the free one. */
	memcpy(s_pc_music.pcm[slot], pcm, frames * sizeof(*pcm));
	pthread_mutex_lock(&s_pc_lock);
	s_pc_music.frames[slot] = frames;
	s_pc_music.step[slot] = (double)rate_hz / (double)PC_AUDIO_OUT_RATE;
	s_pc_music.gain = gain;
	s_pc_music.count++;
	pthread_mutex_unlock(&s_pc_lock);
}

static void audio_backend_music_gain(float gain) {
	pthread_mutex_lock(&s_pc_lock);
	s_pc_music.gain = gain;
	pthread_mutex_unlock(&s_pc_lock);
}

static bool audio_backend_music_playing(void) {
	pthread_mutex_lock(&s_pc_lock);
	bool full = s_pc_music.count == PC_MUSIC_CHUNKS;
	pthread_mutex_unlock(&s_pc_lock);
	return full;
}

static bool audio_backend_music_drained(void) {
	pthread_mutex_lock(&s_pc_lock);
	bool empty = s_pc_music.count == 0;
	pthread_mutex_unlock(&s_pc_lock);
	return empty;
}

static uint32_t audio_backend_music_reserve_us(void) {
	pthread_mutex_lock(&s_pc_lock);
	double us = 0;
	for(unsigned k = 0; k < s_pc_music.count; k++) {
		const unsigned slot = (s_pc_music.head + k) % PC_MUSIC_CHUNKS;
		us += ((double)s_pc_music.frames[slot] - (k ? 0.0 : s_pc_music.cursor))
			* 1000000.0 / (s_pc_music.step[slot] * PC_AUDIO_OUT_RATE);
	}
	pthread_mutex_unlock(&s_pc_lock);
	return us <= 0 ? 0 : us >= UINT32_MAX ? UINT32_MAX : (uint32_t)us;
}

static void audio_backend_music_stop(void) {
	pthread_mutex_lock(&s_pc_lock);
	s_pc_music.count = 0;
	s_pc_music.cursor = 0.0;
	pthread_mutex_unlock(&s_pc_lock);
}

/* Pacing-bug probe (2026-09-01): PC's mixer has no chunk deadline -- the
 * probe is a Wii-only instrument; 0 here keeps the shared accessor linking. */
static uint32_t audio_backend_music_last_dur_ms(void) { return 0; }

/* 0 = "keep the file's native rate". miniaudio's device pipeline resamples
 * properly (and this backend's own mix cursor steps at a double-precision
 * ratio), so pre-resampling on the decode worker would only add a second
 * conversion. The Wii backend is the one that needs it -- AESND's mixer
 * does NEAREST-NEIGHBOUR only. */
static uint32_t audio_backend_music_native_rate(void) { return 0; }
