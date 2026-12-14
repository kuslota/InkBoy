#!/usr/bin/env python3
"""Wired pad (MCP23017 on I2C port 1, INT on GPIO44) through the real wired_pad, input, controller and idle modules."""
from host_build import run

CODE = r'''
#define CONFIG_PM_ENABLE 1
#include "menu_idle.c"
#include <assert.h>
#include <setjmp.h>
#include <string.h>
#include "fake_ble_gamepad.h"
#include "fake_usb_gamepad.h"
#include "fake_wired.h"
#include "host_fakes.h"
#include "wired_pad.h"

bool game_session_save_idle(void) { return true; }

enum { DOWN = 1, LEFT = 2, UP = 4, RIGHT = 8, SELECT = 16, B = 32, A = 64, START = 128 };
/* Pin levels: A buttons at bits 0..6, Start on GPB0 at bit 8; 1 is released. */
static uint16_t levels(uint8_t mask) { return (uint16_t)(0xffff & ~((mask & 0x7f) | ((mask & 0x80) << 1))); }

static TaskHandle_t watch(void) { TaskHandle_t t = host_task_find("player_buttons"); assert(t); return t; }
static unsigned run_watch(void) { unsigned before = host_task_delays(); host_task_run(watch()); return host_task_delays() - before; }
static jmp_buf stop;
static unsigned delays_left;
static void limit(void) { if (!--delays_left) longjmp(stop, 1); }
/* The task polls without blocking while it samples, so cut it off after n delays. */
static void run_limited(unsigned n)
{
    delays_left = n; host_delay_hook = limit;
    if (!setjmp(stop)) host_task_run(watch());
    host_delay_hook = NULL;
}
static bool int_armed(void) { return host_gpio_interrupt_armed(WIRED_PAD_INT, GPIO_INTR_LOW_LEVEL); }

static void boot(int saved, unsigned present)
{
    host_fakes_reset(); fake_usb_reset(); fake_mcp_reset(present);
    fake_ble_started = false; fake_ble_starts = fake_ble_stops = 0;
    if (saved >= 0) host_nvs_seed("gamepad", "controller", HOST_NVS_U8, &(uint8_t){(uint8_t)saved}, 1);
    nvs_handle_t handle; assert(nvs_open("gamepad", NVS_READWRITE, &handle) == ESP_OK);
    assert(input_start_hardware_watch() == ESP_OK);
    controller_load(handle); input_load_mapping(handle);
}

static void wired(unsigned present)
{
    boot(CONTROLLER_WIRED, present);
    assert(controller_start() == ESP_OK && controller_transport() == CONTROLLER_WIRED);
    run_watch();
}

static void decoding(void)
{
    assert(wired_pad_decode(0xff, 0xff) == 0);
    assert(wired_pad_decode(0xfe, 0xff) == DOWN && wired_pad_decode(0xfd, 0xff) == LEFT && wired_pad_decode(0xfb, 0xff) == UP);
    assert(wired_pad_decode(0xf7, 0xff) == RIGHT && wired_pad_decode(0xef, 0xff) == SELECT);
    assert(wired_pad_decode(0xdf, 0xff) == B && wired_pad_decode(0xbf, 0xff) == A);
    assert(wired_pad_decode(0xff, 0xfe) == START);
    assert(wired_pad_decode(0x7f, 0xfe) == START && wired_pad_decode(0xff, 0x7f) == 0); /* GPA7 and GPB7 are ignored. */
    assert(wired_pad_decode(0x00, 0x00) == 0xff);
}

static void probe_and_setup(void)
{
    wired(1u << 3);
    assert(wired_pad_active() && wired_pad_address() == 0x23 && host_log_count("PLAYER_WIRED,address,0x23") == 1);
    assert(fake_mcp_bus_port == 1 && fake_mcp_sda == 1 && fake_mcp_scl == 2);
    assert(host_trace_has("gpio_sleep_sel_dis(1)") && host_trace_has("gpio_sleep_sel_dis(2)"));
    const uint8_t *r = fake_mcp_regs;
    assert(r[0] == 0xff && r[1] == 0xff && r[2] == 0 && r[3] == 0 && r[4] == 0x7f && r[5] == 0x01);
    assert(r[8] == 0 && r[9] == 0 && r[10] == 0x40 && r[11] == 0x40 && r[12] == 0xff && r[13] == 0xff);
    assert(controller_connected() && controller_raw() == 0 && controller_status() == CONTROLLER_WIRED_CONNECTED);
    wired(1u << 0);
    assert(wired_pad_address() == 0x20 && fake_mcp_attempts == 2); /* Bank reset and setup. */
}

static void missing_chip_falls_back(void)
{
    boot(CONTROLLER_WIRED, 0);
    assert(controller_start() == ESP_OK);
    assert(controller_transport() == CONTROLLER_BLUETOOTH && fake_ble_started && !wired_pad_active());
    assert(host_nvs_u8("gamepad", "controller") == CONTROLLER_WIRED);
    assert(host_log_count("PLAYER_WIRED,start,ESP_ERR") == 1 && host_log_count("transport,wired,result,ESP_ERR") == 1);
    assert(fake_mcp_attempts == 8);
}

static void saved_values(void)
{
    for (unsigned value = 0; value < 3; ++value) {
        boot((int)value, 1);
        assert(controller_transport() == (controller_transport_t)value);
    }
    boot(3, 1); assert(controller_transport() == CONTROLLER_BLUETOOTH);
    boot(255, 1); assert(controller_transport() == CONTROLLER_BLUETOOTH);
}

static void restart_is_decided_by_the_saved_choice(void)
{
    boot(-1, 1); assert(controller_start() == ESP_OK);
    assert(!controller_needs_restart(CONTROLLER_BLUETOOTH) && !controller_needs_restart(CONTROLLER_USB));
    assert(controller_needs_restart(CONTROLLER_WIRED) && controller_select(CONTROLLER_WIRED) == ESP_ERR_INVALID_STATE);
    assert(controller_saved() == CONTROLLER_BLUETOOTH && !fake_restarts);
    wired(1);
    assert(controller_saved() == CONTROLLER_WIRED && !controller_needs_restart(CONTROLLER_WIRED));
    assert(controller_needs_restart(CONTROLLER_USB) && controller_needs_restart(CONTROLLER_BLUETOOTH));
    /* Fallback: saved Wired, running Bluetooth. Both choices restart. */
    boot(CONTROLLER_WIRED, 0); assert(controller_start() == ESP_OK && controller_transport() == CONTROLLER_BLUETOOTH);
    assert(controller_saved() == CONTROLLER_WIRED && controller_needs_restart(CONTROLLER_WIRED) && controller_needs_restart(CONTROLLER_BLUETOOTH));
    assert(controller_save(CONTROLLER_BLUETOOTH) == ESP_OK && host_nvs_u8("gamepad", "controller") == CONTROLLER_BLUETOOTH);
}

static void debounce_10ms(void)
{
    wired(1);
    assert(run_watch() == 0 && int_armed() && input_board_idle());
    unsigned reads = fake_mcp_reads;
    fake_mcp_pins(levels(START)); /* INT low: the ISR wakes the watcher, which samples every 10 ms while settling. */
    assert(!int_armed());
    unsigned polls = run_watch();
    assert(polls >= 1 && polls <= 2 && controller_raw() == START && input_buttons() == 8 /* GB Start */ && fake_mcp_reads > reads);
    assert(!input_board_idle() && int_armed() && controller_status() == CONTROLLER_WIRED_CONNECTED);
    run_watch(); assert(!input_board_idle() && controller_raw() == START); /* Held: nothing polls, INT stays armed. */
    assert(run_watch() == 0 && int_armed());
    host_clock_us += 5000; fake_mcp_pins(levels(0)); run_watch(); host_clock_us += 20000;
    assert(controller_raw() == 0 && input_board_idle());
}

static void short_bounce_is_ignored(void)
{
    wired(1);
    fake_mcp_pins(levels(A)); /* Gone again before the next sample. */
    fake_mcp_pins(levels(0));
    host_clock_us += 3000; run_watch();
    assert(controller_raw() == 0 && wired_pad_reports() == 0 && input_board_idle());
    /* Pressed at the first sample, released at the second: never accepted. */
    host_gpio_level[WIRED_PAD_INT] = 1;
    host_delay_hook = NULL;
    fake_mcp_pins(levels(A)); input_sample_hardware();
    host_clock_us += 10000; fake_mcp_pins(levels(0)); input_sample_hardware();
    host_clock_us += 10000; input_sample_hardware();
    assert(controller_raw() == 0 && wired_pad_reports() == 0 && input_board_idle());
    /* Pressed at two samples 8 ms or more apart: accepted at the second and notifies. */
    fake_mcp_pins(levels(UP | RIGHT)); input_sample_hardware();
    assert(controller_raw() == 0 && !input_board_idle());
    host_clock_us += 7999; input_sample_hardware(); assert(controller_raw() == 0);
    host_clock_us += 1; input_sample_hardware(); assert(controller_raw() == (UP | RIGHT) && wired_pad_reports() == 1);
    /* A different press restarts the window. */
    fake_mcp_pins(levels(UP)); host_clock_us += 10000; input_sample_hardware(); assert(controller_raw() == (UP | RIGHT));
    host_clock_us += 10000; input_sample_hardware(); assert(controller_raw() == UP);
}

static void int_stuck_low_keeps_sampling(void)
{
    wired(1);
    fake_mcp_pins(levels(A)); /* INT is now low and stays low until a read succeeds. */
    fake_mcp_read_fails = true;
    const unsigned reads = fake_mcp_reads;
    run_limited(8);
    assert(delays_left == 0 && fake_mcp_reads >= reads + 8 && host_gpio_level[WIRED_PAD_INT] == 0);
    assert(!int_armed() && host_log_count("PLAYER_WIRED,read,failed") == 1 && controller_raw() == 0);
    const unsigned calls = host_gpio_isr_calls; /* Restarting the task repeats its BOOT self-test; INT itself never fires again. */
    run_limited(8);
    assert(host_gpio_isr_calls == calls + 1 && fake_mcp_reads >= reads + 16 && !input_board_idle());
    fake_mcp_read_fails = false;
    run_limited(8);
    assert(delays_left > 0 && controller_raw() == A && int_armed() && host_gpio_level[WIRED_PAD_INT] == 1);
}

static void unplugged_pad_releases_and_sleeps(void)
{
    wired(1);
    fake_mcp_pins(levels(RIGHT)); run_watch(); assert(controller_raw() == RIGHT);
    fake_mcp_read_fails = true; /* Pad unplugged: INT floats high, the next wake finds the bus dead. */
    host_clock_us += 1000000; run_watch();
    assert(controller_raw() == 0 && input_buttons() == 0 && host_log_count("PLAYER_WIRED,read,failed") == 1);
    assert(int_armed() && input_board_idle() && possible(NULL) && run_watch() == 0);
    assert(input_sleep_wakeup(true) == ESP_OK && host_gpio_wake[WIRED_PAD_INT]);
    fake_mcp_read_fails = false; /* Plugged back in: the next INT fall retries and clears the fault. */
    fake_mcp_pins(levels(B)); run_watch(); host_clock_us += 20000; run_watch();
    assert(controller_raw() == B && int_armed());
}

static void sleep_in_wired_menus(void)
{
    wired(1);
    assert(controller_connected() && !controller_remote_connected() && possible(NULL));
    assert(input_sleep_wakeup(true) == ESP_OK && host_gpio_wake[WIRED_PAD_INT] && host_trace_has("gpio_wakeup_enable(44,4)"));
    assert(input_sleep_wakeup(false) == ESP_OK && !host_gpio_wake[WIRED_PAD_INT] && host_trace_has("gpio_wakeup_disable(44)"));
    fake_mcp_pins(levels(DOWN));
    assert(button_down(NULL)); /* INT low: the backstop sees a press the wake missed. */
    run_watch(); host_clock_us += 20000; run_watch();
    assert(controller_raw() == DOWN && !possible(NULL)); /* Held: not quiet. */
    fake_mcp_pins(levels(0)); run_watch(); host_clock_us += 20000; run_watch();
    assert(possible(NULL) && !button_down(NULL));
}

static void other_transports_leave_pin_alone(void)
{
    boot(-1, 1); assert(controller_start() == ESP_OK);
    host_gpio_level[WIRED_PAD_INT] = 0;
    assert(!button_down(NULL) && input_sleep_wakeup(true) == ESP_OK && !host_gpio_wake[WIRED_PAD_INT]);
    assert(controller_remote_connected() == controller_connected());
    assert(!int_armed() && !fake_mcp_reads);
}

static void usb_stays_off(void)
{
    wired(1);
    assert(!usb_gamepad_running() && !controller_host_running() && !controller_parked() && !controller_plug_pending());
    assert(!controller_menu_service() && controller_menu_deadline() == INT64_MAX && controller_toggle_usb() == ESP_OK);
    assert(!fake_usb_starts && !controller_bluetooth_started());
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"decoding", decoding}, {"setup", probe_and_setup}, {"missing", missing_chip_falls_back}, {"saved", saved_values},
        {"restart", restart_is_decided_by_the_saved_choice}, {"debounce", debounce_10ms}, {"bounce", short_bounce_is_ignored},
        {"failure", int_stuck_low_keeps_sampling}, {"unplug", unplugged_pad_releases_and_sleeps}, {"sleep", sleep_in_wired_menus}, {"others", other_transports_leave_pin_alone},
        {"usb", usb_stays_off},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
        if (!strcmp(argv[1], cases[i].name)) { cases[i].run(); return 0; }
    assert(0);
}
'''

run(CODE, modules=['input.c', 'controller.c'], fakes=['fake_screen.c', 'fake_ble_gamepad.c', 'fake_usb_gamepad.c'],
    scenarios=[[n] for n in ('decoding', 'setup', 'missing', 'saved', 'restart', 'debounce', 'bounce', 'failure', 'unplug', 'sleep', 'others', 'usb')])
print('PASS: port decoding incl. Start on GPB0, probe and MCP setup, missing chip falls back, saved values, restart into/out of Wired, '
      '10 ms debounce, no re-arm storm on read failure, Wired menus still light-sleep with GPIO44 wake, other transports ignore GPIO44')
