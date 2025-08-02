#ifndef _SLAVE_H
#define _SLAVE_H

#include "app.h"

#ifdef __cplusplus
extern "C" {
#endif

// *****************************************************************************
typedef enum
{
    SLAVE_STATE_INIT = 0,
    SLAVE_STATE_WAITING_FOR_MESSAGE,
    SLAVE_STATE_TRANSMITTING_RESPONSE,
} SLAVE_STATES;

typedef struct
{
    bs_registry_entry_t registry; // Pointer to the registry entry
} bs_object_t;

// *****************************************************************************
typedef struct
{
    TaskHandle_t xTaskHandle;

    bs_uart_t *p_bs_uart; // pointer to the BSC USART object
    SLAVE_STATES state;

    bool *p_check_in;    //simulate SPOT_CHECK_IN pull up input from previous bet spot
    bool check_out;      // simulate SPOT_CHECK_OUT output to next bet spot

    uint8_t test_count;

    bs_registry_entry_t registry; // Pointer to the registry entry
    color_t colors[MAX_RGB_COLORS]; // RGB colors for the LEDs
    bs_sensor_state_t sensor_state; // Sensor state for the bet spot
    bs_sensor_mode_t sensor_mode; // Sensor mode for the bet spot
    sensor_parameters_t sensor_parameters[3]; // Sensor parameters for the bet spot immediate, hand, chip modes
    sensor_values_t sensor_values; // Sensor values for the bet spot

} slave_t;

// *****************************************************************************
void SLAVE_Tasks(void *argument);
slave_t *SlaveObjectGet(int index);

#ifdef __cplusplus
}
#endif

#endif /* _SLAVE_H */

