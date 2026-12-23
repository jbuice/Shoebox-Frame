// SPDX-License-Identifier: MIT
#include "imu.h"
#include "board.h"
#include "epd.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

static int rd(spi_device_handle_t dev, uint8_t reg)
{
    spi_transaction_t t = { .cmd = 0x80 | reg, .rxlength = 8, .flags = SPI_TRANS_USE_RXDATA };
    return spi_device_polling_transmit(dev, &t) ? -1 : t.rx_data[0];
}

imu_state_t imu_power_down(void)
{
    imu_state_t s = { 0 };
    if (epd_bus_init()) return s;
    spi_device_handle_t dev;
    spi_device_interface_config_t cfg = { .clock_speed_hz = 1000000, .mode = 0, .spics_io_num = PIN_IMU_CS,
                                          .queue_size = 1, .command_bits = 8, .flags = SPI_DEVICE_HALFDUPLEX };
    if (spi_bus_add_device(epd_spi_host(), &cfg, &dev)) return s;
    for (int i = 0; i < 3 && !s.off; i++) {
        int who = rd(dev, 0x0F);                                                    // WHO_AM_I
        s.id = who < 0 ? 0 : (uint8_t)who;
        if (s.id != 0x6A) continue;
        spi_transaction_t rst = { .cmd = 0x12, .length = 8, .flags = SPI_TRANS_USE_TXDATA, .tx_data = { 0x01 } };  // SW_RESET
        spi_device_polling_transmit(dev, &rst);
        esp_rom_delay_us(200);                                                      // takes 50 us
        s.off = rd(dev, 0x10) == 0 && rd(dev, 0x11) == 0;                           // CTRL1_XL, CTRL2_G: rate 0 = power-down
    }
    spi_bus_remove_device(dev);
    gpio_set_direction(PIN_IMU_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_IMU_CS, 1);
    ESP_LOGI("imu", "motion sensor id %02x: %s", s.id, s.off ? "off" : s.id == 0x6A ? "does not switch off" : "not recognised, left alone");
    return s;
}
