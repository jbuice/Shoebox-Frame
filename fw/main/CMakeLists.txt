set(srcs "main.c" "epd.c" "guard.c" "battery.c" "input.c" "transport.c" "commands.c" "proto_core.c"
         "store.c" "store_core.c" "show_core.c" "settings.c" "three_core.c" "note.c" "display.c" "draw.c" "sleep.c" "imu.c")
# Fault injection for the bench: never part of a release (idf.py -DPICPAK_BENCH=1, see build.sh)
if(PICPAK_BENCH)
    list(APPEND srcs "bench.c")
endif()
idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_spi esp_driver_usb_serial_jtag esp_adc esp_partition spi_flash
             app_update esp_app_format esp_timer esp_hw_support esp_rom hal soc)
if(PICPAK_BENCH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PICPAK_BENCH=${PICPAK_BENCH})
endif()
