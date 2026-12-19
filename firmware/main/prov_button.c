#include "prov_button.h"

#include "board.h"
#include "core/prov.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "netcfg_store.h"

static const char *TAG = "prov_button";

static void button_task(void *arg)
{
    prov_hold_t hold;
    prov_hold_init(&hold);
    bool blinking = false;
    for (;;) {
        bool pressed = gpio_get_level(BOARD_PROV_BUTTON_GPIO) == 0;
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        bool fired = prov_hold_step(&hold, pressed, now);
        bool holding = prov_hold_holding(&hold);
        if (holding && !blinking) {
            led_setup_on(LED_SETUP_HOLD);
            blinking = true;
        } else if (!holding && blinking && !fired) {
            led_setup_off();
            blinking = false;
        }
        if (fired) {
            ESP_LOGI(TAG, "held %d ms: restarting into Provisioning Mode", PROV_HOLD_MS);
            if (netcfg_store_request_provisioning() == ESP_OK) {
                /* Restart only once the button is released: resetting with GPIO0 held low would
                 * put the chip into USB download mode instead of running the firmware. */
                led_setup_on(LED_SETUP_PROVISIONING); /* "release now" */
                while (gpio_get_level(BOARD_PROV_BUTTON_GPIO) == 0) {
                    vTaskDelay(pdMS_TO_TICKS(50));
                }
                vTaskDelay(pdMS_TO_TICKS(300)); /* contact bounce */
                esp_restart();
            }
            ESP_LOGE(TAG, "could not store the request");
            led_setup_off();
            blinking = false;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

esp_err_t prov_button_start(void)
{
    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << BOARD_PROV_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        return err;
    }
    return xTaskCreate(button_task, "prov_button", 3072, NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
