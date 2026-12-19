#include <string.h>

#include "core/setup_ap.h"
#include "core/sha256.h"
#include "minitest.h"

void test_setup_ap(void)
{
    /* SHA-256 against the FIPS 180 "abc" vector. */
    uint8_t d[SHA256_DIGEST_SIZE];
    sha256((const uint8_t *)"abc", 3, d);
    const uint8_t abc[SHA256_DIGEST_SIZE] = {0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                                             0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                                             0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
    CHECK(memcmp(d, abc, sizeof d) == 0);
    /* A message longer than one block. */
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256((const uint8_t *)two, strlen(two), d);
    CHECK_INT(d[0], 0x24);
    CHECK_INT(d[31], 0xc1);

    /* Setup Network name: last 4 hex digits of the MAC, upper case. */
    const uint8_t mac[6] = {0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    char ssid[SETUP_AP_SSID_SIZE];
    setup_ap_ssid(mac, ssid);
    CHECK_STR(ssid, "PedAlert-EEFF");

    /* Password values were computed independently with Python hashlib. */
    char pw[SETUP_AP_PASSWORD_SIZE];
    setup_ap_password(mac, "pedalert-dev-salt", pw);
    CHECK_STR(pw, "QAR3HRVYN3");
    const uint8_t mac2[6] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xab};
    setup_ap_password(mac2, "pedalert-dev-salt", pw);
    CHECK_STR(pw, "4WD5QJH8CK");
    setup_ap_password(mac, "other", pw);
    CHECK_STR(pw, "J2Q27DD5EW");
    CHECK_INT(strlen(pw), 10);

    /* An over-long salt must not push the MAC out of the hashed message. */
    char long_salt[300];
    memset(long_salt, 's', sizeof long_salt - 1);
    long_salt[sizeof long_salt - 1] = '\0';
    char pw2[SETUP_AP_PASSWORD_SIZE];
    setup_ap_password(mac, long_salt, pw);
    setup_ap_password(mac2, long_salt, pw2);
    CHECK(strcmp(pw, pw2) != 0);
}
