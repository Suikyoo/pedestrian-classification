#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Whether to boot into Provisioning Mode: the device has no usable Network Credentials, or the
 * Provisioning Button asked for it on the previous run. */
bool prov_should_enter(bool has_credentials, bool button_requested);

/* Provisioning Button hold detector. Poll it with the pin state and a millisecond clock. */
#define PROV_HOLD_MS 5000

typedef struct {
    bool pressed;
    bool fired;
    uint32_t since_ms;
} prov_hold_t;

void prov_hold_init(prov_hold_t *h);
/* True exactly once per press, when it has been held for PROV_HOLD_MS. */
bool prov_hold_step(prov_hold_t *h, bool pressed, uint32_t now_ms);
/* True while a press is being counted (for LED feedback); false once it has fired or been released. */
bool prov_hold_holding(const prov_hold_t *h);
