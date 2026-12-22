/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* What the player's texts call the console and its storage. VITA_UI also turns
 * on the Vita button pictures. The Vita build always has it; a PC build with
 * -DVITA_UI shows the same screens, for pictures of them. */
#ifndef CONSOLE_WORDS_H
#define CONSOLE_WORDS_H

#if defined(PLATFORM_VITA) && !defined(VITA_UI)
#define VITA_UI
#endif

#ifdef VITA_UI
#define CONSOLE_NAME "Vita"
#define STORAGE_CARD "memory card"
#define STORAGE_CARD_FIRST "Memory card" /* first in a sentence */
#else
#define CONSOLE_NAME "Wii"
#define STORAGE_CARD "SD card"
#define STORAGE_CARD_FIRST "SD card"
#endif

#endif
