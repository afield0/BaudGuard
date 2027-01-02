cmake_minimum_required(VERSION 3.16)
set(PICO_BOARD pico2)
set(PICO_FLASH_SIZE_BYTES 2097152)
set(PICO_NO_PICOTOOL 1)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(baudguard_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
# Keep the hardware build and the native USB simulation on the same release.
# The Pico SDK's bundled TinyUSB is older and has a CDC RX allocation bug.
if(NOT PICO_TINYUSB_PATH)
    if(DEFINED ENV{PICO_TINYUSB_PATH} AND NOT "$ENV{PICO_TINYUSB_PATH}" STREQUAL "")
        set(PICO_TINYUSB_PATH "$ENV{PICO_TINYUSB_PATH}")
    else()
        get_filename_component(PICO_TINYUSB_PATH "${CMAKE_CURRENT_LIST_DIR}/../third_party/tinyusb" ABSOLUTE)
    endif()
endif()
if(NOT EXISTS "${PICO_TINYUSB_PATH}/src/tusb_option.h")
    message(FATAL_ERROR "Initialize TinyUSB from the repository root: git submodule update --init firmware/bench/third_party/tinyusb")
endif()
pico_sdk_init()

add_executable(loader loader.c)
target_link_libraries(loader pico_stdlib hardware_flash hardware_watchdog)
pico_set_binary_type(loader no_flash)

add_executable(bridge main.c ethernet.c discovery.c usb.c)
target_include_directories(bridge PRIVATE . ../common)
target_link_libraries(bridge pico_stdlib hardware_watchdog hardware_adc hardware_spi pico_unique_id
    tinyusb_host pico_lwip_nosys)
target_compile_definitions(bridge PRIVATE PICO_STACK_SIZE=0x1000)
foreach(target loader bridge)
    set_target_properties(${target} PROPERTIES LINKER_LANGUAGE C)
    pico_enable_stdio_uart(${target} 0)
    pico_enable_stdio_usb(${target} 0)
    pico_add_bin_output(${target})
endforeach()

set_source_files_properties(loader.c main.c ethernet.c discovery.c usb.c PROPERTIES
    COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
