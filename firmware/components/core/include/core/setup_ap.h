#pragma once
#include <stdint.h>

#define SETUP_AP_SSID_SIZE 16     /* "PedAlert-" + 4 hex + NUL = 14 */
#define SETUP_AP_PASSWORD_SIZE 11 /* 10 characters + NUL */

/* The Setup Network's name: "PedAlert-" and the last 4 hex digits of the MAC, upper case. */
void setup_ap_ssid(const uint8_t mac[6], char out[SETUP_AP_SSID_SIZE]);

/* The Setup Network's WPA2 password, derived from the MAC and a build-time secret salt so the same
 * label can be printed at flash time. 10 characters from an alphabet without 0/O/1/I:
 * SHA-256(salt ":" 12 lowercase hex MAC digits), each of the first 10 bytes mapped by its low 5 bits. */
void setup_ap_password(const uint8_t mac[6], const char *salt, char out[SETUP_AP_PASSWORD_SIZE]);
