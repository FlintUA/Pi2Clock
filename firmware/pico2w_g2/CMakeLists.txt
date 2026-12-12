cmake_minimum_required(VERSION 3.13)

# Pi2Clock G2 firmware (skeleton). Shared, hardware-neutral modules come from ../common.
if (NOT DEFINED PICO_SDK_PATH)
    if (DEFINED ENV{PICO_SDK_PATH})
        set(PICO_SDK_PATH "$ENV{PICO_SDK_PATH}")
    else()
        message(FATAL_ERROR "PICO_SDK_PATH is required")
    endif()
endif()
set(PICO_BOARD pico2_w CACHE STRING "Board")
include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")

project(pi2clock_g2 C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

get_filename_component(COMMON "${CMAKE_CURRENT_LIST_DIR}/../common" ABSOLUTE)
add_executable(pi2clock_g2
    main.c
    app/alarms.c
    app/calendar.c
    app/menu.c
    app/chimes.c
    app/speech.c
    app/kws.c
    app/library.c
    app/quiet.c
    app/i18n.c
    app/signals.c
    app/player.c
    app/settings.c
    app/timers.c
    app/ui.c
    drivers/audio_out.c
    drivers/bme280.c
    drivers/card.c
    drivers/diskio.c
    drivers/ds3231.c
    drivers/inputs.c
    drivers/leds.c
    drivers/mic.c
    drivers/ssd1322.c
    ${COMMON}/app/alarm_engine.c
    ${COMMON}/app/birthday.c
    ${COMMON}/app/clock_time.c
    ${COMMON}/app/music_sleep.c
    ${COMMON}/app/timer_controls.c
    ${COMMON}/drivers/sd_spi.c
    ${COMMON}/third_party/fatfs/ff.c
    ${COMMON}/third_party/fatfs/ffunicode.c
    ${COMMON}/services/network_time.c
    ${COMMON}/services/wifi_scan.c
    app/wifi_direct.c
)
# Ten alarms in G2 (user request 2026-11-30); the shared engine defaults to five for G1.
target_compile_definitions(pi2clock_g2 PRIVATE CLOCK_ALARM_COUNT=10u CLOCK_ENABLE_DIRECT_WIFI=1)
# pico-examples: the DHCP server of the direct Wi-Fi (0.10.0) and the Bluetooth configuration.
if(NOT DEFINED PICO_EXAMPLES_PATH)
    get_filename_component(_pico_home "${PICO_SDK_PATH}/../.." ABSOLUTE)
    set(PICO_EXAMPLES_PATH "${_pico_home}/pico-examples")
endif()
set(_dhcp "${PICO_EXAMPLES_PATH}/pico_w/wifi/access_point/dhcpserver")
if(NOT EXISTS "${_dhcp}/dhcpserver.c")
    message(FATAL_ERROR "Set PICO_EXAMPLES_PATH to your pico-examples checkout (DHCP server of the direct Wi-Fi)")
endif()
target_sources(pi2clock_g2 PRIVATE "${_dhcp}/dhcpserver.c")
# The phone page (0.12.0): web/index.html, gzip-compressed into a C array at build time.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_web_out "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(OUTPUT "${_web_out}/web_page.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_web_out}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/web/embed.py" "${CMAKE_CURRENT_LIST_DIR}/web/index.html" "${_web_out}/web_page.h"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/web/index.html" "${CMAKE_CURRENT_LIST_DIR}/web/embed.py"
    VERBATIM)
add_custom_target(g2_web_page DEPENDS "${_web_out}/web_page.h")
add_dependencies(pi2clock_g2 g2_web_page)
target_include_directories(pi2clock_g2 PRIVATE "${_web_out}")
target_include_directories(pi2clock_g2 PRIVATE "${_dhcp}")
target_include_directories(pi2clock_g2 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/app ${CMAKE_CURRENT_LIST_DIR}/drivers
    ${COMMON}/app ${COMMON}/drivers ${COMMON}/services ${COMMON}/third_party/fatfs)
pico_generate_pio_header(pi2clock_g2 ${CMAKE_CURRENT_LIST_DIR}/drivers/i2s_out.pio)
pico_generate_pio_header(pi2clock_g2 ${CMAKE_CURRENT_LIST_DIR}/drivers/ws2812.pio)
pico_generate_pio_header(pi2clock_g2 ${CMAKE_CURRENT_LIST_DIR}/drivers/i2s_in.pio)

# Helix MP3 decoder: the same pinned checkout as G1 (third_party/Helix-MP3-Decoder).
set(G2_HELIX_PATH "${CMAKE_CURRENT_LIST_DIR}/../../third_party/Helix-MP3-Decoder" CACHE PATH "Helix-MP3-Decoder checkout")
if(NOT EXISTS "${G2_HELIX_PATH}/src/helix_mp3.h")
    message(FATAL_ERROR "Set G2_HELIX_PATH to the Helix-MP3-Decoder checkout")
endif()
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${G2_HELIX_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/helix_mp3_build")

target_link_libraries(pi2clock_g2 pico_stdlib pico_flash hardware_i2c hardware_spi hardware_pio hardware_dma hardware_flash
    pico_cyw43_arch_lwip_threadsafe_background pico_rand helix_mp3 m)
# Bluetooth speakers (0.9.0): the A2DP source of G1 (firmware/common/bt), built the same way - the BTstack
# example of the installed SDK patched at configure time (not redistributed).
option(G2_ENABLE_BT "Bluetooth A2DP speakers" ON)
if(G2_ENABLE_BT)
    if(NOT EXISTS "${PICO_EXAMPLES_PATH}/bluetooth/config/btstack_config_common.h")
        message(FATAL_ERROR "Set PICO_EXAMPLES_PATH to your pico-examples checkout (or -DG2_ENABLE_BT=OFF)")
    endif()
    set(_bt "${CMAKE_CURRENT_LIST_DIR}/../common/bt")
    set(_a2dp_orig "${PICO_SDK_PATH}/lib/btstack/example/a2dp_source_demo.c")
    set(_a2dp_generated "${CMAKE_CURRENT_BINARY_DIR}/clock_a2dp_source_generated.c")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_a2dp_orig}" "${_bt}/patch_a2dp_source.cmake")
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DUPSTREAM_SOURCE=${_a2dp_orig}" "-DPATCHED_SOURCE=${_a2dp_generated}"
        "-DAUTO_TARGET_ADDR=" "-DMAX_BITPOOL=53" -P "${_bt}/patch_a2dp_source.cmake" RESULT_VARIABLE _patch_result)
    if(NOT _patch_result EQUAL 0)
        message(FATAL_ERROR "Could not prepare the A2DP source from the installed SDK")
    endif()
    target_sources(pi2clock_g2 PRIVATE "${_a2dp_generated}" "${PICO_SDK_PATH}/lib/btstack/src/btstack_audio_generator.c"
        ${COMMON}/audio/pcm_ring.c)
    target_include_directories(pi2clock_g2 PRIVATE "${_bt}" "${COMMON}/audio" "${PICO_EXAMPLES_PATH}/bluetooth/config"
        "${PICO_SDK_PATH}/lib/btstack/3rd-party/hxcmod-player" "${PICO_SDK_PATH}/lib/btstack/3rd-party/hxcmod-player/mods")
    target_link_libraries(pi2clock_g2 pico_btstack_cyw43 pico_btstack_ble pico_btstack_classic pico_btstack_sbc_encoder)
    target_compile_definitions(pi2clock_g2 PRIVATE G2_ENABLE_BT=1)
    message(STATUS "G2: Bluetooth A2DP enabled")
endif()

file(GLOB _g2_own_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.c" "${CMAKE_CURRENT_LIST_DIR}/app/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/drivers/*.c")
set_property(SOURCE ${_g2_own_sources} APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Wno-unused-parameter)
pico_enable_stdio_usb(pi2clock_g2 1)
pico_enable_stdio_uart(pi2clock_g2 0)
pico_add_extra_outputs(pi2clock_g2)
