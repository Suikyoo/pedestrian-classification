#include <string.h>

#include "core/netcfg.h"
#include "minitest.h"

static netcfg_t good(void)
{
    netcfg_t c;
    memset(&c, 0, sizeof c);
    strcpy(c.wifi_ssid, "site-wifi");
    strcpy(c.wifi_pass, "correct horse");
    strcpy(c.mqtt_uri, "wss://broker.example.org:443/mqtt");
    return c;
}

void test_netcfg(void)
{
    netcfg_t c = good();
    CHECK_INT(netcfg_check(&c), NETCFG_OK);

    /* SSID: 1..32 bytes. */
    c = good();
    c.wifi_ssid[0] = '\0';
    CHECK_INT(netcfg_check(&c), NETCFG_ERR_SSID);
    c = good();
    memset(c.wifi_ssid, 'a', 32);
    CHECK_INT(netcfg_check(&c), NETCFG_OK);
    memset(c.wifi_ssid, 'a', 33);
    CHECK_INT(netcfg_check(&c), NETCFG_ERR_SSID);

    /* Password: empty (open network), 8..63 characters, or 64 hex digits. */
    c = good();
    c.wifi_pass[0] = '\0';
    CHECK_INT(netcfg_check(&c), NETCFG_OK);
    strcpy(c.wifi_pass, "1234567");
    CHECK_INT(netcfg_check(&c), NETCFG_ERR_PASS);
    strcpy(c.wifi_pass, "12345678");
    CHECK_INT(netcfg_check(&c), NETCFG_OK);
    memset(c.wifi_pass, 'p', 63);
    c.wifi_pass[63] = '\0';
    CHECK_INT(netcfg_check(&c), NETCFG_OK);
    memset(c.wifi_pass, 'p', 64); /* 64 characters that are not all hex */
    CHECK_INT(netcfg_check(&c), NETCFG_ERR_PASS);
    memset(c.wifi_pass, 'a', 64); /* 64 hex digits is a raw PSK */
    CHECK_INT(netcfg_check(&c), NETCFG_OK);

    /* MQTT URI: a known scheme and a host. */
    const char *ok_uris[] = {"mqtt://10.0.0.5:1883", "mqtts://b.example.org", "ws://pc.local:9001/mqtt",
                             "wss://x.example.org/mqtt"};
    for (size_t i = 0; i < sizeof ok_uris / sizeof ok_uris[0]; i++) {
        c = good();
        strcpy(c.mqtt_uri, ok_uris[i]);
        CHECK_INT(netcfg_check(&c), NETCFG_OK);
    }
    const char *bad_uris[] = {"", "broker.example.org", "http://x.example.org", "ws://", "wss:// host/mqtt",
                              "ftp://host"};
    for (size_t i = 0; i < sizeof bad_uris / sizeof bad_uris[0]; i++) {
        c = good();
        strcpy(c.mqtt_uri, bad_uris[i]);
        CHECK_INT(netcfg_check(&c), NETCFG_ERR_MQTT_URI);
    }

    CHECK_STR(netcfg_err_str(NETCFG_ERR_PASS), "Wi-Fi password must be empty, 8-63 characters, or 64 hex digits");

    /* Seed rule: stored credentials win; the build-time seed applies only when nothing valid is stored and
     * the seed names a network. */
    netcfg_t stored = good(), seed = good(), out;
    strcpy(stored.wifi_ssid, "stored-net");
    strcpy(seed.wifi_ssid, "seed-net");
    CHECK(netcfg_resolve(&stored, &seed, &out));
    CHECK_STR(out.wifi_ssid, "stored-net");
    CHECK(netcfg_resolve(NULL, &seed, &out));
    CHECK_STR(out.wifi_ssid, "seed-net");
    seed.wifi_ssid[0] = '\0';
    CHECK(!netcfg_resolve(NULL, &seed, &out));
    stored.wifi_pass[0] = 'x'; /* stored but invalid (too short): treated as absent */
    stored.wifi_pass[1] = '\0';
    seed = good();
    CHECK(netcfg_resolve(&stored, &seed, &out));
    CHECK_STR(out.wifi_ssid, "site-wifi");
    seed.wifi_ssid[0] = '\0';
    CHECK(!netcfg_resolve(&stored, &seed, &out));
}
