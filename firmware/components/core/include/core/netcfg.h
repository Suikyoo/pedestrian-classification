#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Network Credentials: what the Wi-Fi uplink needs to connect, plus the broker address.
 * Pure data and rules; storage and the radio live in main/. */
#define NETCFG_SSID_MAX 32
#define NETCFG_PASS_MAX 64
#define NETCFG_URI_MAX 128

typedef struct {
    char wifi_ssid[NETCFG_SSID_MAX + 1];
    char wifi_pass[NETCFG_PASS_MAX + 1]; /* empty = open network */
    char mqtt_uri[NETCFG_URI_MAX + 1];
} netcfg_t;

typedef enum {
    NETCFG_OK,
    NETCFG_ERR_SSID,
    NETCFG_ERR_PASS,
    NETCFG_ERR_MQTT_URI,
} netcfg_status_t;

/* First rule the credentials break, or NETCFG_OK. */
netcfg_status_t netcfg_check(const netcfg_t *c);

/* Message for the portal; never contains the offending value. */
const char *netcfg_err_str(netcfg_status_t s);

/* Which credentials to use. `stored` is what NVS held (NULL if nothing); `seed` is the build-time
 * development seed. Stored credentials win if valid; otherwise the seed is used if it names a network.
 * Returns false when there are no credentials, which means Provisioning Mode. */
bool netcfg_resolve(const netcfg_t *stored, const netcfg_t *seed, netcfg_t *out);
