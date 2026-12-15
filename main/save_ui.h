#pragma once
#include <stdbool.h>

/* Returns true after a slot was successfully loaded. */
bool save_ui_open_load(void);
/* Returns true when play should resume, false to return Home. */
bool save_ui_open_game(void);
