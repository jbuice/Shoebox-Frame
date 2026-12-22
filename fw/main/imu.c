// SPDX-License-Identifier: MIT
#include "imu.h"
#include "board.h"
#include "epd.h"
#include "driver/gpio.h"
#include "esp_log.h"

uint8_t imu_power_down(void)
{
    if (epd_bus_init()) return 0;
    spi_device_handle_t dev;
    spi_device_interface_config_t cfg = { .clock_speed_hz = 1000000, .mode = 0, .spics_io_num = PIN_IMU_CS,
                                          .queue_size = 1, .command_bits = 8, .flags = SPI_DEVICE_HALFDUPLEX };
    if (spi_bus_add_device(epd_spi_host(), &cfg, &dev)) return 0;
    spi_transaction_t id = { .cmd = 0x80 | 0x0F, .rxlength = 8, .flags = SPI_TRANS_USE_RXDATA };   // WHO_AM_I
    uint8_t who = spi_device_polling_transmit(dev, &id) ? 0 : id.rx_data[0];
    if (who == 0x6A) {
        spi_transaction_t rst = { .cmd = 0x12, .length = 8, .flags = SPI_TRANS_USE_TXDATA, .tx_data = { 0x01 } };  // SW_RESET
        spi_device_polling_transmit(dev, &rst);
    }
    spi_bus_remove_device(dev);
    gpio_set_direction(PIN_IMU_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_IMU_CS, 1);
    ESP_LOGI("imu", "motion sensor id %02x%s", who, who == 0x6A ? ", powered down" : " (not recognised, left alone)");
    return who;
}
