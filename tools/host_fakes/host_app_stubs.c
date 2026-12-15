#include "game_video.h"
#include "gray_doses.h"
#include "gray_settings_ui.h"
#include "power.h"
#include "video_ui.h"
/* Stand-ins for InkBoy functions that fakes and library modules never define; a test that links the
 * real definition wins over these weak ones. */
__attribute__((weak)) void game_session_wake(void) {}
__attribute__((weak)) void input_notify_from_isr(void) {}
__attribute__((weak)) void input_watch_wake(void) {}
__attribute__((weak)) bool power_restart(controller_transport_t transport) { (void)transport; return false; }
__attribute__((weak)) void gray_settings_ui_load(void) {}
__attribute__((weak)) void gray_doses_use_once(gray_doses_t doses) { (void)doses; }
__attribute__((weak)) void video_ui_open_game(void) {}
__attribute__((weak)) esp_err_t game_video_load(const game_entry_t *game, game_video_t *video) { (void)game; *video = (game_video_t){0}; return ESP_OK; }
__attribute__((weak)) esp_err_t game_video_save(const game_entry_t *game, const game_video_t *video) { (void)game; (void)video; return ESP_OK; }
