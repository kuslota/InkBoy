#pragma once
#include_next <esp_system.h>
extern unsigned fake_restarts;
void esp_restart(void);
