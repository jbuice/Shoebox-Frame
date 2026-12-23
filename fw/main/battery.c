// SPDX-License-Identifier: MIT
#include "battery.h"
#include "bench.h"
#include "board.h"
#include <stdlib.h>
#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static int measure(void)
{
    adc_oneshot_unit_handle_t adc;
    adc_oneshot_unit_init_cfg_t uc = { .unit_id = ADC_UNIT_1 };
    if (adc_oneshot_new_unit(&uc, &adc)) return -1;
    gpio_set_pull_mode(PIN_BUTTON, GPIO_FLOATING);
    adc_oneshot_chan_cfg_t cc = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    adc_oneshot_config_channel(adc, ADC_CHANNEL_2, &cc);
    adc_cali_curve_fitting_config_t cal = { .unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_2, .atten = ADC_ATTEN_DB_12,
                                            .bitwidth = ADC_BITWIDTH_DEFAULT };
    adc_cali_handle_t ch = NULL;
    int s[15], n = 0;
    if (adc_cali_create_scheme_curve_fitting(&cal, &ch) == ESP_OK) {
        esp_rom_delay_us(300);   // let the divider settle after the pull-up is off
        for (int i = 0; i < 15; i++) {
            int raw, mv;
            if (!adc_oneshot_read(adc, ADC_CHANNEL_2, &raw) && !adc_cali_raw_to_voltage(ch, raw, &mv)) s[n++] = mv;
            esp_rom_delay_us(50);
        }
        adc_cali_delete_scheme_curve_fitting(ch);
    }
    adc_oneshot_del_unit(adc);
    // back to a button input
    gpio_config_t b = { .pin_bit_mask = 1ULL << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&b);
    if (n < 9) return bench_adc(-1);
    qsort(s, n, sizeof s[0], cmp);
    int mv = bench_adc(s[n / 2] * 145 / 100);   // board divider, factor from the stock firmware
    return mv < 2800 || mv > 4400 ? -1 : mv;    // button held or no battery
}

static int s_mv = -1;
static int64_t s_at;
int battery_measure(void)
{
    int mv = -1;
    for (int i = 0; i < 3 && mv < 0; i++) {
        if (i) vTaskDelay(pdMS_TO_TICKS(10));
        if (gpio_get_level(PIN_BUTTON) == 0) break;                  // pressed meanwhile
        mv = measure();
    }
    s_at = esp_timer_get_time();
    return s_mv = mv;                           // a failure replaces the old value: nobody may rely on that any more
}
int battery_mv(void) { return esp_timer_get_time() - s_at < 90 * 1000000ll ? s_mv : -1; }
