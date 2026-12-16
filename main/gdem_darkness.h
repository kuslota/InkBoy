#pragma once
#include <stdbool.h>
#include "nvs.h"

enum { GDEM_DARKNESS_LEVELS = 5 };

/* How dark the fast modes draw on the GDEM0189T61: 0 lightest, 3 factory. */
void gdem_darkness_load(nvs_handle_t settings);
unsigned gdem_darkness(void);
const char *gdem_darkness_name(unsigned level);
bool gdem_darkness_save(unsigned level);
