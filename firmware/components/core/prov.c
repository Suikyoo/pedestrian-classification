#include "core/prov.h"

bool prov_should_enter(bool has_credentials, bool button_requested)
{
    return !has_credentials || button_requested;
}

void prov_hold_init(prov_hold_t *h)
{
    h->pressed = false;
    h->fired = false;
    h->since_ms = 0;
}

bool prov_hold_step(prov_hold_t *h, bool pressed, uint32_t now_ms)
{
    if (!pressed) {
        h->pressed = false;
        h->fired = false;
        return false;
    }
    if (!h->pressed) {
        h->pressed = true;
        h->fired = false;
        h->since_ms = now_ms;
        return false;
    }
    if (!h->fired && (uint32_t)(now_ms - h->since_ms) >= PROV_HOLD_MS) {
        h->fired = true;
        return true;
    }
    return false;
}

bool prov_hold_holding(const prov_hold_t *h)
{
    return h->pressed && !h->fired;
}
