/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Splits the main thread's time by what it is doing. The game already marks its
 * steps for the Wii's hang reports (watchdog.h); each mark here also ends the
 * step before it. The sums go to the log after each [frames] line. */
#ifndef CAVEX_VITA_PROFILE_H
#define CAVEX_VITA_PROFILE_H

#include <stdint.h>

/* A section is an enum wd_phase_main, or one of these. */
#define VITA_PROFILE_DRAW 32 /* + enum watchdog_draw_site */
#define VITA_PROFILE_SWAP 48 /* waiting for the GPU and the display */
#define VITA_PROFILE_TEXTURES 49 /* animated tiles */
#define VITA_PROFILE_SECTIONS 50

/* Main thread only. */
void vita_profile_section(unsigned section);
/* Ends a frame in which the main thread worked this long. */
void vita_profile_frame(uint32_t work_us);
void vita_profile_print(unsigned frames);
/* Add a line to the next report in the log, and hand it over for writing. */
void vita_profile_report(const char* format, ...)
	__attribute__((format(printf, 1, 2)));
void vita_profile_report_end(void);
/* Right before and after the buffer swap. Now and then these wait for the GPU, to
 * measure how long it takes for one whole frame. */
void vita_profile_before_swap(void);
void vita_profile_after_swap(void);
/* Starts a thread that logs a step of the main thread that never ends. */
void vita_profile_watch(void);

#endif
