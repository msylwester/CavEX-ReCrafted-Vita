/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Key codes for the Vita's controls. They sit in GLFW's F1..F16 range, so the
 * PC input layer and config format carry them unchanged. config_vita.json binds
 * these numbers and input_glyph.c gives each its picture. */
#ifndef CAVEX_VITA_KEYS_H
#define CAVEX_VITA_KEYS_H

enum vita_key {
	VITA_KEY_CROSS = 290,
	VITA_KEY_CIRCLE = 291,
	VITA_KEY_SQUARE = 292,
	VITA_KEY_TRIANGLE = 293,
	VITA_KEY_L = 294,
	VITA_KEY_R = 295,
	VITA_KEY_UP = 296,
	VITA_KEY_DOWN = 297,
	VITA_KEY_LEFT = 298,
	VITA_KEY_RIGHT = 299,
	VITA_KEY_START = 300,
	VITA_KEY_SELECT = 301,
	VITA_KEY_STICK_UP = 302,
	VITA_KEY_STICK_DOWN = 303,
	VITA_KEY_STICK_LEFT = 304,
	VITA_KEY_STICK_RIGHT = 305,
	VITA_KEY_END
};

#endif
