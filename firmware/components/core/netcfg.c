#include "core/netcfg.h"

#include <ctype.h>
#include <string.h>

static bool ssid_ok(const char *s)
{
    size_t n = strlen(s);
    return n >= 1 && n <= NETCFG_SSID_MAX;
}

static bool pass_ok(const char *p)
{
    size_t n = strlen(p);
    if (n == 0 || (n >= 8 && n <= 63)) {
        return true;
    }
    if (n != 64) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (!isxdigit((unsigned char)p[i])) {
            return false;
        }
    }
    return true;
}

static bool uri_ok(const char *u)
{
    static const char *const SCHEMES[] = {"mqtt://", "mqtts://", "ws://", "wss://"};
    for (size_t i = 0; i < sizeof SCHEMES / sizeof SCHEMES[0]; i++) {
        size_t sl = strlen(SCHEMES[i]);
        if (strncmp(u, SCHEMES[i], sl) != 0) {
            continue;
        }
        const char *host = u + sl;
        if (*host == '\0' || *host == '/' || *host == ':') {
            return false;
        }
        for (const char *p = u; *p; p++) {
            if (isspace((unsigned char)*p) || iscntrl((unsigned char)*p)) {
                return false;
            }
        }
        return true;
    }
    return false;
}

netcfg_status_t netcfg_check(const netcfg_t *c)
{
    if (!ssid_ok(c->wifi_ssid)) {
        return NETCFG_ERR_SSID;
    }
    if (!pass_ok(c->wifi_pass)) {
        return NETCFG_ERR_PASS;
    }
    if (!uri_ok(c->mqtt_uri)) {
        return NETCFG_ERR_MQTT_URI;
    }
    return NETCFG_OK;
}

const char *netcfg_err_str(netcfg_status_t s)
{
    switch (s) {
    case NETCFG_OK:
        return "ok";
    case NETCFG_ERR_SSID:
        return "Wi-Fi network name must be 1-32 characters";
    case NETCFG_ERR_PASS:
        return "Wi-Fi password must be empty, 8-63 characters, or 64 hex digits";
    case NETCFG_ERR_MQTT_URI:
        return "Broker address must start with mqtt://, mqtts://, ws:// or wss:// and name a host";
    }
    return "invalid";
}

bool netcfg_resolve(const netcfg_t *stored, const netcfg_t *seed, netcfg_t *out)
{
    if (stored != NULL && netcfg_check(stored) == NETCFG_OK) {
        *out = *stored;
        return true;
    }
    if (seed != NULL && seed->wifi_ssid[0] != '\0') {
        *out = *seed;
        return true;
    }
    return false;
}
