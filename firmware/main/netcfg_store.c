#include "netcfg_store.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "netcfg_store";
static const char *NS = "net";
static const char *KEY = "netcfg1";
static const char *KEY_PROV = "prov";

static netcfg_t s_cfg; /* resolved credentials, guarded by s_lock */
static bool s_has;
static SemaphoreHandle_t s_lock;

static void seed_from_kconfig(netcfg_t *c)
{
    memset(c, 0, sizeof *c);
    strlcpy(c->wifi_ssid, CONFIG_WIFI_SSID, sizeof c->wifi_ssid);
    strlcpy(c->wifi_pass, CONFIG_WIFI_PASSWORD, sizeof c->wifi_pass);
    strlcpy(c->mqtt_uri, CONFIG_MQTT_URI, sizeof c->mqtt_uri);
}

static bool load_stored(netcfg_t *out)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    size_t size = sizeof *out;
    bool ok = nvs_get_blob(h, KEY, out, &size) == ESP_OK && size == sizeof *out;
    nvs_close(h);
    if (ok) {
        /* A blob without a terminator would run past its field. */
        out->wifi_ssid[NETCFG_SSID_MAX] = '\0';
        out->wifi_pass[NETCFG_PASS_MAX] = '\0';
        out->mqtt_uri[NETCFG_URI_MAX] = '\0';
    }
    return ok;
}

static void resolve(void)
{
    netcfg_t stored, seed, now;
    seed_from_kconfig(&seed);
    bool has = netcfg_resolve(load_stored(&stored) ? &stored : NULL, &seed, &now);
    if (!has) {
        memset(&now, 0, sizeof now);
        strlcpy(now.mqtt_uri, CONFIG_MQTT_URI, sizeof now.mqtt_uri);
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg = now;
    s_has = has;
    xSemaphoreGive(s_lock);
}

esp_err_t netcfg_store_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    resolve();
    if (s_has) {
        ESP_LOGI(TAG, "credentials found for \"%s\"", s_cfg.wifi_ssid);
    } else {
        ESP_LOGI(TAG, "no network credentials");
    }
    return ESP_OK;
}

bool netcfg_store_has_credentials(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool has = s_has;
    xSemaphoreGive(s_lock);
    return has;
}

void netcfg_store_get(netcfg_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_cfg;
    xSemaphoreGive(s_lock);
}

esp_err_t netcfg_store_save(const netcfg_t *c)
{
    if (netcfg_check(c) != NETCFG_OK) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, KEY, c, sizeof *c);
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "saving credentials failed: %s", esp_err_to_name(err));
        return err;
    }
    resolve();
    return ESP_OK;
}

esp_err_t netcfg_store_clear(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_erase_key(h, KEY);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            err = ESP_OK;
        }
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err == ESP_OK) {
        resolve();
    }
    return err;
}

esp_err_t netcfg_store_request_provisioning(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_u8(h, KEY_PROV, 1);
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    return err;
}

bool netcfg_store_take_provisioning_request(void)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    uint8_t v = 0;
    bool requested = nvs_get_u8(h, KEY_PROV, &v) == ESP_OK && v != 0;
    if (requested) {
        nvs_erase_key(h, KEY_PROV);
        nvs_commit(h);
    }
    nvs_close(h);
    return requested;
}
