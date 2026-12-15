#include "game_video.h"
#include "cJSON.h"
#include "game_storage.h"
#include "rom_file.h"
#include "save_file.h"
#include "esp_log.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#define FORMAT "inkboy-video-v1"
#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static const char *TAG = "video";
static const char *const MODES[DISPLAY_MODE_COUNT] = {"dithered", "grayscale", "standard"};
static const char *const BORDERS[BORDER_COUNT] = {"black-logo", "white", "white-logo", "fill"};
static const char *const GRAPHICS[GRAPHICS_COUNT] = {"quality", "balanced", "performance", "custom"};

bool game_video_encode(const game_video_t *video, char *json, size_t size, size_t *length)
{
    char mode[40] = "", border[40] = "", graphics[40] = "", refresh[40] = "";
    if (video->overrides & VIDEO_MODE) snprintf(mode, sizeof mode, ",\n  \"mode\": \"%s\"", MODES[video->mode]);
    if (video->overrides & VIDEO_BORDER) snprintf(border, sizeof border, ",\n  \"border\": \"%s\"", BORDERS[video->border]);
    if (video->overrides & VIDEO_GRAPHICS)
        snprintf(graphics, sizeof graphics, ",\n  \"graphics\": \"%s\"", GRAPHICS[video->graphics]);
    if (video->overrides & VIDEO_SCENE_REFRESH)
        snprintf(refresh, sizeof refresh, ",\n  \"scene_refresh\": %s", video->scene_refresh ? "true" : "false");
    int n = snprintf(json, size, "{\n  \"format\": \"" FORMAT "\"%s%s%s%s\n}\n", mode, border, graphics, refresh);
    if (n < 0 || (size_t)n >= size) return false;
    *length = (size_t)n;
    return true;
}

static bool read_choice(const cJSON *root, const char *key, const char *const *names, unsigned count,
                        unsigned flag, unsigned *overrides, unsigned *value)
{
    const cJSON *node = cJSON_GetObjectItemCaseSensitive(root, key);
    if (!node) return true;
    for (unsigned i = 0; i < count; ++i)
        if (cJSON_IsString(node) && !strcmp(node->valuestring, names[i])) {
            *value = i;
            *overrides |= flag;
            return true;
        }
    return false;
}

static bool decode_object(const cJSON *root, game_video_t *video)
{
    const cJSON *format = cJSON_GetObjectItemCaseSensitive(root, "format");
    if (!cJSON_IsString(format) || strcmp(format->valuestring, FORMAT)) return false;
    unsigned overrides = 0, mode = 0, border = 0, graphics = 0;
    if (!read_choice(root, "mode", MODES, COUNT(MODES), VIDEO_MODE, &overrides, &mode) ||
        !read_choice(root, "border", BORDERS, COUNT(BORDERS), VIDEO_BORDER, &overrides, &border) ||
        !read_choice(root, "graphics", GRAPHICS, COUNT(GRAPHICS), VIDEO_GRAPHICS, &overrides, &graphics)) return false;
    const cJSON *refresh = cJSON_GetObjectItemCaseSensitive(root, "scene_refresh");
    if (refresh && !cJSON_IsBool(refresh)) return false;
    if (refresh) overrides |= VIDEO_SCENE_REFRESH;
    *video = (game_video_t){.overrides = overrides, .mode = (display_mode_t)mode, .border = (game_border_t)border,
                            .graphics = (graphics_t)graphics, .scene_refresh = cJSON_IsTrue(refresh)};
    return true;
}

bool game_video_decode(const char *json, size_t length, game_video_t *video)
{
    *video = (game_video_t){0};
    cJSON *root = cJSON_ParseWithLength(json, length);
    bool ok = root && decode_object(root, video);
    cJSON_Delete(root);
    return ok;
}

esp_err_t game_video_load(const game_entry_t *game, game_video_t *video)
{
    *video = (game_video_t){0};
    char path[GAME_PATH_BYTES], json[GAME_VIDEO_JSON_MAX];
    size_t length;
    if (!game_storage_video_path(game, path)) return ESP_ERR_INVALID_STATE;
    rom_file_status_t status = rom_file_read_upto(path, (uint8_t *)json, sizeof json, &length);
    if (status == ROM_FILE_MISSING) return ESP_OK;
    if (status != ROM_FILE_OK || !game_video_decode(json, length, video)) {
        ESP_LOGW(TAG, "ignoring %s", path);
        return ESP_FAIL;
    }
    return ESP_OK;
}

static bool remove_file(const char *path) { return remove(path) == 0 || errno == ENOENT; }

esp_err_t game_video_save(const game_entry_t *game, const game_video_t *video)
{
    char path[GAME_PATH_BYTES], json[GAME_VIDEO_JSON_MAX];
    size_t length;
    if (!game_storage_video_path(game, path)) return ESP_ERR_INVALID_STATE;
    if (!video->overrides) return remove_file(path) ? ESP_OK : ESP_FAIL;
    if (!game_video_encode(video, json, sizeof json, &length)) return ESP_FAIL;
    return save_file_replace(path, (const uint8_t *)json, length) ? ESP_OK : ESP_FAIL;
}
