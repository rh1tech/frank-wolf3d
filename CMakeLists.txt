# frank-wolf3d: Wolfenstein 3D and Spear of Destiny (intenseflow, src/wolf3d)
# on frank-sdk. See build.sh, release.sh.
cmake_minimum_required(VERSION 3.19)

# The board: every frank-sdk board with a picture (frank-sdk/boards/*.yaml)
set(WOLF_BOARDS M1 M2 NA NB FZ FN Z0 OP TW AF OL PB)
set(FRANK_BOARD "M2" CACHE STRING "Board: ${WOLF_BOARDS}")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
if(NOT FRANK_BOARD IN_LIST WOLF_BOARDS)
    message(FATAL_ERROR "frank-wolf3d: FRANK_BOARD must be one of ${WOLF_BOARDS}")
endif()

# frank-sdk: the submodule, or a checkout next to it while both change
set(FRANK_SDK_PATH "${CMAKE_CURRENT_LIST_DIR}/frank-sdk" CACHE PATH "frank-sdk checkout")

# The USB ports. Where the native port is the only USB host it is the
# keyboard's, mouse's and pads': no console on M1/M2/OP/PB (their UART0 pins
# are a PS/2 port), the UART on NA/NB/TW/OL. A bench build takes
# -DFRANK_CONSOLE=usb (the native port is then the console, PS/2 the
# keyboard). Z0, FN, FZ, AF keep the SDK's choice: the console on the native
# port, the host on PIO-USB.
if(NOT DEFINED FRANK_CONSOLE)
    if(FRANK_BOARD MATCHES "^(M1|M2|OP|PB)$")
        set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
    elseif(FRANK_BOARD MATCHES "^(NA|NB|TW|OL)$")
        set(FRANK_CONSOLE uart CACHE STRING "Console: usb, uart or none")
    endif()
endif()
if(NOT DEFINED FRANK_USB_HOST AND FRANK_BOARD MATCHES "^(M1|M2|OP|PB|NA|NB|TW|OL)$")
    if(FRANK_CONSOLE STREQUAL "usb")
        set(FRANK_USB_HOST none CACHE STRING "USB host: native, pio or none")
    else()
        set(FRANK_USB_HOST native CACHE STRING "USB host: native, pio or none")
    endif()
endif()

include(${FRANK_SDK_PATH}/cmake/board.cmake)

# The picture: HDMI everywhere, VGA on M1, M2, OP and PB, composite on M2,
# the one-pin composite (cvbs) on PB
set(FRANK_VIDEO_OUT "hdmi" CACHE STRING "Video output: hdmi, vga, composite or cvbs")
if(FRANK_VIDEO_OUT STREQUAL "vga" AND NOT FRANK_BOARD MATCHES "^(M1|M2|OP|PB)$")
    message(FATAL_ERROR "frank-wolf3d: VGA is on M1, M2, OP and PB")
endif()
if(FRANK_VIDEO_OUT STREQUAL "cvbs" AND NOT FRANK_BOARD STREQUAL "PB")
    message(FATAL_ERROR "frank-wolf3d: the one-pin composite (cvbs) is on PB")
endif()
if(FRANK_VIDEO_OUT STREQUAL "composite" AND NOT FRANK_BOARD STREQUAL "M2")
    message(FATAL_ERROR "frank-wolf3d: composite is on M2")
endif()
if(FRANK_HDMI_BACKEND STREQUAL "murm")
    message(FATAL_ERROR "frank-wolf3d: no murm images: its DVI has no 640x480 for the menus (the HDMI image is DVI unless the sound is on HDMI)")
endif()

# The clocks: 378 MHz at least, 504 by default. The image starts at the safe
# ones, 504 / 66 / 66 MHz (CPU / PSRAM / flash; not 378: many TVs take no HDMI from it); the settings' (504 / 126 /
# 126) are put to work at the start (src/wolf_cfg.c). PIO HDMI wants a
# multiple of 252: 504 only. Composite is 504 only (frank-sdk
# docs/gotchas/composite-504-only.md), the one-pin composite 501.
set(WOLF_CPU_FIXED 0)
if(FRANK_VIDEO_OUT STREQUAL "composite")
    set(CPU_SPEED 504)
    set(WOLF_CPU_FIXED 1)
elseif(FRANK_VIDEO_OUT STREQUAL "cvbs")
    set(CPU_SPEED 501)
    set(FRANK_CPU_MHZ 501)   # frank-sdk's, which takes 315 unless told
    set(WOLF_CPU_FIXED 1)
elseif(FRANK_VIDEO_OUT STREQUAL "hdmi" AND (FRANK_HDMI_BACKEND STREQUAL "pio" OR FRANK_BOARD MATCHES "^(M1|Z0)$"))
    set(CPU_SPEED 504)
    set(WOLF_CPU_FIXED 1)
else()
    set(CPU_SPEED 504)
endif()
if(CPU_SPEED GREATER_EQUAL 500)
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_65")
else()
    set(CPU_VOLTAGE "VREG_VOLTAGE_1_50")
endif()
message(STATUS "frank-wolf3d: ${FRANK_BOARD}, ${FRANK_VIDEO_OUT}, ${CPU_SPEED} MHz")

# -DWOLF_BENCH=1: the time each picture takes, to the console
set(WOLF_BENCH 0 CACHE STRING "Speed lines on the console")

# version.txt: "2 0" is 2.00
file(READ "${CMAKE_CURRENT_LIST_DIR}/version.txt" _v)
string(REGEX MATCHALL "[0-9]+" _v "${_v}")
list(GET _v 0 _major)
list(GET _v 1 _minor)
math(EXPR _minor "${_minor}")
if(_minor LESS 10)
    set(_minor "0${_minor}")
endif()
set(FRANK_VERSION "${_major}.${_minor}")

include(${FRANK_SDK_PATH}/pico_sdk_import.cmake)
project(frank-wolf3d C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()
add_subdirectory(${FRANK_SDK_PATH} frank-sdk)

# ---- the engine: its .bss is the game block (src/wolf_mem.h) ----
file(GLOB ENGINE_SOURCES src/wolf3d/*.cpp)
add_library(wolf_engine OBJECT ${ENGINE_SOURCES})
target_include_directories(wolf_engine PRIVATE src src/sdl src/wolf3d)
target_compile_options(wolf_engine PRIVATE -mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp -mfloat-abi=softfp
    -O3 -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections -fwrapv
    -Wno-format-truncation -Wno-stringop-truncation)
set(ENGINE_DEFS
    PROJECT_NAME="frank-wolf3d" PROJECT_VERSION="${FRANK_VERSION}" PROJECT_STRING="frank-wolf3d ${FRANK_VERSION}"
    PROJECT_LOWERNAME="frank"
    ARTSEXTERN DEBUGKEYS DEMOSEXTERN PLAYDEMOLIKEORIGINAL)
target_compile_definitions(wolf_engine PRIVATE ${ENGINE_DEFS})
set_source_files_properties(src/wolf3d/wl_draw.cpp PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")

add_executable(frank-wolf3d
    src/main.c src/wolf_cfg.c src/wolf_files.c src/wolf_games.c src/wolf_glue.cpp src/wolf_input.cpp src/wolf_mem.c
    src/wolf_sound.cpp src/wolf_ui.c src/wolf_video.c src/ui_hal_pico.c src/font6x8.c
    src/opl/emu8950.c src/opl/slot_render.cpp
    src/ui/browser.c src/ui/browser_view.c src/ui/fonts.c src/ui/gfx.c src/ui/ingame.c src/ui/palette.c src/ui/pixfont.c
    src/ui/settings_ui.c src/ui/theme.c src/ui/ui_core.c src/ui/welcome.c src/ui/wolflogo.c
    $<TARGET_OBJECTS:wolf_engine>)
target_include_directories(frank-wolf3d PRIVATE src src/sdl src/wolf3d src/opl src/ui src/ui/fonts)
target_compile_options(frank-wolf3d PRIVATE -O3 $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti -fno-threadsafe-statics>)

# AF has no SRAM for the CRT look's tables
set(WOLF_CRT 1)
if(FRANK_BOARD STREQUAL "AF")
    set(WOLF_CRT 0)
endif()
target_compile_definitions(frank-wolf3d PRIVATE
    ${ENGINE_DEFS}
    EMU8950_NO_WAVE_TABLE_MAP=1 EMU8950_NO_TLL=1 EMU8950_NO_FLOAT=1 EMU8950_NO_TIMER=1 EMU8950_NO_TEST_FLAG=1
    EMU8950_SIMPLER_NOISE=1 EMU8950_SHORT_NOISE_UPDATE_CHECK=1 EMU8950_LINEAR_SKIP=1
    EMU8950_LINEAR_END_OF_NOTE_OPTIMIZATION=1 EMU8950_NO_PERCUSSION_MODE=1 EMU8950_LINEAR=1 EMU8950_ASM=0
    EMU8950_SLOT_RENDER=1 EMU8950_NO_RATECONV=1 USE_EMU8950_OPL=1
    FRANK_VERSION="${FRANK_VERSION}"
    PICO_ON_DEVICE=1
    PICO_MALLOC_PANIC=0
    PICO_CORE1_STACK_SIZE=0
    FRANK_CPU_MHZ=${CPU_SPEED}
    FRANK_VREG=${CPU_VOLTAGE}
    FRANK_PSRAM_MHZ=66
    FRANK_FLASH_MHZ=66
    WOLF_CPU_FIXED=${WOLF_CPU_FIXED}
    WOLF_BENCH=${WOLF_BENCH}
    FRANK_AUDIO_RING=2048
    FRANK_HDMI_AUDIO_RING=2048
    FRANK_CORE1_STACK=4096      # the picture's interrupt and the sound
    FRANK_VIDEO_CRT=${WOLF_CRT}
    FRANK_CONSOLE_LINE=128)
target_link_libraries(frank-wolf3d
    pico_stdlib pico_multicore pico_sync hardware_clocks hardware_dma hardware_pio hardware_irq hardware_interp
    hardware_exception hardware_flash frank_video frank_audio frank_storage frank_input)

set(WOLF_OUT_NAME ${FRANK_VIDEO_OUT})
if(FRANK_VIDEO_OUT STREQUAL "vga" AND FRANK_VGA_BACKEND STREQUAL "pio")
    set(WOLF_OUT_NAME vgapio)
endif()
frank_firmware(frank-wolf3d NAME wolf3d_${WOLF_OUT_NAME})
frank_linker_script(frank-wolf3d STACK_KB 8 BSS_OVERLAY wolf_engine)

# the game block's marks round the engine's .bss
set(_ld_file ${CMAKE_CURRENT_BINARY_DIR}/frank-wolf3d_memmap_frank.ld)
file(READ ${_ld_file} _ld)
set(_from "        .bss.wolf_engine {
            *wolf_engine.dir*(.bss*)
            *wolf_engine.dir*(COMMON)
            *wolf_engine.dir*(.sbss*)
")
string(FIND "${_ld}" "${_from}" _at)
if(_at LESS 0)
    message(FATAL_ERROR "frank-wolf3d: the game block: the SDK's linker script no longer has it as expected")
endif()
string(REPLACE "${_from}" "        .bss.wolf_engine {
            . = ALIGN(8);
            __wolf_block_start__ = .;
            *wolf_engine.dir*(.bss*)
            *wolf_engine.dir*(COMMON)
            *wolf_engine.dir*(.sbss*)
            . = ALIGN(8);
            __wolf_block_end__ = .;
" _ld "${_ld}")
string(APPEND _ld "
ASSERT(__wolf_block_end__ - __wolf_block_start__ >= 640 * 480 + 28 * 1024, \"frank-wolf3d: the game block is smaller than the menus' screen\")
")
file(WRITE ${_ld_file} "${_ld}")
target_link_options(frank-wolf3d PRIVATE -Wl,-Map=frank-wolf3d.map -Wl,--gc-sections)
# the bench console's characters are keys (wolf_input.cpp); ~BOOT~ ~RST~ ~C~ are the SDK's
frank_console_wrap_getchar(frank-wolf3d)
