#pragma once
#include "controller.h"
#include "esp_err.h"

esp_err_t power_enable_battery(void);
void power_off(void);
/* Saves the transport and restarts like a clean shutdown; returns only when it did not restart. */
bool power_restart(controller_transport_t transport);
