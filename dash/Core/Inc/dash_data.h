#ifndef DASH_DATA_H
#define DASH_DATA_H

#include <stdint.h>
#include <stdbool.h>

/* ─── CAN message IDs ─────────────────────────────────────── */
#define CAN_ID_BMS_STATUS       0x100
#define CAN_ID_BMS_MEASUREMENTS 0x101
#define CAN_ID_VCU_STATUS       0x200
#define CAN_ID_VCU_SENSORS      0x201
#define CAN_ID_DASH_STATUS      0x300

/* ─── Data model ──────────────────────────────────────────── */
typedef struct {
    /* BMS_STATUS (0x100) */
    uint8_t  bms_state;          /* 0=IDLE 1=READY 2=ERROR */
    uint8_t  air_state;          /* 0=OPEN 1=CLOSED */
    float    soc_pct;            /* 0-100 % */
    float    power_limit_w;      /* 0-65535 W */
    float    pack_temp_c;        /* -40 to 215 °C */
    uint8_t  bms_faults;         /* bitmask */

    /* BMS_MEASUREMENTS (0x101) */
    float    pack_voltage_v;
    float    pack_current_a;
    float    pack_power_w;

    /* VCU_STATUS (0x200) */
    uint8_t  vcu_state;          /* 0=IDLE 1=READY 2=ERROR */
    uint8_t  map_mode;           /* 0=ECO 1=NORMAL 2=SPORT */
    uint8_t  vcu_faults;         /* bitmask */
    float    gas_request_pct;
    float    power_request_w;

    /* VCU_SENSORS (0x201) */
    float    pedal1_pct;
    float    pedal2_pct;
    uint16_t wheel_speed_rpm;

    /* Watchdog */
    uint32_t last_bms_rx_tick;
    uint32_t last_vcu_rx_tick;
    bool     bms_data_valid;
    bool     vcu_data_valid;

    /* Dashboard state */
    uint8_t  requested_map;      /* 0=ECO 1=NORMAL 2=SPORT */
    uint8_t  dash_state;         /* 0=INIT 1=ACTIVE */
} dash_data_t;

/* ─── API ─────────────────────────────────────────────────── */
void dash_data_init(dash_data_t *d);
void dash_data_parse(dash_data_t *d, uint32_t id, uint8_t dlc, const uint8_t *data);
void dash_data_send_status(const dash_data_t *d);
bool dash_data_bms_timeout(const dash_data_t *d, uint32_t timeout_ms);
bool dash_data_vcu_timeout(const dash_data_t *d, uint32_t timeout_ms);

#endif /* DASH_DATA_H */
