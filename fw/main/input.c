// SPDX-License-Identifier: MIT
#include "input.h"
#include "battery.h"
#include "bench.h"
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
static volatile bool s_down, s_stuck;
static bool s_minute;               // see BTN_MINUTE_MS: only the press that has begun before this start
static bool s_flashed, s_let_go;    // input_flash has answered the press already; the button was up meanwhile
static volatile bool s_release;     // it was let go, and the event about that is not in the queue yet
static volatile bool s_want;        // somebody waits for a measurement
static volatile int s_got;

static void led(bool on) { gpio_set_level(PIN_LED, on); }
static bool raw_down(void) { return gpio_get_level(PIN_BUTTON) == 0 || bench_button(); }
static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void push(button_event_t e) { xQueueSend(s_q, &e, 0); }

static void task(void *arg)
{
    int64_t since = 0, batt = now_ms();
    int same = 0;
    if (s_down && s_let_go) since = now_ms();       // (otherwise it is held since the wake-up)
    for (;; vTaskDelay(pdMS_TO_TICKS(POLL_MS))) {
        bool d = raw_down();
        if (d != s_down) {
            if (++same < DEBOUNCE) continue;
            same = 0;
            s_release = !d;          // before s_down: nobody may find "not pressed" and no event
            s_down = d;
            if (d) {
                since = now_ms();
                xSemaphoreTake(s_led, portMAX_DELAY); led(true); vTaskDelay(pdMS_TO_TICKS(40)); led(false); xSemaphoreGive(s_led);
            } else {
                int64_t held = now_ms() - since;
                led(false);
                if (!s_stuck) {
                    batt = now_ms();
                    battery_measure();      // before the event: whoever acts on it finds a fresh value
                    push(s_minute ? BTN_SHORT : held >= BTN_VERY_LONG_MS ? BTN_VERY_LONG : held >= BTN_LONG_MS ? BTN_LONG : BTN_SHORT);
                }
                s_stuck = s_minute = false;
                s_release = false;
            }
            continue;
        }
        same = 0;
        if (s_down) {
            int64_t held = now_ms() - since;
            if (held >= (s_minute ? BTN_MINUTE_MS : BTN_STUCK_MS)) s_stuck = true;
            led(!s_stuck && (s_minute || (held >= BTN_LONG_MS && held < BTN_LONG_MS + 200) || held >= BTN_VERY_LONG_MS));
            if (s_want) { s_got = -1; s_want = false; }
        } else if (s_want || now_ms() - batt > BATT_EVERY_S * 1000) {
            batt = now_ms();
            s_got = battery_measure();
            s_want = false;
        }
    }
}

int input_battery_now(void)
{
    s_want = true;
    for (int i = 0; i < 50 && s_want; i++) vTaskDelay(pdMS_TO_TICKS(10));
    if (s_want) return -1;
    return s_got;
}

static void led_init(void)
{
    led(false);
    gpio_config(&(gpio_config_t){ .pin_bit_mask = 1ULL << PIN_LED, .mode = GPIO_MODE_OUTPUT });
}
void input_flash(int times)
{
    led_init();
    for (int i = 0; i < times; i++) {
        led(true); vTaskDelay(pdMS_TO_TICKS(times > 1 ? 60 : 20)); led(false);
        s_let_go |= !input_look();
        if (times > 1) vTaskDelay(pdMS_TO_TICKS(140));
    }
    s_flashed = true;
}

bool input_look(void)
{
    gpio_config(&(gpio_config_t){ .pin_bit_mask = 1ULL << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE });
    vTaskDelay(pdMS_TO_TICKS(2));
    return raw_down();
}

bool input_init(bool woke_by_button, bool was_stuck, bool for_a_minute)
{
    led_init();
    bool down = input_look();
    s_q = xQueueCreate(16, sizeof(button_event_t));
    s_led = xSemaphoreCreateMutex();
    if (!s_q || !s_led) return false;
    s_down = down;
    s_stuck = s_down && was_stuck;
    s_minute = s_down && for_a_minute;
    if (!s_down) battery_measure();
    if (woke_by_button && (!s_down || s_let_go)) push(BTN_SHORT);       // pressed and released while the chip was starting
    if (woke_by_button && !s_flashed) { led(true); vTaskDelay(pdMS_TO_TICKS(40)); led(false); }
    return xTaskCreate(task, "input", 4096, NULL, 6, NULL) == pdPASS;
}

button_event_t input_get(TickType_t wait)
{
    button_event_t e = BTN_NONE;
    xQueueReceive(s_q, &e, wait);
    return e;
}

bool input_button_down(void) { return s_down && !s_stuck; }
// The order counts: pin, down, let go, event in the queue.
bool input_idle(void) { return (s_stuck || (!raw_down() && !s_down)) && !s_release && !uxQueueMessagesWaiting(s_q); }
bool input_button_stuck(void) { return s_stuck; }

void led_blink(int times)
{
    xSemaphoreTake(s_led, portMAX_DELAY);
    while (times-- > 0) {
        led(true); vTaskDelay(pdMS_TO_TICKS(60));
        led(false); vTaskDelay(pdMS_TO_TICKS(140));
    }
    xSemaphoreGive(s_led);
}
