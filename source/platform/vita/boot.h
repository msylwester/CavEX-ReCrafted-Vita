/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CAVEX_VITA_BOOT_H
#define CAVEX_VITA_BOOT_H

#include <stdbool.h>

/* First call in main(): clocks, writable data folder, log file, network.
 * False (after an on-screen message) when the game cannot start. */
bool vita_boot(const char* build_id);

/* Start the log file that receives stdout and stderr (libc_wrap.c). */
bool vita_log_open(const char* path);

/* Run on a new thread by thread.c: choose its core and scheduler priority
 * from the engine's libogc-style priority (0..127, higher runs first). */
void vita_thread_configure(unsigned char priority);

#endif
