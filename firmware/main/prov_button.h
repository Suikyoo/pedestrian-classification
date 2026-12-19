#pragma once
#include "esp_err.h"

/* Watches the Provisioning Button while the firmware runs. A hold of PROV_HOLD_MS asks for
 * Provisioning Mode on the next boot and reboots. */
esp_err_t prov_button_start(void);
