#include "wired_pad.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include <stdatomic.h>

static const char *TAG = "player";
enum { FIRST_ADDRESS = 0x20, LAST_ADDRESS = 0x27, REG_IOCON = 0x0A, REG_GPIOA = 0x12, TIMEOUT_MS = 20,
       BUTTON_PINS_A = 0x7f, BUTTON_PINS_B = 0x01, IOCON_MIRROR = 0x40 };

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t device;
static uint8_t address;
static _Atomic bool active;
static _Atomic uint8_t settled;
static _Atomic uint32_t reports;

uint8_t wired_pad_decode(uint8_t port_a, uint8_t port_b)
{
    return (uint8_t)((~port_a & BUTTON_PINS_A) | ((~port_b & 1) << 7));
}

/* Registers 0x00..0x0D in order; IOCON is mirrored across both ports. */
static const uint8_t configuration[] = {
    0x00, 0xff, 0xff, 0x00, 0x00, BUTTON_PINS_A, BUTTON_PINS_B, 0x00, 0x00, 0x00, 0x00,
    IOCON_MIRROR, IOCON_MIRROR, 0xff, 0xff,
};

static esp_err_t find_chip(void)
{
    /* 0x05 is IOCON when a previous run left the chip in BANK=1 and a harmless GPINTENB write otherwise. */
    static const uint8_t leave_bank_one[] = {0x05, 0x00};
    for (unsigned candidate = FIRST_ADDRESS; candidate <= LAST_ADDRESS; ++candidate) {
        const i2c_device_config_t config = {.dev_addr_length = I2C_ADDR_BIT_LEN_7,
                                            .device_address = (uint16_t)candidate, .scl_speed_hz = 400000};
        esp_err_t error = i2c_master_bus_add_device(bus, &config, &device);
        if (error) return error;
        if (i2c_master_transmit(device, leave_bank_one, sizeof leave_bank_one, TIMEOUT_MS) == ESP_OK) {
            address = (uint8_t)candidate;
            return ESP_OK;
        }
        (void)i2c_master_bus_rm_device(device);
        device = NULL;
    }
    return ESP_ERR_NOT_FOUND;
}

static esp_err_t configure(void)
{
    esp_err_t error = i2c_master_transmit(device, configuration, sizeof configuration, TIMEOUT_MS);
    uint8_t iocon = 0, reg = REG_IOCON;
    if (!error) error = i2c_master_transmit_receive(device, &reg, 1, &iocon, 1, TIMEOUT_MS);
    if (!error && iocon != IOCON_MIRROR) error = ESP_FAIL;
    uint8_t pressed;
    if (!error) error = wired_pad_read(&pressed);
    return error;
}

esp_err_t wired_pad_start(void)
{
    const gpio_config_t interrupt = {.pin_bit_mask = 1ULL << WIRED_PAD_INT, .mode = GPIO_MODE_INPUT,
                                     .pull_up_en = GPIO_PULLUP_ENABLE};
    const i2c_master_bus_config_t bus_config = {.i2c_port = I2C_NUM_1, .sda_io_num = WIRED_PAD_SDA,
        .scl_io_num = WIRED_PAD_SCL, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true};
    esp_err_t error = gpio_config(&interrupt);
    /* Light sleep isolates every pin unless told otherwise; the bus must stay pulled up. */
    if (!error) error = gpio_sleep_sel_dis(WIRED_PAD_SDA);
    if (!error) error = gpio_sleep_sel_dis(WIRED_PAD_SCL);
    if (!error && !bus) error = i2c_new_master_bus(&bus_config, &bus);
    if (device) { (void)i2c_master_bus_rm_device(device); device = NULL; }
    if (!error) error = find_chip();
    if (!error) error = configure();
    if (!error) atomic_store(&active, true);
    if (error) ESP_LOGW(TAG, "PLAYER_WIRED,start,%s", esp_err_to_name(error));
    else ESP_LOGI(TAG, "PLAYER_WIRED,address,0x%02x", address);
    return error;
}

bool wired_pad_active(void) { return atomic_load(&active); }
uint8_t wired_pad_address(void) { return address; }

esp_err_t wired_pad_read(uint8_t *pressed)
{
    const uint8_t reg = REG_GPIOA;
    uint8_t ports[2];
    const esp_err_t error = i2c_master_transmit_receive(device, &reg, 1, ports, sizeof ports, TIMEOUT_MS);
    if (!error) *pressed = wired_pad_decode(ports[0], ports[1]);
    return error;
}

void wired_pad_publish(uint8_t pressed)
{
    if (atomic_exchange(&settled, pressed) != pressed) atomic_fetch_add(&reports, 1);
}

uint8_t wired_pad_mask(void) { return atomic_load(&settled); }
uint32_t wired_pad_reports(void) { return atomic_load(&reports); }
