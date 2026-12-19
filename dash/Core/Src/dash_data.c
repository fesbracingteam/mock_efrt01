#include "dash_data.h"
#include "mcp2515.h"
#include "mock.h"
#include "stm32f7xx_hal.h"

void dash_data_init(dash_data_t *d)
{
    d->bms_state       = 0;
    d->air_state       = 0;
    d->soc_pct         = 0.0f;
    d->power_limit_w   = 0.0f;
    d->pack_temp_c     = 0.0f;
    d->bms_faults      = 0;
    d->pack_voltage_v  = 0.0f;
    d->pack_current_a  = 0.0f;
    d->pack_power_w    = 0.0f;
    d->vcu_state       = 0;
    d->map_mode        = 0;
    d->vcu_faults      = 0;
    d->gas_request_pct = 0.0f;
    d->power_request_w = 0.0f;
    d->pedal1_pct      = 0.0f;
    d->pedal2_pct      = 0.0f;
    d->wheel_speed_rpm = 0;
    d->last_bms_rx_tick = 0;
    d->last_vcu_rx_tick = 0;
    d->bms_data_valid   = false;
    d->vcu_data_valid   = false;
    d->requested_map    = 1;
    d->dash_state       = 0;
}

void dash_data_parse(dash_data_t *d, uint32_t id, uint8_t dlc, const uint8_t *data)
{
    if (dlc < 8) return;
    uint32_t now = HAL_GetTick();

    switch (id) {
    case MOCK_BMS_STATUS_FRAME_ID: {
        struct mock_bms_status_t msg;
        mock_bms_status_unpack(&msg, data, dlc);
        d->bms_state     = msg.bms_state;
        d->air_state     = msg.air_state;
        d->soc_pct       = msg.soc * 0.1f;
        d->power_limit_w = (float)msg.power_limit;
        d->pack_temp_c   = (float)msg.pack_temp - 40.0f;
        d->bms_faults    = msg.bms_faults;
        d->last_bms_rx_tick = now;
        d->bms_data_valid   = true;
        break;
    }

    case MOCK_BMS_MEASUREMENTS_FRAME_ID: {
        struct mock_bms_measurements_t msg;
        mock_bms_measurements_unpack(&msg, data, dlc);
        d->pack_voltage_v = msg.pack_voltage * 0.1f;
        d->pack_current_a = msg.pack_current * 0.1f;
        d->pack_power_w   = (float)msg.pack_power;
        d->last_bms_rx_tick = now;
        d->bms_data_valid   = true;
        break;
    }

    case MOCK_VCU_STATUS_FRAME_ID: {
        struct mock_vcu_status_t msg;
        mock_vcu_status_unpack(&msg, data, dlc);
        d->vcu_state       = msg.vcu_state;
        d->map_mode        = msg.map_mode;
        d->vcu_faults      = msg.vcu_faults;
        d->gas_request_pct = msg.gas_request * 0.1f;
        d->power_request_w = (float)msg.power_request;
        d->last_vcu_rx_tick = now;
        d->vcu_data_valid   = true;
        break;
    }

    case MOCK_VCU_SENSORS_FRAME_ID: {
        struct mock_vcu_sensors_t msg;
        mock_vcu_sensors_unpack(&msg, data, dlc);
        d->pedal1_pct      = msg.pedal1_pct * 0.1f;
        d->pedal2_pct      = msg.pedal2_pct * 0.1f;
        d->wheel_speed_rpm = msg.wheel_speed;
        d->last_vcu_rx_tick = now;
        d->vcu_data_valid   = true;
        break;
    }

    default:
        break;
    }
}

void dash_data_send_status(const dash_data_t *d)
{
    struct mock_dash_status_t msg;
    msg.requested_map = d->requested_map;
    msg.dash_state    = d->dash_state;

    uint8_t tx[8];
    mock_dash_status_pack(tx, &msg, 8);
    mcp2515_send_frame(MOCK_DASH_STATUS_FRAME_ID, 8, tx);
}

bool dash_data_bms_timeout(const dash_data_t *d, uint32_t timeout_ms)
{
    if (!d->bms_data_valid) return false;
    return (HAL_GetTick() - d->last_bms_rx_tick) > timeout_ms;
}

bool dash_data_vcu_timeout(const dash_data_t *d, uint32_t timeout_ms)
{
    if (!d->vcu_data_valid) return false;
    return (HAL_GetTick() - d->last_vcu_rx_tick) > timeout_ms;
}
