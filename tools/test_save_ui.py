#!/usr/bin/env python3
"""Exercise save/load menus, including cancelled confirmations."""
from host_build import run

CODE = r'''
#include "save_ui.c"
#include "fake_menu.h"
#include <assert.h>
#include <string.h>

static unsigned step, saves, loads;
static bool occupied[3] = {true, false, false};
const char *game_session_name(void) { return "test.gb"; }
esp_err_t game_session_slot_exists(unsigned slot, bool *exists)
{
    assert(slot >= 1 && slot <= 3);
    *exists = occupied[slot - 1]; return ESP_OK;
}
bool game_session_save_slot(unsigned slot) { assert(slot == 2); ++saves; return true; }
bool game_session_load_slot(unsigned slot) { assert(slot == 1); ++loads; return true; }
bool game_session_ensure_saved(void) { return true; }
void video_ui_open_game(void) {}

static int choose(const char *title, const char *subtitle, const char *const *items,
                  unsigned count, unsigned *selected, int *direction)
{
    (void)subtitle; (void)selected; (void)direction;
    switch (step++) {
    case 0:
        assert(!strcmp(title, "SAVE STATE") && count == 4);
        assert(!strcmp(items[0], "SAVE SLOT 1 - OCCUPIED"));
        return 0;
    case 1: assert(!strcmp(title, "OVERWRITE SLOT")); return 0;
    case 2: assert(!strcmp(title, "SAVE STATE")); return 1;
    case 3: assert(!strcmp(title, "LOAD STATE") && count == 4); return 1;
    case 4: assert(!strcmp(title, "LOAD STATE") && count == 4); return 0;
    case 5: assert(!strcmp(title, "LOAD STATE") && count == 2); return 0;
    case 6: assert(!strcmp(title, "LOAD STATE") && count == 4); return 0;
    case 7: assert(!strcmp(title, "LOAD STATE") && count == 2); return 1;
    default: assert(false); return -1;
    }
}
int main(void)
{
    fake_menu_hook = choose;
    assert(choose_slot(false) && saves == 1 && loads == 0 && step == 3);
    assert(save_ui_open_load() && loads == 1 && step == 8);
    assert(fake_menu_notices == 2); /* Saved and empty slot. */
    return 0;
}
'''
run(CODE, fakes=['fake_menu.c'])
print('PASS: save/load slot menus, empty slot and cancelled confirmations')
