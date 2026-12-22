// SPDX-License-Identifier: MIT
#include "input.h"
#include "battery.h"
#include "board.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define POLL_MS      10
#define DEBOUNCE     3          // equal samples in a row
#define BATT_EVERY_S 30

static QueueHandle_t s_q;
static SemaphoreHandle_t s_led;
static volatile bool s_down;

static void led(bool on) { gpio_set_level(PIN_LED, on); }
static bool raw_down(void) { return gpio_get_level(PIN_BUTTON) == 0; }
static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void push(button_event_t e) { xQueueSend(s_q, &e, 0); }

static void task(void *arg)
{
    int64_t since = 0, batt = now_ms();
    int same = 0;
    if (s_down) since = now_ms() - 200;   // held since the wake-up; about 200 ms went into booting
    for (;; vTaskDelay(pdMS_TO_TICKS(POLL_MS))) {
        bool d = raw_down();
        if (d != s_down) {
            if (++same < DEBOUNCE) continue;
            same = 0;
            s_down = d;
            if (d) {
                since = now_ms();
                xSemaphoreTake(s_led, portMAX_DELAY); led(true); vTaskDelay(pdMS_TO_TICKS(40)); led(false); xSemaphoreGive(s_led);
            } else {
                int64_t held = now_ms() - since;
                led(false);
                push(held >= BTN_VERY_LONG_MS ? BTN_VERY_LONG : held >= BTN_LONG_MS ? BTN_LONG : BTN_SHORT);
            }
            continue;
        }
        same = 0;
        if (s_down) {
            int64_t held = now_ms() - since;
            led((held >= BTN_LONG_MS && held < BTN_LONG_MS + 200) || held >= BTN_VERY_LONG_MS);
        } else if (now_ms() - batt > BATT_EVERY_S * 1000) {
            batt = now_ms();
            battery_measure();
        }
    }
}

void input_init(bool woke_by_button)
{
    gpio_config_t l = { .pin_bit_mask = 1ULL << PIN_LED, .mode = GPIO_MODE_OUTPUT };
    gpio_config(&l);
    led(false);
    gpio_config_t b = { .pin_bit_mask = 1ULL << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&b);
    vTaskDelay(pdMS_TO_TICKS(2));
    s_q = xQueueCreate(16, sizeof(button_event_t));
    s_led = xSemaphoreCreateMutex();
    s_down = raw_down();
    if (!s_down) {
        battery_measure();
        if (woke_by_button) push(BTN_SHORT);   // pressed and released while the chip was starting
    }
    if (woke_by_button) { led(true); vTaskDelay(pdMS_TO_TICKS(40)); led(false); }
    xTaskCreate(task, "input", 4096, NULL, 6, NULL);
}

button_event_t input_get(TickType_t wait)
{
    button_event_t e = BTN_NONE;
    xQueueReceive(s_q, &e, wait);
    return e;
}

bool input_button_down(void) { return s_down; }

void led_blink(int times)
{
    xSemaphoreTake(s_led, portMAX_DELAY);
    while (times-- > 0) {
        led(true); vTaskDelay(pdMS_TO_TICKS(60));
        led(false); vTaskDelay(pdMS_TO_TICKS(140));
    }
    xSemaphoreGive(s_led);
}
