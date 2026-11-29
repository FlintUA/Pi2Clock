cmake_minimum_required(VERSION 3.13)

# Pi2Clock G2 hardware test: SSD1322 OLED, SPI microSD and DS3231 on the G2 prototype.
# Standalone program; reuses the G1 SD/FAT32 drivers from ../pico2w_c unchanged.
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

set(G1 "${CMAKE_CURRENT_LIST_DIR}/../pico2w_c")
add_executable(g2_hardware_test
    main.c
    ssd1322.c
    ds3231.c
    sd_diag.c
    ${G1}/drivers/sd_spi.c
    ${G1}/drivers/sd_fat32.c
    ${G1}/app/music_catalog.c
)
target_include_directories(g2_hardware_test PRIVATE
    ${CMAKE_CURRENT_LIST_DIR} ${G1}/drivers ${G1}/app)
target_compile_options(g2_hardware_test PRIVATE -Wall -Wextra)
target_link_libraries(g2_hardware_test pico_stdlib hardware_i2c hardware_spi)
pico_enable_stdio_usb(g2_hardware_test 1)
pico_enable_stdio_uart(g2_hardware_test 0)
pico_add_extra_outputs(g2_hardware_test)
