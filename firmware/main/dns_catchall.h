#pragma once
#include "esp_err.h"

/* DNS server for the Setup Network: answers every A query with 192.168.4.1 so phones open the
 * portal page automatically (captive portal). */
esp_err_t dns_catchall_start(void);
