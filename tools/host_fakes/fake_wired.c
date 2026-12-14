#include "fake_wired.h"
#include <driver/i2c_master.h>
#include <driver/gpio.h>
#include "host_fakes.h"
#include <string.h>

enum { GPINTEN_A = 0x04, GPIOA = 0x12, GPIOB = 0x13 };
unsigned fake_restarts, fake_mcp_reads, fake_mcp_configs, fake_mcp_attempts, fake_mcp_present;
bool fake_mcp_read_fails;
int fake_mcp_bus_port, fake_mcp_sda, fake_mcp_scl;
uint8_t fake_mcp_regs[0x16];
static uint16_t pins = 0xffff, seen = 0xffff;
static struct host_i2c_bus { int unused; } bus;
static struct host_i2c_dev { unsigned address; } devices[8];
static unsigned device_count;

void esp_restart(void) { host_trace("esp_restart"); ++fake_restarts; }
esp_err_t gpio_sleep_sel_dis(gpio_num_t pin) { host_trace("gpio_sleep_sel_dis(%d)", pin); return ESP_OK; }

static void update_int(void)
{
    const uint16_t enabled = (uint16_t)(fake_mcp_regs[GPINTEN_A] | fake_mcp_regs[GPINTEN_A + 1] << 8);
    host_gpio_level[44] = ((pins ^ seen) & enabled) ? 0 : 1;
}

void fake_mcp_pins(uint16_t levels)
{
    pins = levels;
    const int level = ((pins ^ seen) & (uint16_t)(fake_mcp_regs[GPINTEN_A] | fake_mcp_regs[GPINTEN_A + 1] << 8)) ? 0 : 1;
    host_gpio_drive(44, level);
}

void fake_mcp_reset(unsigned present)
{
    fake_restarts = fake_mcp_reads = fake_mcp_configs = fake_mcp_attempts = 0;
    fake_mcp_present = present; fake_mcp_read_fails = false;
    memset(fake_mcp_regs, 0, sizeof fake_mcp_regs);
    fake_mcp_regs[0] = fake_mcp_regs[1] = 0xff;
    pins = seen = 0xffff; device_count = 0;
    host_gpio_level[44] = 1;
}

esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *config, i2c_master_bus_handle_t *out)
{
    fake_mcp_bus_port = config->i2c_port; fake_mcp_sda = config->sda_io_num; fake_mcp_scl = config->scl_io_num;
    *out = &bus;
    return ESP_OK;
}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b) { (void)b; return ESP_OK; }

esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b, const i2c_device_config_t *config, i2c_master_dev_handle_t *out)
{
    (void)b;
    if (config->scl_speed_hz != 400000) return ESP_ERR_INVALID_ARG;
    devices[device_count % 8].address = config->device_address;
    *out = &devices[device_count++ % 8];
    return ESP_OK;
}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d) { (void)d; return ESP_OK; }

static bool answers(i2c_master_dev_handle_t d)
{
    return d->address >= 0x20 && d->address <= 0x27 && (fake_mcp_present >> (d->address - 0x20) & 1);
}

esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d, const uint8_t *data, size_t size, int timeout_ms)
{
    (void)timeout_ms;
    ++fake_mcp_attempts;
    if (!answers(d)) return ESP_ERR_INVALID_STATE;
    if (size > 2) ++fake_mcp_configs;
    for (size_t i = 1; i < size && data[0] + i - 1 < sizeof fake_mcp_regs; ++i) fake_mcp_regs[data[0] + i - 1] = data[i];
    update_int();
    return ESP_OK;
}

esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d, const uint8_t *write, size_t write_size,
                                      uint8_t *read, size_t read_size, int timeout_ms)
{
    (void)timeout_ms;
    if (!answers(d) || write_size != 1) return ESP_ERR_INVALID_STATE;
    if (write[0] != GPIOA) {
        for (size_t i = 0; i < read_size; ++i) read[i] = fake_mcp_regs[write[0] + i];
        return ESP_OK;
    }
    ++fake_mcp_reads;
    if (fake_mcp_read_fails) return ESP_ERR_TIMEOUT;
    for (size_t i = 0; i < read_size; ++i) read[i] = (uint8_t)(pins >> (8 * (write[0] + i - GPIOA)));
    seen = pins;
    update_int();
    return ESP_OK;
}
