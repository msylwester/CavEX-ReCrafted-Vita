/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Display and controls for the Vita, behind the GLFW calls the PC backend
 * makes (compat/GLFW/glfw3.h). All of it runs on the main thread. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/touch.h>
#include <vitaGL.h>

#include <GLFW/glfw3.h>

#include "../../game/game_state.h"
#include "../displaylist.h"
#include "../gfx.h"
#include "../watchdog.h"
#include "profile.h"
#include "vita_keys.h"

/* RAM left for thread stacks and system modules; vitaGL pools take the rest
 * of what the newlib heap (boot.c) does not reserve. */
#define VITA_GL_RAM_THRESHOLD (32 * 1024 * 1024)
#define STICK_CENTER 128
#define STICK_DIGITAL 0.45F
/* Camera stick. Speeds are virtual mouse units per second: input.c scales them by
 * 0.001 and camera.c by 2, so 1000 turns 2 radians (115 degrees) per second. */
#define LOOK_DEADZONE 0.15F /* of the stick's distance from the centre */
#define LOOK_SATURATION 0.95F /* worn sticks do not reach the rim */
#define LOOK_CURVE 1.6F /* above 1: fine aim near the centre */
#define LOOK_YAW_SPEED 1300.0F
#define LOOK_PITCH_SPEED 950.0F
#define LOOK_TURN_BOOST 0.6F /* extra yaw speed while the stick stays at the rim */
#define LOOK_TURN_BOOST_SECONDS 0.5F
#define LOOK_EASE_SECONDS 0.03F /* time constant of speed changes */

struct GLFWwindow {
	int width, height;
	int cursor_mode;
};

static struct GLFWwindow s_window;
static SceCtrlData s_pad;
static bool s_touching;
static double s_touch_x = -1.0, s_touch_y = -1.0;
static double s_look_x, s_look_y;
static uint64_t s_last_poll_us;

int glfwInit(void) {
	sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
	sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,
							 SCE_TOUCH_SAMPLING_STATE_START);
	return GLFW_TRUE;
}

void glfwTerminate(void) {
}

void glfwWindowHint(int hint, int value) {
	(void)hint;
	(void)value;
}

GLFWwindow* glfwCreateWindow(int width, int height, const char* title,
							 GLFWmonitor* monitor, GLFWwindow* share) {
	(void)title;
	(void)monitor;
	(void)share;
	printf("[vita] vglInit %dx%d\n", width, height);
	/* GL_TRUE means the size was not usable and vitaGL chose 960x544. */
	if(vglInitExtended(0, width, height, VITA_GL_RAM_THRESHOLD,
					   SCE_GXM_MULTISAMPLE_NONE))
		printf("[vita] vglInit fell back to the default resolution\n");
	printf("[vita] vglInit done, free: ram %u cdram %u\n",
		   (unsigned)vglMemFree(VGL_MEM_RAM), (unsigned)vglMemFree(VGL_MEM_VRAM));
	s_window.width = width;
	s_window.height = height;
	s_window.cursor_mode = GLFW_CURSOR_NORMAL;
	vita_profile_watch();
	return &s_window;
}

void glfwDestroyWindow(GLFWwindow* window) {
	(void)window; /* the display stays up until the process ends */
}

void glfwMakeContextCurrent(GLFWwindow* window) {
	(void)window;
}

GLFWframebuffersizefun glfwSetFramebufferSizeCallback(
	GLFWwindow* window, GLFWframebuffersizefun callback) {
	(void)window;
	(void)callback; /* the panel never changes size */
	return NULL;
}

int glfwRawMouseMotionSupported(void) {
	return GLFW_FALSE;
}

int glfwGetInputMode(GLFWwindow* window, int mode) {
	return mode == GLFW_CURSOR ? window->cursor_mode : 0;
}

void glfwSetInputMode(GLFWwindow* window, int mode, int value) {
	if(mode == GLFW_CURSOR)
		window->cursor_mode = value;
}

/* One line in the log every ten seconds, to see on a console where a frame's
 * time goes. "cpu" is the main thread's work; when it is short and frames are
 * still late, the GPU is what takes long. */
#define FRAME_LOG_US 10000000

static void frame_log(uint32_t work_us, uint32_t frame_us) {
	static uint32_t frames, late, work_max;
	static uint64_t work_sum, frame_sum, calls_sum, tris_sum;
	uint32_t calls, tris;
	displaylist_frame_counters_get(&calls, &tris);
	vita_profile_frame(work_us);
	frames++;
	late += frame_us > 17500;
	work_sum += work_us;
	frame_sum += frame_us;
	calls_sum += calls;
	tris_sum += tris;
	if(work_us > work_max)
		work_max = work_us;
	if(frame_sum < FRAME_LOG_US)
		return;
	/* A late frame often still makes it, because a finished one is waiting. These
	 * are the refreshes that showed the same picture again. */
	const int repeated = (int)(frame_sum * 59.94 / 1e6 + 0.5) - (int)frames;

	vita_profile_report(
		"[frames] %.1f fps, %d pictures shown twice, %u of %u late, cpu %.1f ms "
		"(max %.1f), %u chunk draws, %u triangles, meshes %u MB, gpu memory free "
		"%u + %u MB\n",
		frames * 1e6 / frame_sum, repeated > 0 ? repeated : 0, (unsigned)late,
		(unsigned)frames, work_sum / 1e3 / frames, work_max / 1e3,
		(unsigned)(calls_sum / frames), (unsigned)(tris_sum / frames),
		(unsigned)(displaylist_batch_bytes() >> 20),
		(unsigned)(vglMemFree(VGL_MEM_VRAM) >> 20),
		(unsigned)(vglMemFree(VGL_MEM_RAM) >> 20));
	vita_profile_print((unsigned)frames);
	/* config_vita.json, debug.compare_shaders = 1: every other line is with the
	 * general shader, to see what the fast ones save. */
	static int compare = -1;
	static bool general;
	if(compare < 0)
		compare = config_read_int(&gstate.config_user, "debug.compare_shaders", 0);
	if(compare == 2) {
		static bool mixed;
		vita_profile_report("[gpu] that was with leaves %s\n",
							mixed ? "in each chunk" : "after everything solid");
		mixed = !mixed;
		world_render_mix_cutouts(mixed);
	}
	if(compare == 1) {
		vita_profile_report("[gpu] that was with the %s shader\n", general ? "general" : "fast");
		general = !general;
		gfx_fast_programs(!general);
	}
	vita_profile_report_end();
	frames = late = work_max = 0;
	work_sum = frame_sum = calls_sum = tris_sum = 0;
}

void glfwSwapBuffers(GLFWwindow* window) {
	static uint64_t last;
	(void)window;
	uint64_t before = sceKernelGetProcessTimeWide();
	vita_profile_section(VITA_PROFILE_SWAP);
	vita_profile_before_swap();
	vglSwapBuffers(GL_FALSE);
	vita_profile_after_swap();
	vita_profile_section(WDM_IDLE);
	uint64_t after = sceKernelGetProcessTimeWide();
	if(last)
		frame_log((uint32_t)(before - last), (uint32_t)(after - last));
	last = after;
}

static float stick_axis(uint8_t raw) {
	float v = ((float)raw - STICK_CENTER) / 127.0F;
	return v < -1.0F ? -1.0F : (v > 1.0F ? 1.0F : v);
}

/* Camera motion for one poll. The dead zone and the curve work on the stick's
 * distance from the centre, so a slow diagonal move keeps its direction. The
 * speed eases in and out, which also softens keys mapped to the stick. */
static void stick_look(float x, float y, float dt) {
	static float speed_x, speed_y, rim_seconds;
	float distance = sqrtf(x * x + y * y);
	float target_x = 0.0F, target_y = 0.0F;
	if(distance > LOOK_DEADZONE) {
		float amount = (distance - LOOK_DEADZONE)
			/ (LOOK_SATURATION - LOOK_DEADZONE);
		if(amount > 1.0F)
			amount = 1.0F;
		rim_seconds = amount >= 1.0F ? fminf(rim_seconds + dt, LOOK_TURN_BOOST_SECONDS)
									 : 0.0F;
		float boost = 1.0F
			+ LOOK_TURN_BOOST * rim_seconds / LOOK_TURN_BOOST_SECONDS;
		float scale = powf(amount, LOOK_CURVE) / distance;
		target_x = x * scale * LOOK_YAW_SPEED * boost;
		target_y = y * scale * LOOK_PITCH_SPEED;
	} else {
		rim_seconds = 0.0F;
	}
	float ease = 1.0F - expf(-dt / LOOK_EASE_SECONDS);
	speed_x += (target_x - speed_x) * ease;
	speed_y += (target_y - speed_y) * ease;
	s_look_x += speed_x * dt;
	s_look_y += speed_y * dt;
}

void glfwPollEvents(void) {
	uint64_t now = sceKernelGetProcessTimeWide();
	float dt = s_last_poll_us ? (float)(now - s_last_poll_us) / 1000000.0F
							  : 0.0F;
	s_last_poll_us = now;
	if(dt > 0.1F)
		dt = 0.1F; /* no camera jump after a load or a suspend */

	SceCtrlData pad;
	memset(&pad, 0, sizeof(pad));
	pad.lx = pad.ly = pad.rx = pad.ry = STICK_CENTER;
	if(sceCtrlPeekBufferPositive(0, &pad, 1) < 0) {
		pad.buttons = 0;
		pad.lx = pad.ly = pad.rx = pad.ry = STICK_CENTER;
	}
	s_pad = pad;
	stick_look(stick_axis(pad.rx), stick_axis(pad.ry), dt);

	SceTouchData touch;
	memset(&touch, 0, sizeof(touch));
	bool down = sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) >= 0
		&& touch.reportNum > 0;
	if(down) {
		/* The front panel reports 1920x1088. */
		s_touch_x = touch.report[0].x * (double)s_window.width / 1920.0;
		s_touch_y = touch.report[0].y * (double)s_window.height / 1088.0;
	} else if(!s_touching) {
		/* The position outlives the finger by one poll, so the release edge
		 * still lands on the touched widget. Then the pointer goes away and
		 * the menus return to D-pad selection. */
		s_touch_x = s_touch_y = -1.0;
	}
	s_touching = down;

	/* The console counts the seconds to its dimmed screen and to standby from
	 * the last button. Tell it about every kind of input, once a second. */
	static uint64_t last_tick;
	const bool active = down || pad.buttons || abs(pad.lx - STICK_CENTER) > 40
		|| abs(pad.ly - STICK_CENTER) > 40 || abs(pad.rx - STICK_CENTER) > 40
		|| abs(pad.ry - STICK_CENTER) > 40;
	if(active && now - last_tick > 1000000) {
		sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
		last_tick = now;
	}
}

int glfwGetKey(GLFWwindow* window, int key) {
	(void)window;
	static const uint32_t buttons[] = {
		[VITA_KEY_CROSS - VITA_KEY_CROSS] = SCE_CTRL_CROSS,
		[VITA_KEY_CIRCLE - VITA_KEY_CROSS] = SCE_CTRL_CIRCLE,
		[VITA_KEY_SQUARE - VITA_KEY_CROSS] = SCE_CTRL_SQUARE,
		[VITA_KEY_TRIANGLE - VITA_KEY_CROSS] = SCE_CTRL_TRIANGLE,
		[VITA_KEY_L - VITA_KEY_CROSS] = SCE_CTRL_LTRIGGER,
		[VITA_KEY_R - VITA_KEY_CROSS] = SCE_CTRL_RTRIGGER,
		[VITA_KEY_UP - VITA_KEY_CROSS] = SCE_CTRL_UP,
		[VITA_KEY_DOWN - VITA_KEY_CROSS] = SCE_CTRL_DOWN,
		[VITA_KEY_LEFT - VITA_KEY_CROSS] = SCE_CTRL_LEFT,
		[VITA_KEY_RIGHT - VITA_KEY_CROSS] = SCE_CTRL_RIGHT,
		[VITA_KEY_START - VITA_KEY_CROSS] = SCE_CTRL_START,
		[VITA_KEY_SELECT - VITA_KEY_CROSS] = SCE_CTRL_SELECT,
	};
	bool down = false;
	switch(key) {
		case VITA_KEY_STICK_UP: down = stick_axis(s_pad.ly) < -STICK_DIGITAL; break;
		case VITA_KEY_STICK_DOWN: down = stick_axis(s_pad.ly) > STICK_DIGITAL; break;
		case VITA_KEY_STICK_LEFT: down = stick_axis(s_pad.lx) < -STICK_DIGITAL; break;
		case VITA_KEY_STICK_RIGHT: down = stick_axis(s_pad.lx) > STICK_DIGITAL; break;
		default:
			if(key >= VITA_KEY_CROSS && key <= VITA_KEY_SELECT)
				down = (s_pad.buttons & buttons[key - VITA_KEY_CROSS]) != 0;
			break;
	}
	return down ? GLFW_PRESS : GLFW_RELEASE;
}

/* A touch is the left mouse button, and only while a menu shows the pointer. */
int glfwGetMouseButton(GLFWwindow* window, int button) {
	return button == 0 && s_touching
			&& window->cursor_mode == GLFW_CURSOR_NORMAL
		? GLFW_PRESS
		: GLFW_RELEASE;
}

void glfwGetCursorPos(GLFWwindow* window, double* x, double* y) {
	bool menu = window->cursor_mode == GLFW_CURSOR_NORMAL;
	*x = menu ? s_touch_x : s_look_x;
	*y = menu ? s_touch_y : s_look_y;
}

void glfwSetCursorPos(GLFWwindow* window, double x, double y) {
	(void)window;
	(void)x;
	(void)y; /* no cursor to move: the pointer is wherever the finger is */
}

/* No keyboard: input.c keeps the on-screen keyboard active on the Vita. */
GLFWcharfun glfwSetCharCallback(GLFWwindow* window, GLFWcharfun callback) {
	(void)window;
	(void)callback;
	return NULL;
}

GLFWkeyfun glfwSetKeyCallback(GLFWwindow* window, GLFWkeyfun callback) {
	(void)window;
	(void)callback;
	return NULL;
}
