/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* The PC renderer includes <GL/glew.h>. On the Vita the same OpenGL calls come
 * from vitaGL, which needs no extension loader. */
#ifndef CAVEX_VITA_GLEW_H
#define CAVEX_VITA_GLEW_H

#include <vitaGL.h>

static inline int glewInit(void) {
	return 0;
}

#endif
