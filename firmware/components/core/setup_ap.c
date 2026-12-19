#include "core/setup_ap.h"

#include <stdio.h>
#include <string.h>

#include "core/sha256.h"

static const char ALPHABET[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

void setup_ap_ssid(const uint8_t mac[6], char out[SETUP_AP_SSID_SIZE])
{
    snprintf(out, SETUP_AP_SSID_SIZE, "PedAlert-%02X%02X", mac[4], mac[5]);
}

void setup_ap_password(const uint8_t mac[6], const char *salt, char out[SETUP_AP_PASSWORD_SIZE])
{
    /* A salt that would not leave room for the MAC is replaced by its own SHA-256 in hex. */
    char hashed[SHA256_DIGEST_SIZE * 2 + 1];
    if (strlen(salt) > 64) {
        uint8_t sd[SHA256_DIGEST_SIZE];
        sha256((const uint8_t *)salt, strlen(salt), sd);
        for (int i = 0; i < SHA256_DIGEST_SIZE; i++) {
            snprintf(hashed + 2 * i, 3, "%02x", sd[i]);
        }
        salt = hashed;
    }
    char msg[128];
    int n = snprintf(msg, sizeof msg, "%s:%02x%02x%02x%02x%02x%02x", salt, mac[0], mac[1], mac[2], mac[3],
                     mac[4], mac[5]);
    uint8_t d[SHA256_DIGEST_SIZE];
    sha256((const uint8_t *)msg, (size_t)n, d);
    for (int i = 0; i < 10; i++) {
        out[i] = ALPHABET[d[i] & 31];
    }
    out[10] = '\0';
}
