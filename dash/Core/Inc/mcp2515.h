#ifndef MCP2515_H
#define MCP2515_H

#include "stm32f7xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

/* ─── SPI instruction bytes (from MCP2515 datasheet) ─────── */
/* n - Rx buffer, m=0 - start at header, m=1 - start at data[0]
 * a+b - Tx buffer, c - start at header/data
 * */
#define MCP_CMD_RESET        0xC0   /* 1100 0000 */
#define MCP_CMD_READ_REG     0x03   /* 0000 0011, then address byte */
#define MCP_CMD_WRITE_REG    0x02   /* 0000 0010, then address byte */
#define MCP_CMD_READ_RX0     0x90   /* 1001 0000, n=0 m=0 */
#define MCP_CMD_READ_RX1     0x94   /* 1001 0100, n=1 m=0 */
#define MCP_CMD_LOAD_TX0     0x40   /* 0100 0000, a=0 b=0 c=0 */
#define MCP_CMD_LOAD_TX1     0x42   /* 0100 0010, a=0 b=0 c=1 */
#define MCP_CMD_LOAD_TX2     0x44   /* 0100 0100, a=1 b=0 c=0 */
#define MCP_CMD_RTS_TX0      0x81   /* 1000 0001, send buffer TX0 */
#define MCP_CMD_READ_STATUS  0xA0   /* 1010 0000 */
#define MCP_CMD_BIT_MODIFY   0x05   /* 0000 0101 */

/* ─── Bit timing ──────────────────────────────────────────── */
#define MCP_REG_CNF3         0x28
#define MCP_REG_CNF2         0x29
#define MCP_REG_CNF1         0x2A

/* ─── Mode / Status ───────────────────────────────────────── */
#define MCP_REG_CANCTRL      0x0F   /* enter Normal mode */
#define MCP_REG_CANINTF      0x2C   /* check RX flags */

/* ─── Masks ───────────────────────────────────────────────── */
#define MCP_REG_RXM0SIDH     0x20
#define MCP_REG_RXM0SIDL     0x21

/* ─── Filters ───────────────────────────── */
#define MCP_REG_RXF0SIDH     0x00
#define MCP_REG_RXF0SIDL     0x01
#define MCP_REG_RXF1SIDH     0x04
#define MCP_REG_RXF1SIDL     0x05
#define MCP_REG_RXF2SIDH     0x08
#define MCP_REG_RXF2SIDL     0x09
#define MCP_REG_RXF3SIDH     0x10
#define MCP_REG_RXF3SIDL     0x11
#define MCP_REG_RXF4SIDH     0x14	// filter 4 (unused, park to avoid ID 0)
#define MCP_REG_RXF4SIDL     0x15
#define MCP_REG_RXF5SIDH     0x18	// filter 5 (unused, park to avoid ID 0)
#define MCP_REG_RXF5SIDL     0x19

/* ─── Crystal ─────────────────────────── */
#ifndef MCP_CRYSTAL_HZ
#define MCP_CRYSTAL_HZ  8000000UL
#endif

/* ─── API ─────────────────────────────────────────────────── */
void  mcp2515_init(void);
bool  mcp2515_rx_available(void);
bool  mcp2515_read_frame(uint32_t *id, uint8_t *dlc, uint8_t *data);
bool  mcp2515_send_frame(uint32_t id, uint8_t dlc, const uint8_t *data);

/* Low-level (for debugging) */
uint8_t mcp2515_read_reg(uint8_t addr);
void    mcp2515_write_reg(uint8_t addr, uint8_t val);

#endif
