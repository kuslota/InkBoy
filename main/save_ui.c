#include "save_ui.h"
#include "game_session.h"
#include "menu.h"
#include "video_ui.h"
#include <stdio.h>

static bool choose_slot(bool loading)
{
    char labels[GAME_SESSION_SLOT_COUNT][32];
    const char *items[GAME_SESSION_SLOT_COUNT + 1];
    bool occupied[GAME_SESSION_SLOT_COUNT];
    esp_err_t errors[GAME_SESSION_SLOT_COUNT];
    for (unsigned i = 0; i < GAME_SESSION_SLOT_COUNT; ++i) {
        occupied[i] = false;
        errors[i] = game_session_slot_exists(i + 1, &occupied[i]);
        snprintf(labels[i], sizeof(labels[i]), "%s %u - %s", loading ? "LOAD SLOT" : "SAVE SLOT", i + 1,
                 errors[i] != ESP_OK ? "UNAVAILABLE" : occupied[i] ? "OCCUPIED" : "EMPTY");
        items[i] = labels[i];
    }
    items[GAME_SESSION_SLOT_COUNT] = MENU_BACK;
    unsigned selected = 0;
    for (;;) {
        int choice = menu_choose(loading ? "LOAD STATE" : "SAVE STATE", game_session_name(),
                                 items, GAME_SESSION_SLOT_COUNT + 1, &selected, NULL);
        if (choice < 0 || (unsigned)choice >= GAME_SESSION_SLOT_COUNT) return false;
        if (errors[choice] != ESP_OK) {
            menu_notice("SLOT ERROR", "COULD NOT READ SAVE SLOT", "CHECK CARD / RETRY");
            return false;
        }
        if (loading && !occupied[choice]) {
            menu_notice("EMPTY SLOT", "THERE IS NO STATE HERE", "CHOOSE AN OCCUPIED SLOT");
            continue;
        }
        if (loading) {
            if (!menu_confirm("LOAD STATE", "REPLACE CURRENT PROGRESS?", "LOAD STATE")) continue;
            return game_session_load_slot((unsigned)choice + 1);
        }
        if (occupied[choice] &&
            !menu_confirm("OVERWRITE SLOT", "REPLACE THIS SAVED STATE?", "OVERWRITE")) continue;
        if (game_session_save_slot((unsigned)choice + 1)) {
            char slot_name[16];
            snprintf(slot_name, sizeof(slot_name), "SLOT %u", (unsigned)choice + 1);
            menu_notice("GAME SAVED", slot_name, "STATE SAVED TO SD CARD");
            return true;
        }
        return false;
    }
}

bool save_ui_open_load(void)
{
    return choose_slot(true);
}

bool save_ui_open_game(void)
{
    const char *items[] = {"RESUME GAME", "SAVE STATE", "LOAD STATE", "VIDEO SETTINGS", MENU_BACK};
    unsigned selected = 0;
    for (;;) {
        int choice = menu_choose("GAME", game_session_name(), items, 5, &selected, NULL);
        if (choice < 0 || choice == 4) return false;
        if (choice == 0) return game_session_ensure_saved();
        if (choice == 1) (void)choose_slot(false);
        else if (choice == 2 && save_ui_open_load()) return true;
        else if (choice == 3) video_ui_open_game();
    }
}
