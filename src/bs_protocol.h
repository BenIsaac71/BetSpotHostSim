#ifndef _BS_PROTOCOL_H
#define _BS_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include <cmsis_compiler.h>

#ifdef __cplusplus
extern "C" {
#endif

// *****************************************************************************
#define MAX_BET_SPOTS 3
#define MAX_RGB_COLORS 5

// *****************************************************************************
typedef enum
{
    BS_OP_SET_TEST = 0x00,
    BS_OP_RESET_ADDRESS,
    BS_OP_RESET_REGISTRY = BS_OP_RESET_ADDRESS,
    BS_OP_SET_ADDRESS,

    BS_OP_SET_SENSOR_PARAMETERS,
    BS_OP_SET_SENSOR_MODE,
    BS_OP_SET_LED_COLORS,

    BS_OP_SET_ENTER_APP,
    BS_OP_SET_ENTER_BOOTLOADER,

    BS_OP_GET_REGISTRY = 0x81,

    BS_OP_GET_SENSOR_VALUES,
    BS_OP_GET_SENSOR_STATE,

    BS_OP_GET_BOOT_LOADER_STATUS,

    BS_OP_ANY = 0xFE,
    BS_OP_ERROR = 0xFF,
} BS_OP_t;
// *****************************************************************************
typedef enum
{
    BSC_ERROR_NONE = 0,
    BSC_ERROR_TIMEOUT,
    BSC_ERROR_INVALID_PARAMETER,
    BSC_ERROR_INVALID_OPERATION,
    BSC_ERROR_INVALID_ADDRESS,
    BSC_ERROR_INVALID_STATE,
    USART_ERROR_BUSY,
} BS_ERROR_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t bytes[12];
} bs_serial_number_t;


// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t addr;
    bs_serial_number_t serial_number; // Serial number of the bet spot
} bs_set_address_t;


// *****************************************************************************
typedef enum
{
    BSC_SENSOR_STATE_NONE,      //no presence
    BSC_SENSOR_STATE_IMMEDIATE, //immediate mode
    BSC_SENSOR_STATE_HAND,      //hand detected
    BSC_SENSOR_STATE_CHIP,      //chip detected
} bs_sensor_state_t;

// *****************************************************************************
typedef enum
{
    BSC_SENSOR_MODE_IMMEDIATE, // Sensor mode: immediate
    BSC_SENSOR_MODE_HAND,      // Sensor mode: hand
    BSC_SENSOR_MODE_CHIP,      // Sensor mode: chip
    BSC_SENSOR_MODE_MAX        // Maximum sensor mode value
} bs_sensor_mode_t;

// *****************************************************************************
typedef __PACKED_UNION
{
    uint8_t addr;
    struct
    {
        uint8_t id: 4;
        uint8_t port: 4;
    } location;
} bs_address_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
} color_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t count;
} bs_test_message_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    bs_address_t address;
    uint8_t led_count;
    uint8_t hw_version;
    uint8_t fw_version;
    bs_serial_number_t serial_number;
} bs_get_registry_t;

typedef bs_get_registry_t  bs_registry_entry_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint16_t conf1;
    uint16_t conf2;
    uint16_t conf3;
    uint16_t thdl;
    uint16_t thdh;
    uint16_t canc;
    uint16_t conf4;
} sensor_parameters_t;

typedef __PACKED_STRUCT
{
    bs_sensor_mode_t mode;
    sensor_parameters_t parameters;
} bs_set_sensor_mode_parameter_t;

typedef __PACKED_STRUCT
{
    uint8_t index;
    bs_set_sensor_mode_parameter_t sensor;
} bs_set_sensor_parameters_t;

typedef __PACKED_STRUCT
{
    uint16_t data;
    uint16_t int_flag;
    uint16_t id;
    uint16_t ac_data;
} sensor_values_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t index;
    sensor_values_t values;
} bs_get_get_sensor_values_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t index;
    bs_sensor_mode_t mode;
} bs_set_sensor_mode_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t index;
    bs_sensor_state_t state;
} bs_get_sensor_state_t;


// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t index;
    uint8_t color_count;
} bs_set_led_colors_header_t;

typedef __PACKED_STRUCT
{
    bs_set_led_colors_header_t header;
    color_t color[MAX_RGB_COLORS];
} bs_set_led_colors_t;


// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint32_t number_of_times;
} bs_set_test_message_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    uint8_t index;
    BS_OP_t command;
    BS_ERROR_t error; // Error code for the operation
} bs_get_error_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    BS_OP_t command;
    uint8_t count;  //count of zero indicates all devices in the registry
    __PACKED_UNION
    {
        uint8_t block[sizeof(bs_set_led_colors_t) * MAX_BET_SPOTS]; // Block of data for the set operation
        bs_set_sensor_parameters_t sensor_parameter[MAX_BET_SPOTS];
        bs_set_sensor_mode_t sensor_mode[MAX_BET_SPOTS];
        bs_set_led_colors_t led_colors[MAX_BET_SPOTS];
        bs_set_test_message_t test_message;
    } set;
} bs_multicast_set_messages_t;

// *****************************************************************************
typedef __PACKED_STRUCT
{
    BS_OP_t command;
    uint8_t count;
    __PACKED_UNION
    {
        bs_get_registry_t registry[MAX_BET_SPOTS];
        bs_get_get_sensor_values_t sensor_values[MAX_BET_SPOTS];
        bs_get_sensor_state_t sensor_state[MAX_BET_SPOTS];
        bs_get_error_t error;
    } get;
} bs_multicast_get_messages_t;


// *****************************************************************************
/*
For DATA_LEN = 4:
┌─────┬──────────┬─────────┬───────────┬────┬───────────────────┬───────────┬─────────────┐
│ STX │ data_len │ to_addr │ from_addr │ op │ data[0..3]        │ CRC (32b) │ unused space│
│  1  │    4     │   addr  │   addr    │ op │ FF,00,FF,00       │ XXXXXXXX  │   .....     │
└─────┴──────────┴─────────┴───────────┴────┴───────────────────┴───────────┴─────────────┘
│<─────────────────── CRC covers this area ────────────────────>│
│        (5 header + 4 data = 9 bytes)                          │  CRC here │
*/

// *****************************************************************************
#define BS_MESSAGE_STX 0x01
#define MASTER_ADDRESS 0xFF
#define GLOBAL_ADDRESS 0x00
#define MAX_DATA_SIZE 0xFF
#define SLAVE_ADDRESS 0x01

typedef __PACKED_STRUCT
{
    uint8_t stx;
    uint8_t data_len;
    uint8_t to_addr;
    uint8_t from_addr;
    BS_OP_t op;
    uint8_t data[MAX_DATA_SIZE];
    uint32_t crc;
}
bs_msg_buf_t;

// *****************************************************************************
#define BS_MESSAGE_META_SIZE (sizeof(bs_msg_buf_t) - MAX_DATA_SIZE)// stx, data_len, to_addr, from_addr, op, crc
#define BS_MESSAGE_LEN(data_len) (BS_MESSAGE_META_SIZE + data_len) // stx, data_len, to_adddr, from_addr, op, data[len], crc
#define BS_MESSAGE_CRC_LEN(data_len) (BS_MESSAGE_META_SIZE + data_len - sizeof(uint32_t)) // stx, data_len, to_adddr, from_addr, op, data[len]

// *****************************************************************************
#ifdef __cplusplus
}
#endif

#endif //_BS_PROTOCOL_H

