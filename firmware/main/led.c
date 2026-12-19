#include "led.h"

#include <stdint.h>

#include "board.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "led_strip.h"

static const char *TAG = "led";
#define LEVEL 24            /* dim: the WS2812 is bright at full scale */
#define ALERT_HOLD_US 2000000

static led_strip_handle_t s_strip;
static int64_t s_alert_until_us;
static esp_timer_handle_t s_setup_timer;
static led_setup_t s_setup_pattern;
static volatile bool s_setup_active; /* inference indications are suppressed while true */
static bool s_setup_phase;

static void show(uint8_t r, uint8_t g, uint8_t b)
{
    if (s_strip == NULL) {
        return;
    }
    led_strip_set_pixel(s_strip, 0, r, g, b);
    led_strip_refresh(s_strip);
}

esp_err_t led_init(void)
{
    led_strip_config_t strip_cfg = {
        .strip_gpio_num = BOARD_LED_GPIO,
        .max_leds = 1,
    };
    led_strip_rmt_config_t rmt_cfg = {
        .resolution_hz = 10 * 1000 * 1000,
    };
    esp_err_t err = led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "init failed: %s", esp_err_to_name(err));
        s_strip = NULL;
        return err;
    }
    led_strip_clear(s_strip);
    ESP_LOGI(TAG, "ready on GPIO %d", BOARD_LED_GPIO);
    return ESP_OK;
}

static void setup_tick(void *arg)
{
    s_setup_phase = !s_setup_phase;
    if (s_setup_pattern == LED_SETUP_HOLD) {
        show(s_setup_phase ? LEVEL : 0, s_setup_phase ? LEVEL : 0, 0);
    } else {
        show(0, 0, s_setup_phase ? LEVEL : 2);
    }
}

void led_setup_on(led_setup_t pattern)
{
    if (s_strip == NULL) {
        return;
    }
    if (s_setup_timer == NULL) {
        const esp_timer_create_args_t args = {.callback = setup_tick, .name = "led_setup"};
        if (esp_timer_create(&args, &s_setup_timer) != ESP_OK) {
            return;
        }
    }
    esp_timer_stop(s_setup_timer);
    s_setup_pattern = pattern;
    s_setup_active = true;
    esp_timer_start_periodic(s_setup_timer, pattern == LED_SETUP_HOLD ? 120 * 1000 : 800 * 1000);
}

void led_setup_off(void)
{
    if (s_setup_timer != NULL) {
        esp_timer_stop(s_setup_timer);
    }
    s_setup_active = false;
    show(0, 0, 0);
}

void led_person(bool seen)
{
    if (s_setup_active) {
        return;
    }
    if (esp_timer_get_time() < s_alert_until_us) {
        return; /* keep the alert colour visible */
    }
    show(0, seen ? LEVEL : 0, 0);
}

void led_alert(void)
{
    if (s_setup_active) {
        return;
    }
    s_alert_until_us = esp_timer_get_time() + ALERT_HOLD_US;
    show(LEVEL, 0, 0);
}
