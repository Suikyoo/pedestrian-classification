#pragma once
#include <stdbool.h>

#include "core/netcfg.h"
#include "esp_err.h"

/* Network Credentials in their own NVS namespace, apart from the server-pushed device config.
 * Call after config_store_init() (it initialises NVS). */
esp_err_t netcfg_store_init(void);

/* True if there are credentials to connect with: stored ones, or the development seed
 * (CONFIG_WIFI_SSID) when nothing valid is stored. */
bool netcfg_store_has_credentials(void);

/* The credentials in use. Without any, the SSID is empty and mqtt_uri holds the build default so the
 * portal can prefill it. */
void netcfg_store_get(netcfg_t *out);

esp_err_t netcfg_store_save(const netcfg_t *c); /* validates first */
esp_err_t netcfg_store_clear(void);             /* forget the stored credentials */

/* Provisioning Button: remember across one reboot that Provisioning Mode was requested. */
esp_err_t netcfg_store_request_provisioning(void);
bool netcfg_store_take_provisioning_request(void); /* reads and clears the request */
