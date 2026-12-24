// SPDX-License-Identifier: MIT
// What the firmware calls of ESP-IDF, as far as board.c simulates it. build.sh puts this file in the place of ESP-IDF's own headers; only those of
// the settings storage (nvs), of esp_partition and the error codes are the original ones.
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
// ---- the chip's own clock and end instead of the computer's ----
time_t sim_time(time_t *t);
int sim_gettimeofday(struct timeval *t, void *z);
int sim_settimeofday(const struct timeval *t, const void *z);
void sim_abort(void) __attribute__((noreturn));
#ifndef BOARD_ITSELF
#define time(p) sim_time(p)
#define gettimeofday(...) sim_gettimeofday(__VA_ARGS__)
#define settimeofday(...) sim_settimeofday(__VA_ARGS__)
#define abort() sim_abort()
#endif
// ---- memory that survives ----
#define RTC_DATA_ATTR __attribute__((section("rtc_data")))
#define RTC_NOINIT_ATTR __attribute__((section("rtc_noinit")))
#define RTC_IRAM_ATTR
#define RTC_RODATA_ATTR
#define IRAM_ATTR
#define DRAM_ATTR
#define EXT_RAM_BSS_ATTR
#define WORD_ALIGNED_ATTR
#define FORCE_INLINE_ATTR static inline
#define FLAG_ATTR(type)
#define IDF_DEPRECATED(reason)
#include "esp_err.h"
#include "esp_bit_defs.h"
// ---- log ----
void sim_log(char level, const char *tag, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#define ESP_LOGE(tag, ...) sim_log('E', tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) sim_log('W', tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) sim_log('I', tag, __VA_ARGS__)
#define ESP_LOGD(tag, ...) do { if (0) sim_log('D', tag, __VA_ARGS__); } while (0)
#define ESP_LOGV ESP_LOGD
typedef int (*vprintf_like_t)(const char *, va_list);
vprintf_like_t esp_log_set_vprintf(vprintf_like_t f);
int esp_rom_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define ESP_RETURN_ON_ERROR(x, tag, ...) do { esp_err_t e_ = (x); if (e_) { ESP_LOGE(tag, __VA_ARGS__); return e_; } } while (0)
// ---- FreeRTOS, 1000 ticks a second ----
typedef uint32_t TickType_t;
typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef struct sim_task *TaskHandle_t;
typedef struct sim_queue *QueueHandle_t, *SemaphoreHandle_t;
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define pdTICKS_TO_MS(t) ((TickType_t)(t))
#define portTICK_PERIOD_MS 1
#define portMAX_DELAY 0xFFFFFFFFu
#define pdPASS 1
#define pdTRUE 1
#define pdFALSE 0
BaseType_t xTaskCreate(void (*fn)(void *), const char *name, uint32_t stack, void *arg, UBaseType_t prio, TaskHandle_t *out);
void vTaskDelay(TickType_t t);
TickType_t xTaskGetTickCount(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait);
BaseType_t xTaskNotifyGive(TaskHandle_t t);
QueueHandle_t xQueueCreate(UBaseType_t n, UBaseType_t size);
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait);
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q);
SemaphoreHandle_t xSemaphoreCreateMutex(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t s);
static inline BaseType_t xPortInIsrContext(void) { return 0; }
// ---- timers, watchdog, system ----
int64_t esp_timer_get_time(void);
typedef struct sim_timer *esp_timer_handle_t;
typedef enum { ESP_TIMER_TASK } esp_timer_dispatch_t;
typedef struct { void (*callback)(void *); void *arg; esp_timer_dispatch_t dispatch_method; const char *name; bool skip_unhandled_events; } esp_timer_create_args_t;
esp_err_t esp_timer_create(const esp_timer_create_args_t *a, esp_timer_handle_t *out);
esp_err_t esp_timer_start_once(esp_timer_handle_t t, uint64_t us);
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us);
esp_err_t esp_timer_stop(esp_timer_handle_t t);
bool esp_timer_is_active(esp_timer_handle_t t);
esp_err_t esp_task_wdt_add(TaskHandle_t t);
esp_err_t esp_task_wdt_delete(TaskHandle_t t);
esp_err_t esp_task_wdt_reset(void);
typedef enum { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_SDIO,
               ESP_RST_USB, ESP_RST_JTAG, ESP_RST_EFUSE, ESP_RST_PWR_GLITCH, ESP_RST_CPU_LOCKUP } esp_reset_reason_t;
esp_reset_reason_t esp_reset_reason(void);
void esp_restart(void) __attribute__((noreturn));
uint32_t esp_get_minimum_free_heap_size(void);
uint32_t esp_get_free_heap_size(void);
#define MALLOC_CAP_DMA 8
#define MALLOC_CAP_8BIT 4
#define MALLOC_CAP_INTERNAL 0x800
static inline void *heap_caps_malloc(size_t n, uint32_t caps) { (void)caps; return malloc(n); }
static inline void heap_caps_free(void *p) { free(p); }
esp_err_t esp_efuse_mac_get_default(uint8_t *mac);
uint32_t esp_random(void);
typedef struct { char version[32], project_name[32]; } esp_app_desc_t;
const esp_app_desc_t *esp_app_get_description(void);
int esp_app_get_elf_sha256(char *dst, size_t size);
// ---- loader records ----
#include "esp_partition.h"
typedef enum { ESP_OTA_IMG_NEW = 0, ESP_OTA_IMG_PENDING_VERIFY = 1, ESP_OTA_IMG_VALID = 2, ESP_OTA_IMG_INVALID = 3, ESP_OTA_IMG_ABORTED = 4, ESP_OTA_IMG_UNDEFINED = -1 } esp_ota_img_states_t;
const esp_partition_t *esp_ota_get_running_partition(void);
const esp_partition_t *esp_ota_get_boot_partition(void);
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from);
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *d);
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void);
esp_err_t esp_flash_read(esp_flash_t *chip, void *buf, uint32_t at, uint32_t n);
esp_err_t esp_flash_write(esp_flash_t *chip, const void *buf, uint32_t at, uint32_t n);
esp_err_t esp_flash_erase_region(esp_flash_t *chip, uint32_t at, uint32_t n);
// ---- pins ----
typedef int gpio_num_t;
typedef enum { GPIO_MODE_DISABLE, GPIO_MODE_INPUT, GPIO_MODE_OUTPUT, GPIO_MODE_INPUT_OUTPUT } gpio_mode_t;
typedef enum { GPIO_PULLUP_DISABLE, GPIO_PULLUP_ENABLE } gpio_pullup_t;
typedef enum { GPIO_PULLDOWN_DISABLE, GPIO_PULLDOWN_ENABLE } gpio_pulldown_t;
typedef enum { GPIO_INTR_DISABLE, GPIO_INTR_LOW_LEVEL = 4, GPIO_INTR_HIGH_LEVEL = 5 } gpio_int_type_t;
typedef enum { GPIO_PULLUP_ONLY, GPIO_PULLDOWN_ONLY, GPIO_PULLUP_PULLDOWN, GPIO_FLOATING } gpio_pull_mode_t;
typedef struct { uint64_t pin_bit_mask; gpio_mode_t mode; gpio_pullup_t pull_up_en; gpio_pulldown_t pull_down_en; gpio_int_type_t intr_type; } gpio_config_t;
esp_err_t gpio_config(const gpio_config_t *c);
esp_err_t gpio_reset_pin(int pin);
esp_err_t gpio_set_direction(int pin, gpio_mode_t m);
esp_err_t gpio_set_level(int pin, uint32_t level);
int gpio_get_level(int pin);
esp_err_t gpio_set_pull_mode(int pin, gpio_pull_mode_t m);
esp_err_t gpio_sleep_sel_dis(int pin);
esp_err_t gpio_sleep_sel_en(int pin);
esp_err_t gpio_wakeup_enable(int pin, gpio_int_type_t t);
esp_err_t gpio_wakeup_disable(int pin);
esp_err_t gpio_hold_en(int pin);
esp_err_t gpio_hold_dis(int pin);
void gpio_deep_sleep_hold_en(void);
void gpio_deep_sleep_hold_dis(void);
// ---- SPI ----
typedef enum { SPI1_HOST, SPI2_HOST } spi_host_device_t;
typedef struct sim_spi *spi_device_handle_t;
#define SPI_DMA_CH_AUTO 3
#define SPI_DEVICE_HALFDUPLEX 16
#define SPI_TRANS_USE_RXDATA 4
#define SPI_TRANS_USE_TXDATA 8
#define SPI_TRANS_CS_KEEP_ACTIVE 256
typedef struct { int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num, quadhd_io_num, max_transfer_sz; } spi_bus_config_t;
typedef struct { int clock_speed_hz, mode, spics_io_num, queue_size, command_bits, flags; } spi_device_interface_config_t;
typedef struct { uint32_t flags; uint16_t cmd; uint64_t addr; size_t length, rxlength; void *user; union { const void *tx_buffer; uint8_t tx_data[4]; }; union { void *rx_buffer; uint8_t rx_data[4]; }; } spi_transaction_t;
typedef struct { spi_transaction_t base; uint8_t command_bits, address_bits, dummy_bits; } spi_transaction_ext_t;
esp_err_t spi_bus_initialize(spi_host_device_t h, const spi_bus_config_t *c, int dma);
esp_err_t spi_bus_add_device(spi_host_device_t h, const spi_device_interface_config_t *c, spi_device_handle_t *out);
esp_err_t spi_bus_remove_device(spi_device_handle_t d);
esp_err_t spi_device_polling_transmit(spi_device_handle_t d, spi_transaction_t *t);
esp_err_t spi_device_polling_start(spi_device_handle_t d, spi_transaction_t *t, TickType_t wait);
esp_err_t spi_device_polling_end(spi_device_handle_t d, TickType_t wait);
esp_err_t spi_device_queue_trans(spi_device_handle_t d, spi_transaction_t *t, TickType_t wait);
esp_err_t spi_device_get_trans_result(spi_device_handle_t d, spi_transaction_t **t, TickType_t wait);
esp_err_t spi_device_acquire_bus(spi_device_handle_t d, TickType_t wait);
void spi_device_release_bus(spi_device_handle_t d);
// ---- battery voltage ----
typedef struct sim_adc *adc_oneshot_unit_handle_t, *adc_cali_handle_t;
enum { ADC_UNIT_1, ADC_CHANNEL_2 = 2, ADC_ATTEN_DB_12 = 3, ADC_BITWIDTH_DEFAULT = 0 };
typedef struct { int unit_id; } adc_oneshot_unit_init_cfg_t;
typedef struct { int atten, bitwidth; } adc_oneshot_chan_cfg_t;
typedef struct { int unit_id, chan, atten, bitwidth; } adc_cali_curve_fitting_config_t;
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *c, adc_oneshot_unit_handle_t *out);
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t u);
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t u, int ch, const adc_oneshot_chan_cfg_t *c);
esp_err_t adc_oneshot_read(adc_oneshot_unit_handle_t u, int ch, int *raw);
esp_err_t adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t *c, adc_cali_handle_t *out);
esp_err_t adc_cali_delete_scheme_curve_fitting(adc_cali_handle_t h);
esp_err_t adc_cali_raw_to_voltage(adc_cali_handle_t h, int raw, int *mv);
// ---- USB ----
typedef struct { uint32_t tx_buffer_size, rx_buffer_size; } usb_serial_jtag_driver_config_t;
esp_err_t usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t *c);
int usb_serial_jtag_read_bytes(void *buf, uint32_t n, TickType_t wait);
int usb_serial_jtag_write_bytes(const void *buf, size_t n, TickType_t wait);
esp_err_t usb_serial_jtag_wait_tx_done(TickType_t wait);
bool usb_serial_jtag_is_connected(void);
// ---- registers: only the ones in use ----
uint32_t sim_reg_read(uint32_t reg);
void sim_reg_write(uint32_t reg, uint32_t v);
#define REG_READ(r) sim_reg_read(r)
#define REG_WRITE(r, v) sim_reg_write(r, v)
#define USB_SERIAL_JTAG_CONF0_REG 0x60043018u
#define USB_SERIAL_JTAG_USB_PAD_ENABLE BIT(14)
#define USB_SERIAL_JTAG_DP_PULLUP BIT(9)
#define USB_SERIAL_JTAG_DP_PULLDOWN BIT(10)
#define USB_SERIAL_JTAG_DM_PULLUP BIT(11)
#define USB_SERIAL_JTAG_DM_PULLDOWN BIT(12)
#define USB_SERIAL_JTAG_PAD_PULL_OVERRIDE BIT(8)
#define IO_MUX_GPIO18_REG 0x6000904Cu
#define IO_MUX_GPIO19_REG 0x60009050u
#define GPIO_ENABLE_W1TC_REG 0x60004028u
#define GPIO_IN_REG 0x6000403Cu
#define RTC_SLOW_CLK_CAL_REG 0x60008054u
#define MCU_SEL_S 12
#define FUN_IE BIT(9)
#define FUN_PU BIT(8)
#define FUN_PD BIT(7)
// ---- clocks and sleep ----
#define ESP_ROM_TICKS 160
static inline uint32_t esp_rom_get_cpu_ticks_per_us(void) { return ESP_ROM_TICKS; }
uint32_t esp_cpu_get_cycle_count(void);
void esp_rom_delay_us(uint32_t us);
uint64_t rtc_time_get(void);
uint64_t rtc_cntl_ll_get_rtc_time(void);
uint64_t rtc_time_slowclk_to_us(uint64_t ticks, uint32_t cal);
uint64_t rtc_time_us_to_slowclk(uint64_t us, uint32_t cal);
#define RTC_CAL_RTC_MUX 0
uint32_t rtc_clk_cal(int src, uint32_t cycles);
uint32_t esp_clk_slowclk_cal_get(void);
uint64_t esp_rtc_get_time_us(void);
typedef enum { ESP_SLEEP_WAKEUP_UNDEFINED, ESP_SLEEP_WAKEUP_ALL, ESP_SLEEP_WAKEUP_EXT0, ESP_SLEEP_WAKEUP_EXT1, ESP_SLEEP_WAKEUP_TIMER, ESP_SLEEP_WAKEUP_TOUCHPAD, ESP_SLEEP_WAKEUP_ULP, ESP_SLEEP_WAKEUP_GPIO } esp_sleep_source_t;
typedef enum { ESP_GPIO_WAKEUP_GPIO_LOW, ESP_GPIO_WAKEUP_GPIO_HIGH } esp_deepsleep_gpio_wake_up_mode_t;
uint32_t esp_sleep_get_wakeup_causes(void);
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us);
esp_err_t esp_sleep_enable_gpio_wakeup(void);
esp_err_t esp_deep_sleep_enable_gpio_wakeup(uint64_t mask, esp_deepsleep_gpio_wake_up_mode_t mode);
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t s);
esp_err_t esp_light_sleep_start(void);
void esp_deep_sleep_start(void) __attribute__((noreturn));
void esp_default_wake_deep_sleep(void);
void esp_set_deep_sleep_wake_stub(void (*f)(void));
// ---- the watchdog that runs on the slow clock ----
typedef enum { WDT_MWDT0, WDT_MWDT1, WDT_RWDT } wdt_inst_t;
typedef enum { WDT_STAGE0, WDT_STAGE1, WDT_STAGE2, WDT_STAGE3 } wdt_stage_t;
typedef enum { WDT_STAGE_ACTION_OFF, WDT_STAGE_ACTION_INT, WDT_STAGE_ACTION_RESET_CPU, WDT_STAGE_ACTION_RESET_SYSTEM, WDT_STAGE_ACTION_RESET_RTC } wdt_stage_action_t;
typedef struct { int on_chip; } rwdt_dev_t;
extern rwdt_dev_t RWDT_ON_CHIP;
typedef struct { wdt_inst_t inst; rwdt_dev_t *rwdt_dev; } wdt_hal_context_t;
#define RWDT_HAL_CONTEXT_DEFAULT() { .inst = WDT_RWDT, .rwdt_dev = &RWDT_ON_CHIP }
void wdt_hal_init(wdt_hal_context_t *w, wdt_inst_t inst, uint32_t prescaler, bool interrupt);
void wdt_hal_config_stage(wdt_hal_context_t *w, wdt_stage_t stage, uint32_t ticks, wdt_stage_action_t what);
void wdt_hal_write_protect_disable(wdt_hal_context_t *w);
void wdt_hal_write_protect_enable(wdt_hal_context_t *w);
void wdt_hal_enable(wdt_hal_context_t *w);
void wdt_hal_disable(wdt_hal_context_t *w);
void wdt_hal_feed(wdt_hal_context_t *w);
void rwdt_ll_set_pause_in_sleep_en(rwdt_dev_t *hw, bool on);
