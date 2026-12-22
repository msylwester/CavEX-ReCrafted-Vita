# PS Vita build. Needs VitaSDK with vitaGL (https://vitasdk.org):
#   cmake -S vita -B build-vita && cmake --build build-vita -j
# The result is build-vita/CavEX-ReCrafted.vpk. See docs/vita.md.
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{VITASDK})
	message(FATAL_ERROR "VITASDK is not set")
endif()
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
	set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake")
endif()
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

project(cavex_vita C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(VITA_APP_NAME "CavEX: ReCrafted")
set(VITA_TITLEID "CVXR00001")
# The app version is a fixed XX.YY; the game's own version is in the log.
set(VITA_VERSION "01.00")
# 12 = the 365 MB memory mode (boot.c sizes the heap for it).
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")

include("${ROOT}/cmake/read_release_meta.cmake")
cw_read_release_meta(version "${ROOT}/VERSION" APP_VERSION)
cw_read_release_meta(release_seq "${ROOT}/RELEASE_SEQ" APP_RELEASE_SEQ)
execute_process(COMMAND sh tools/worktree-stamp.sh
	WORKING_DIRECTORY "${ROOT}" OUTPUT_VARIABLE GIT_STAMP
	OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT GIT_STAMP)
	set(GIT_STAMP "nogit")
endif()
string(TIMESTAMP BUILD_DATE "%m.%d")

# The PC engine files: everything except the other platforms' backends, the
# offline texture generators and the PC agent bridge.
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "${ROOT}/source/*.c")
list(FILTER SOURCES EXCLUDE REGEX "/source/platform/(pc|wii)/")
list(FILTER SOURCES EXCLUDE REGEX
	"/source/graphics/(flame_fx|lava_fx|water_flow_fx)\\.c$")
list(FILTER SOURCES EXCLUDE REGEX
	"/source/game/(agent_input|state_export|state_export_emit)\\.c$")

set(DEBUG_SCREEN "$ENV{VITASDK}/share/gcc-arm-vita-eabi/samples/common")
add_executable(cavex ${SOURCES} "${DEBUG_SCREEN}/debugScreen.c")
set_target_properties(cavex PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(cavex PRIVATE
	"${ROOT}/source/platform/vita/compat" "${ROOT}/source"
	"${ROOT}/third_party" "${DEBUG_SCREEN}")
target_compile_definitions(cavex PRIVATE
	PLATFORM_PC PLATFORM_VITA CGLM_ALL_UNALIGNED _GNU_SOURCE NDEBUG
	"CW_APP_RELEASE_SEQ=${APP_RELEASE_SEQ}ULL"
	"CW_APP_VERSION=\"${APP_VERSION}\"")
# Only these files print the build ID, so a new commit rebuilds only them.
set_source_files_properties("${ROOT}/source/main.c"
	"${ROOT}/source/platform/pack_cache.c"
	"${ROOT}/source/game/gui/screen_ingame.c"
	"${ROOT}/source/game/gui/screen_title.c"
	PROPERTIES COMPILE_DEFINITIONS "CW_BUILD_ID=\"${GIT_STAMP}_${BUILD_DATE}\"")
# -ffp-contract=off: same worldgen floating point as the other builds.
target_compile_options(cavex PRIVATE -O2 -g -ffp-contract=off -Wall -Wextra
	-Wno-unused-parameter)
# libc_wrap.c: C99 formats, the log file and opendir errors.
foreach(name printf vprintf fprintf vfprintf snprintf vsnprintf puts putchar
		fputs fputc fwrite opendir)
	target_link_options(cavex PRIVATE "-Wl,--wrap=${name}")
endforeach()
target_link_libraries(cavex vitaGL vitashark SceShaccCgExt taihen_stub
	SceShaccCg_stub mathneon SceGxm_stub SceDisplay_stub SceCtrl_stub
	SceTouch_stub SceAudio_stub SceCommonDialog_stub SceAppMgr_stub
	SceKernelDmacMgr_stub ScePower_stub SceSysmodule_stub SceNet_stub
	SceNetCtl_stub z pthread m stdc++)

# The shipped assets: the shared ones, then the Vita's own (button pictures and
# splash lines) over them, and a boot credits card for the author of the icons.
set(STAGED "${CMAKE_BINARY_DIR}/assets")
set(VITA_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
set(CREDITS_CARD "${CMAKE_CURRENT_SOURCE_DIR}/startup-credits-card.txt")
file(GLOB_RECURSE ASSET_FILES CONFIGURE_DEPENDS "${ROOT}/assets/*"
	"${VITA_ASSETS}/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
	${ASSET_FILES} "${CREDITS_CARD}")
file(REMOVE_RECURSE "${STAGED}")
file(COPY "${ROOT}/assets" "${VITA_ASSETS}" DESTINATION "${CMAKE_BINARY_DIR}")
set(CREDITS "${STAGED}/gui/startup-credits/credits.txt")
file(READ "${CREDITS}" credits)
file(READ "${CREDITS_CARD}" credits_card)
string(REPLACE "\nfooter " "\n${credits_card}footer " credits "${credits}")
file(WRITE "${CREDITS}" "${credits}")

# UNSAFE: the game writes to ux0:data and loads ur0:data/libshacccg.suprx.
vita_create_self(cavex.self cavex UNSAFE)
vita_create_vpk(CavEX-ReCrafted.vpk ${VITA_TITLEID} cavex.self
	VERSION ${VITA_VERSION}
	NAME ${VITA_APP_NAME}
	FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/icon0.png" sce_sys/icon0.png
	FILE "${ROOT}/config_vita.json" config_vita.json
	FILE "${ROOT}/LICENSE" LICENSE
	FILE "${ROOT}/NOTICE" NOTICE
	FILE "${STAGED}" assets
	FILE "${ROOT}/packs" packs
	FILE "${ROOT}/resources" resources
	FILE "${ROOT}/texturepacks" texturepacks)
