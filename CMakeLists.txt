# calczip -- zip tools for the PicoCalc's shell: unzip (zip to come).
#
# Build (Pico SDK 2.x):
#   git submodule update --init
#   cmake -S . -B build -DPICO_SDK_PATH=/path/to/pico-sdk
#   cmake --build build          ->  build/unzip.uf2
cmake_minimum_required(VERSION 3.13)
set(CMAKE_C_STANDARD 11)
set(PICO_BOARD pico2_w CACHE STRING "Board type")
include(pico_sdk_import.cmake)
project(calczip C CXX ASM)
pico_sdk_init()

set(MODULES ${CMAKE_CURRENT_LIST_DIR}/modules)
set(TS ${MODULES}/picocalc-text-starter)
set(DRV ${TS}/drivers)
set(MINIZ ${MODULES}/miniz)
include(${MODULES}/picocalc-extras/fatfs/fatfs.cmake)
picocalc_fatfs(${TS})		# the SD card, with FatFs
include(${MODULES}/picocalc-extras/picker/picker.cmake)

add_executable(unzip
    src/unzip.c
    ${MINIZ}/miniz.c ${MINIZ}/miniz_tinfl.c ${MINIZ}/miniz_zip.c
    ${DRV}/picocalc.c ${DRV}/display.c ${DRV}/clib.c ${DRV}/audio.c ${DRV}/onboard_led.c
    ${DRV}/font-5x10.c ${DRV}/font-8x10.c
    ${DRV}/keyboard.c ${DRV}/lcd.c ${DRV}/southbridge.c
)
pico_generate_pio_header(unzip ${DRV}/audio.pio)
target_include_directories(unzip PRIVATE src ${MINIZ} ${TS} ${DRV} ${MODULES}/picocalc-shell/include)
# miniz: reading zip files only
target_compile_definitions(unzip PRIVATE PICO_MALLOC_PANIC=0
    MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_DEFLATE_APIS)
pico_set_program_name(unzip "unzip")
pico_set_program_version(unzip "1.0")
pico_enable_stdio_uart(unzip 0)
pico_enable_stdio_usb(unzip 0)
target_link_libraries(unzip picocalc_picker picocalc_fs
    pico_stdlib pico_status_led hardware_gpio hardware_i2c hardware_spi hardware_pio
    hardware_clocks hardware_powman)
pico_add_extra_outputs(unzip)
