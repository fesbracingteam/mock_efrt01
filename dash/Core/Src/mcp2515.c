#include "mcp2515.h"
#include "main.h"
#include "spi.h"
#include "stm32f7xx_hal_spi.h"

extern SPI_HandleTypeDef hspi3;

/* ═══════════════════════════════════════════════════════════
 *  Chip select
 * ═══════════════════════════════════════════════════════════ */
static void cs_low(void)  { HAL_GPIO_WritePin(MCP2515_CS_GPIO_Port, MCP2515_CS_Pin, GPIO_PIN_RESET); }
static void cs_high(void) { HAL_GPIO_WritePin(MCP2515_CS_GPIO_Port, MCP2515_CS_Pin, GPIO_PIN_SET); }

/* ═══════════════════════════════════════════════════════════
 *  Low-level SPI
 * ═══════════════════════════════════════════════════════════ */

uint8_t mcp2515_read_reg(uint8_t addr)
{
    /* CS↓ → send 0x03 (READ) → send addr → recv data → CS↑ */
    uint8_t tx[2] = { MCP_CMD_READ_REG, addr };
    uint8_t rx[2];
    cs_low();
    HAL_SPI_TransmitReceive(&hspi3, tx, rx, 2, 100);
    cs_high();
    return rx[1];
}

void mcp2515_write_reg(uint8_t addr, uint8_t val)
{
    /* CS↓ → send 0x02 (WRITE) → send addr → send data → CS↑ */
    uint8_t tx[3] = { MCP_CMD_WRITE_REG, addr, val };
    cs_low();
    HAL_SPI_Transmit(&hspi3, tx, 3, 100);
    cs_high();
}

/* ═══════════════════════════════════════════════════════════
 *  Bit timing (500 kbit/s, 75 % sample point)
 * ═══════════════════════════════════════════════════════════ */

static void set_bit_timing_500k(void)
{
    /*
     * 8 MHz, BRP=0 → TQ = 8 MHz (125 ns)
     * 16 TQs → 500 kbit/s
     * SYNC(1) + PRSEG(5) + PHSEG1(6) + PHSEG2(4) = 16
     * Sample = 12/16 = 75 %
     *
     * CNF2: BTLMODE=0 SAM=1 PHSEG1=110 PRSEG=101  → 0111 0101 = 0x75
     * CNF3: SOF=0 WAKFIL=0 --- PHSEG2=100         → 0000 0100 = 0x04
     */
    mcp2515_write_reg(MCP_REG_CNF1, 0x00);
    mcp2515_write_reg(MCP_REG_CNF2, 0x75);
    mcp2515_write_reg(MCP_REG_CNF3, 0x04);
}

/* ═══════════════════════════════════════════════════════════
 *  Filters
  * ═══════════════════════════════════════════════════════════ */

static void write_std_id(uint8_t sidh_addr, uint16_t id)
{
    /* SIDH = ID[10:3], SIDL = ID[2:0]<<4 */
    mcp2515_write_reg(sidh_addr,     (uint8_t)((id >> 3) & 0xFF));
    mcp2515_write_reg(sidh_addr + 1, (uint8_t)((id & 0x07) << 4));
}

static void configure_filters(void)
{
    /* Mask 0: exact 11-bit match */
    mcp2515_write_reg(MCP_REG_RXM0SIDH, 0xFF);   /* all 8 high bits must match */
    mcp2515_write_reg(MCP_REG_RXM0SIDL, 0xE0);   /* all 3 low bits must match */

    /* Filters (all 6, per spec) */
    write_std_id(MCP_REG_RXF0SIDH, 0x100);   /* BMS_STATUS */
    write_std_id(MCP_REG_RXF1SIDH, 0x101);   /* BMS_MEASUREMENTS */
    write_std_id(MCP_REG_RXF2SIDH, 0x200);   /* VCU_STATUS */
    write_std_id(MCP_REG_RXF3SIDH, 0x201);   /* VCU_SENSORS */
    /* Filters 4-5: pin to an ID that won't be received.
	Prevents them from matching ID 0 at POR. */
    write_std_id(MCP_REG_RXF4SIDH, 0x300);
    write_std_id(MCP_REG_RXF5SIDH, 0x300);
}

/* ═══════════════════════════════════════════════════════════
 *  Init
 * ═══════════════════════════════════════════════════════════ */

void mcp2515_init(void)
{
    /* 1. Software reset via SPI (no hardware RESET pin needed) */
    uint8_t reset_cmd = MCP_CMD_RESET;
    cs_low();
    HAL_SPI_Transmit(&hspi3, &reset_cmd, 1, 100);
    cs_high();
    HAL_Delay(10);

    /* 2. After reset, chip is in Configuration mode. Set bit timing. */
    set_bit_timing_500k();

    /* 3. Standard ID mode */
    // RXB0CTRL (0x60): RXM[5:4] = 01 → Standard ID mode
    mcp2515_write_reg(0x60, 0x20);
    // RXB1CTRL (0x70): RXM[5:4] = 01 → Standard ID mode
    mcp2515_write_reg(0x70, 0x20);

    /* 4. Set filters and mask */
    configure_filters();

    /* 5. Enter Normal mode: write REQOP = 000 to CANCTRL */
    mcp2515_write_reg(MCP_REG_CANCTRL, 0x00);
    HAL_Delay(1);
}

/* ═══════════════════════════════════════════════════════════
 *  Receive
 * ═══════════════════════════════════════════════════════════ */

bool mcp2515_rx_available(void)
{
    /* INT pin active-low: LOW = frame waiting */
    return (HAL_GPIO_ReadPin(MCP2515_INT_GPIO_Port, MCP2515_INT_Pin) == GPIO_PIN_RESET);
}

bool mcp2515_read_frame(uint32_t *id, uint8_t *dlc, uint8_t *data)
{
    /*
     * READ RX BUFFER 0: CS↓ → send 0x90 → recv 13 bytes → CS↑
     * Bytes: SIDH, SIDL, EID8, EID0, DLC, DATA[0..7]
     * RX0IF flag is auto-cleared when CS goes high.
     */
    uint8_t cmd = MCP_CMD_READ_RX0;
    uint8_t buf[13];

    cs_low();
    HAL_SPI_TransmitReceive(&hspi3, &cmd, &buf[0], 1, 100);
    HAL_SPI_TransmitReceive(&hspi3, (uint8_t[1]){0}, &buf[1], 12, 100);
    cs_high();

    /* Extract ID from SIDH + SIDL */
    *id  = (uint32_t)(((uint16_t)buf[0] << 3) | ((buf[1] >> 4) & 0x07));
    *dlc = buf[4] & 0x0F;
    if (*dlc > 8) *dlc = 8;

    /* Copy data */
    for (uint8_t i = 0; i < *dlc; i++) {
        data[i] = buf[5 + i];
    }

    return true;
}

/* ═══════════════════════════════════════════════════════════
 *  Transmit
 * ═══════════════════════════════════════════════════════════ */

bool mcp2515_send_frame(uint32_t id, uint8_t dlc, const uint8_t *data)
{
    if (dlc > 8) dlc = 8;

    /* Which TX buffer is free? (TXxIF = 1 means free) */
    uint8_t intf = mcp2515_read_reg(MCP_REG_CANINTF);

    uint8_t load_cmd, rts_cmd;

    if (intf & 0x08) {         // TX0IF → TX0 free
        load_cmd = 0x40;       // LOAD TX0 header
        rts_cmd  = 0x81;       // RTS TX0
    } else if (intf & 0x10) {  // TX1IF → TX1 free
        load_cmd = 0x42;       // LOAD TX1 header
        rts_cmd  = 0x82;       // RTS TX1
    } else if (intf & 0x20) {  // TX2IF → TX2 free
        load_cmd = 0x44;       // LOAD TX2 header
        rts_cmd  = 0x84;       // RTS TX2
    } else {
        return false;           // all three busy → drop frame
    }

    /* 1. LOAD header */
    uint8_t hdr[6];
    hdr[0] = load_cmd;                          /* instruction */
    hdr[1] = (uint8_t)((id >> 3) & 0xFF);
    hdr[2] = (uint8_t)((id & 0x07) << 4);               /* SIDL */
    hdr[3] = 0x00;                                      /* EID8 (unused) */
    hdr[4] = 0x00;                                      /* EID0 (unused) */
    hdr[5] = dlc & 0x0F;                                /* DLC */

    cs_low();
    HAL_SPI_Transmit(&hspi3, hdr, 6, 100);
    cs_high();

    /* 2. LOAD data */
    uint8_t dt[9];
    dt[0] = load_cmd | 0x01;                   
    for (uint8_t i = 0; i < 8; i++) {
        dt[1 + i] = (i < dlc) ? data[i] : 0x00;
    }

    cs_low();
    HAL_SPI_Transmit(&hspi3, dt, 9, 100);
    cs_high();

    cs_low();
    HAL_SPI_Transmit(&hspi3, &rts_cmd, 1, 100);
    cs_high();

    return true;
}


