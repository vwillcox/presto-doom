set(CMAKE_CXX_STANDARD 17)
get_filename_component(PRESTO_PROJECT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(PIMORONI_PICO_PATH "${PRESTO_PROJECT}/build/pimoroni-pico")
include("${PIMORONI_PICO_PATH}/pimoroni_pico_import.cmake")
include(common/pimoroni_bus)
include("${PRESTO_PROJECT}/build/presto/drivers/st7701/st7701_presto.cmake")
if(PRESTO_TIMING_DMA)
    set(panel_source st7701-60-dma.cpp)
else()
    set(panel_source st7701-60.cpp)
endif()
set_property(TARGET st7701_presto PROPERTY INTERFACE_SOURCES "${PRESTO_PROJECT}/build/${panel_source}")
# We write straight into the ST7701 framebuffer. PicoGraphics' unused font
# registry allocates before main(), before DOOM has initialized its allocator.
get_target_property(panel_deps st7701_presto INTERFACE_LINK_LIBRARIES)
list(REMOVE_ITEM panel_deps pico_graphics)
set_property(TARGET st7701_presto PROPERTY INTERFACE_LINK_LIBRARIES "${panel_deps}")
set_property(TARGET doom_tiny PROPERTY CXX_STANDARD 17)
target_link_libraries(doom_tiny PRIVATE st7701_presto hardware_watchdog hardware_i2c)
set(PRESTO_SYS_CLK_MHZ 250 CACHE STRING "System clock in MHz")
set(PRESTO_FLASH_MAX_MHZ 133 CACHE STRING "Fastest QSPI flash clock in MHz")
target_compile_definitions(doom_tiny PRIVATE PRESTO_SYS_CLK_KHZ=${PRESTO_SYS_CLK_MHZ}000
    PRESTO_FLASH_MAX_KHZ=${PRESTO_FLASH_MAX_MHZ}000)
target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/clock.c")
target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/demo_display.cpp" "${PRESTO_PROJECT}/firmware/demo_trace.cpp"
    "${PRESTO_PROJECT}/firmware/qwst_pad.cpp" "${PRESTO_PROJECT}/firmware/doom_pad.cpp")
pico_enable_stdio_uart(doom_tiny 0)
target_compile_definitions(doom_tiny PRIVATE NO_USE_UART=1)
target_include_directories(doom_tiny PRIVATE "${PIMORONI_PICO_PATH}" "${PRESTO_PROJECT}/src" "${PRESTO_PROJECT}/firmware")
if(PRESTO_WHD)
    set(DEMO_DATA "${PRESTO_WHD}")
else()
    set(DEMO_DATA "${CMAKE_SOURCE_DIR}/doom1.whx")
endif()
configure_file("${PRESTO_PROJECT}/firmware/demo_data.S.in" demo_data.S @ONLY)
set_source_files_properties("${CMAKE_BINARY_DIR}/demo_data.S" PROPERTIES OBJECT_DEPENDS "${DEMO_DATA}")
target_sources(doom_tiny PRIVATE "${CMAKE_BINARY_DIR}/demo_data.S")

pico_generate_pio_header(doom_tiny "${PIMORONI_PICO_PATH}/drivers/plasma/ws2812.pio")
target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/speaker.c" "${PRESTO_PROJECT}/firmware/rear_leds.cpp")
target_link_libraries(doom_tiny PRIVATE hardware_pwm hardware_dma)

if(PRESTO_MENU_FONT_WAD)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(menu_font_header "${CMAKE_CURRENT_BINARY_DIR}/presto_menu_font.h")
    add_custom_command(OUTPUT "${menu_font_header}"
        COMMAND Python3::Interpreter "${PRESTO_PROJECT}/tools/menu_font.py"
            "${PRESTO_MENU_FONT_WAD}" "${menu_font_header}"
        DEPENDS "${PRESTO_PROJECT}/tools/menu_font.py" "${PRESTO_MENU_FONT_WAD}" VERBATIM)
    add_custom_target(presto_menu_font DEPENDS "${menu_font_header}")
    add_dependencies(doom_tiny presto_menu_font)
    target_include_directories(doom_tiny PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/wad_menu_label.cpp")
else()
    target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/menu_label.cpp"
    "${PIMORONI_PICO_PATH}/libraries/bitmap_fonts/font8_data.cpp")
endif()

if(PRESTO_FRAME_REFERENCE)
    target_compile_definitions(doom_tiny PRIVATE PRESTO_FRAME_REFERENCE=1)
else()
    target_compile_definitions(doom_tiny PRIVATE PRESTO_FRAME_REFERENCE=0)
endif()

# Tear-free gameplay frames: core 1 writes the panel behind the scan, which
# needs the scan position that only the DMA timing driver provides.
if(PRESTO_TIMING_DMA AND NOT PRESTO_FRAME_REFERENCE)
    target_compile_definitions(doom_tiny PRIVATE PRESTO_PANEL_CHASE=1)
else()
    target_compile_definitions(doom_tiny PRIVATE PRESTO_PANEL_CHASE=0)
endif()

if(PRESTO_AUDIO_RAM)
    target_compile_definitions(doom_tiny PRIVATE PRESTO_AUDIO_RAM=1)
endif()

if(PRESTO_BENCH)
    if(NOT TARGET pico_stdio_usb)
        message(FATAL_ERROR "PRESTO_BENCH needs USB stdio: initialize build/pico-sdk/lib/tinyusb")
    endif()
    # Timing reports over USB serial; USB also lets picotool reboot the board.
    target_compile_definitions(doom_tiny PRIVATE PRESTO_BENCH=1)
    target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/bench.c")
    set_source_files_properties("${PRESTO_PROJECT}/firmware/bench.c" TARGET_DIRECTORY doom_tiny PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/src;${CMAKE_SOURCE_DIR}/src/doom")
    pico_enable_stdio_usb(doom_tiny 1)
    # Give the host time to open the port so boot messages are not lost.
    target_compile_definitions(doom_tiny PRIVATE PICO_STDIO_USB_CONNECT_WAIT_TIMEOUT_MS=2500)
else()
    target_compile_definitions(doom_tiny PRIVATE PRESTO_BENCH=0)
endif()

# Load games from the SD card into PSRAM at boot (full-format .whd files).
if(PRESTO_SD)
    include("${PIMORONI_PICO_PATH}/drivers/fatfs/fatfs.cmake")
    include("${PIMORONI_PICO_PATH}/drivers/sdcard/sdcard.cmake")
    target_compile_definitions(doom_tiny PRIVATE PRESTO_SD=1 SDCARD_SPI_BUS=spi0
        SDCARD_PIN_SPI0_SCK=34 SDCARD_PIN_SPI0_MOSI=35 SDCARD_PIN_SPI0_MISO=36 SDCARD_PIN_SPI0_CS=39)
    target_sources(doom_tiny PRIVATE "${PRESTO_PROJECT}/firmware/psram.c" "${PRESTO_PROJECT}/firmware/sd_game.cpp"
        "${PIMORONI_PICO_PATH}/libraries/bitmap_fonts/font8_data.cpp")
    target_link_libraries(doom_tiny PRIVATE sdcard fatfs)
else()
    target_compile_definitions(doom_tiny PRIVATE PRESTO_SD=0)
endif()
target_link_libraries(doom_tiny PRIVATE hardware_xip_cache)

if(PRESTO_PIEZO_GAIN)
    target_compile_definitions(doom_tiny PRIVATE PRESTO_PIEZO_GAIN=1)
endif()
