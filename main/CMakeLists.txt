if(INKBOY_GDEM_PROBE AND (NOT INKBOY_GDEM_PLAYER OR INKBOY_GDEM0189T61_FIRST_LIGHT))
    message(FATAL_ERROR "GDEM probe requires INKBOY_GDEM_PLAYER and cannot be combined with first light")
endif()

if(INKBOY_GDEM0189T61_FIRST_LIGHT)
    idf_component_register(SRCS "gdem0189t61_first_light.c" "gdem_panel.c" INCLUDE_DIRS "."
        REQUIRES ws154_pins ws154_power esp_driver_gpio esp_driver_spi esp_driver_usb_serial_jtag esp_timer)
    return()
endif()

set(inkboy_entry "app.c")
if(INKBOY_GDEM_PROBE)
    set(inkboy_entry "gdem_probe.c")
endif()

idf_component_register(SRCS "${inkboy_entry}" "clock.c" "controller.c" "display_config.c" "display_preset.c" "game_session.c"
    "game_storage.c" "game_video.c" "gray_motion.c" "gray_profile_store.c" "gray_settings_ui.c"
    "input.c" "latest_frame.c" "menu.c" "menu_idle.c" "orientation.c" "power.c" "preset_json.c" "preset_store.c" "preset_ui.c" "save_ui.c" "screen.c" "screen_draw.c" "settings_ui.c" "video_ui.c" "wired_pad.c"
    INCLUDE_DIRS "." PRIV_REQUIRES esp_driver_usb_serial_jtag esp_pm REQUIRES espressif__cjson game_audio ble_gamepad nvs_flash fatfs esp32-gameboy epd_fast ssd1681_fast ws154_pins ws154_power esp_timer esp_driver_gpio esp_driver_i2c esp_hw_support)

if(INKBOY_DIAGNOSTICS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE INKBOY_DIAGNOSTICS=1)
    target_sources(${COMPONENT_LIB} PRIVATE "diagnostics.c")
endif()

if(INKBOY_GDEM_PROBE)
    if(NOT INKBOY_GDEM_PROBE_ROM)
        set(INKBOY_GDEM_PROBE_ROM "${CMAKE_CURRENT_LIST_DIR}/../roms/big2small.gb")
    endif()
    target_add_binary_data(${COMPONENT_LIB} "${INKBOY_GDEM_PROBE_ROM}" BINARY RENAME_TO probe_rom)
endif()

if(INKBOY_GDEM_PLAYER)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE INKBOY_GDEM_PLAYER=1)
    target_sources(${COMPONENT_LIB} PRIVATE "gdem_darkness.c")
endif()
