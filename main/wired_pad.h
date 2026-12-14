#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define WIRED_PAD_SDA 1
#define WIRED_PAD_SCL 2
/* MCP23017 INTA (active low, mirrored); RXD on the board, unused by the USB-Serial-JTAG console. */
#define WIRED_PAD_INT 44

/* Pressed mask in controller_raw() bit order: Down, Left, Up, Right, Select, B, A (GPA0..GPA6), Start (GPB0). */
uint8_t wired_pad_decode(uint8_t port_a, uint8_t port_b);

/* Finds the MCP23017 at 0x20..0x27 on I2C port 1 and configures it. ESP_ERR_NOT_FOUND when none answers. */
esp_err_t wired_pad_start(void);
bool wired_pad_active(void);
uint8_t wired_pad_address(void);

/* One transaction over GPIOA and GPIOB; it also clears INT. */
esp_err_t wired_pad_read(uint8_t *pressed);

/* The debounced mask the controller reports. */
void wired_pad_publish(uint8_t pressed);
uint8_t wired_pad_mask(void);
uint32_t wired_pad_reports(void);
