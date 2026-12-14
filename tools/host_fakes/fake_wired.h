#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Stand-in for an MCP23017 (BANK=0) on I2C port 1, wired to INT on GPIO44, plus esp_restart(). */
extern unsigned fake_restarts, fake_mcp_reads, fake_mcp_configs, fake_mcp_attempts;
/* Bit n of each: addresses 0x20 + n that answer; reads that fail while set. */
extern unsigned fake_mcp_present;
extern bool fake_mcp_read_fails;
extern int fake_mcp_bus_port, fake_mcp_sda, fake_mcp_scl;
extern uint8_t fake_mcp_regs[0x16];
void fake_mcp_reset(unsigned present);
/* Pin levels, bit 0..7 = GPA0..7, bit 8..15 = GPB0..7; 1 is released. INT follows the chip's rules. */
void fake_mcp_pins(uint16_t levels);
