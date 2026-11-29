cmake_minimum_required(VERSION 3.13)

# Pi2Clock G2 hardware test: SSD1322 OLED, SPI microSD and DS3231 on the G2 prototype.
# Standalone program; uses the shared SD/FAT32 drivers from ../common.
if (NOT DEFINED PICO_SDK_PATH)
    if (DEFINED ENV{PICO_SDK_PATH})
        set(PICO_SDK_PATH "$ENV{PICO_SDK_PATH}")
    else()
        message(FATAL_ERROR "PICO_SDK_PATH is required")
    endif()
endif()
set(PICO_BOARD pico2_w CACHE STRING "Board")
include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")

project(g2_hardware_test C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(COMMON "${CMAKE_CURRENT_LIST_DIR}/../common")
add_executable(g2_hardware_test
    main.c
    ssd1322.c
    ds3231.c
    sd_diag.c
    audio_out.c
    player.c
    wifi_test.c
    mic.c
    bme280.c
    keys.c
    leds.c
    ${COMMON}/drivers/sd_spi.c
    ${COMMON}/drivers/sd_fat32.c
    ${COMMON}/app/music_catalog.c
)
target_include_directories(g2_hardware_test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR} ${COMMON}/drivers ${COMMON}/app)
target_compile_options(g2_hardware_test PRIVATE -Wall -Wextra)
pico_generate_pio_header(g2_hardware_test ${CMAKE_CURRENT_LIST_DIR}/i2s_out.pio)
pico_generate_pio_header(g2_hardware_test ${CMAKE_CURRENT_LIST_DIR}/i2s_in.pio)
pico_generate_pio_header(g2_hardware_test ${CMAKE_CURRENT_LIST_DIR}/ws2812.pio)
# Helix MP3 decoder: the same pinned checkout as G1 (third_party/Helix-MP3-Decoder).
set(G2_HELIX_PATH "${CMAKE_CURRENT_LIST_DIR}/../../third_party/Helix-MP3-Decoder" CACHE PATH "Helix-MP3-Decoder checkout")
if(NOT EXISTS "${G2_HELIX_PATH}/src/helix_mp3.h")
    message(FATAL_ERROR "Set G2_HELIX_PATH to the Helix-MP3-Decoder checkout")
endif()
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${G2_HELIX_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/helix_mp3_build")
target_link_libraries(g2_hardware_test pico_stdlib hardware_i2c hardware_spi hardware_pio hardware_dma helix_mp3 m
    pico_cyw43_arch_lwip_threadsafe_background)
pico_enable_stdio_usb(g2_hardware_test 1)
pico_enable_stdio_uart(g2_hardware_test 0)
pico_add_extra_outputs(g2_hardware_test)
