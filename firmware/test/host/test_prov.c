#include "core/prov.h"
#include "minitest.h"

void test_prov(void)
{
    /* Enter Provisioning Mode when there are no credentials, or when the button asked for it. */
    CHECK(prov_should_enter(false, false));
    CHECK(prov_should_enter(false, true));
    CHECK(prov_should_enter(true, true));
    CHECK(!prov_should_enter(true, false));

    /* Hold detector: fires once after PROV_HOLD_MS of continuous press. */
    prov_hold_t h;
    prov_hold_init(&h);
    CHECK(!prov_hold_step(&h, false, 0));
    CHECK(!prov_hold_step(&h, true, 1000));
    CHECK(prov_hold_holding(&h));
    CHECK(!prov_hold_step(&h, true, 1000 + PROV_HOLD_MS - 1));
    CHECK(prov_hold_step(&h, true, 1000 + PROV_HOLD_MS));
    CHECK(!prov_hold_step(&h, true, 1000 + PROV_HOLD_MS + 50)); /* only once per press */
    CHECK(!prov_hold_holding(&h));
    CHECK(!prov_hold_step(&h, false, 9000));

    /* A shorter press does nothing, and the next press starts counting again. */
    prov_hold_init(&h);
    CHECK(!prov_hold_step(&h, true, 100));
    CHECK(!prov_hold_step(&h, true, 3000));
    CHECK(!prov_hold_step(&h, false, 3050));
    CHECK(!prov_hold_holding(&h));
    CHECK(!prov_hold_step(&h, true, 3100));
    CHECK(!prov_hold_step(&h, true, 3100 + PROV_HOLD_MS - 1));
    CHECK(prov_hold_step(&h, true, 3100 + PROV_HOLD_MS));

    /* The millisecond clock may wrap. */
    prov_hold_init(&h);
    CHECK(!prov_hold_step(&h, true, 0xFFFFFFFFu - 1000));
    CHECK(prov_hold_step(&h, true, 0xFFFFFFFFu - 1000 + PROV_HOLD_MS));
}
