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
)
# Ten alarms in G2 (user request 2026-11-30); the shared engine defaults to five for G1.
target_compile_definitions(pi2clock_g2 PRIVATE CLOCK_ALARM_COUNT=10u)
target_include_directories(pi2clock_g2 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/app ${CMAKE_CURRENT_LIST_DIR}/drivers
    ${COMMON}/app ${COMMON}/drivers ${COMMON}/services ${COMMON}/third_party/fatfs)
pico_generate_pio_header(pi2clock_g2 ${CMAKE_CURRENT_LIST_DIR}/drivers/i2s_out.pio)
pico_generate_pio_header(pi2clock_g2 ${CMAKE_CURRENT_LIST_DIR}/drivers/ws2812.pio)

# Helix MP3 decoder: the same pinned checkout as G1 (third_party/Helix-MP3-Decoder).
set(G2_HELIX_PATH "${CMAKE_CURRENT_LIST_DIR}/../../third_party/Helix-MP3-Decoder" CACHE PATH "Helix-MP3-Decoder checkout")
if(NOT EXISTS "${G2_HELIX_PATH}/src/helix_mp3.h")
    message(FATAL_ERROR "Set G2_HELIX_PATH to the Helix-MP3-Decoder checkout")
endif()
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${G2_HELIX_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/helix_mp3_build")

target_link_libraries(pi2clock_g2 pico_stdlib pico_flash hardware_i2c hardware_spi hardware_pio hardware_dma hardware_flash
    pico_cyw43_arch_lwip_threadsafe_background helix_mp3 m)
file(GLOB _g2_own_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.c" "${CMAKE_CURRENT_LIST_DIR}/app/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/drivers/*.c")
set_property(SOURCE ${_g2_own_sources} APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Wno-unused-parameter)
pico_enable_stdio_usb(pi2clock_g2 1)
pico_enable_stdio_uart(pi2clock_g2 0)
pico_add_extra_outputs(pi2clock_g2)
