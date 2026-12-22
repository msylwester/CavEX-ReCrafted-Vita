/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

#include "../../chunk_mesher.h"
#include "../watchdog.h"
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
};

static uint64_t sums[VITA_PROFILE_SECTIONS];
static unsigned current;
static uint64_t since;

void vita_profile_section(unsigned section) {
	uint64_t now = sceKernelGetProcessTimeWide();
	if(since)
		sums[current] += now - since;
	since = now;
	current = section < VITA_PROFILE_SECTIONS ? section : WDM_IDLE;
}

void vita_profile_print(unsigned frames) {
	char line[640];
	size_t used = 0;
	for(unsigned k = 0; k < VITA_PROFILE_SECTIONS; k++) {
		const double ms = sums[k] / 1e3 / frames;
		if(ms < 0.05)
			continue;
		int n = snprintf(line + used, sizeof(line) - used, "%s%s %.1f",
						 used ? ", " : "", names[k] ? names[k] : "unnamed", ms);
		if(n < 0 || (size_t)n >= sizeof(line) - used)
			break;
		used += (size_t)n;
	}
	line[used] = 0;
	memset(sums, 0, sizeof(sums));
	printf("[time] ms per frame: %s; %d chunk meshes in the queue\n", line,
		   chunk_mesher_pending());
}
