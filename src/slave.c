#include "slave.h"

// *****************************************************************************
static bool firstSpotIn = true; // Simulate SPOT_CHECK_IN pull up input to first position bet spot

// *****************************************************************************
static slave_t slave_objs[NUMBER_OF_SLAVES] =
{
    {
        .registry =
        {
            .address = 
            {
                .location = 
                {
                    .port = 0, .id = 1
                }
            },
            .led_count = 3,
            .hw_version = 1,
            .fw_version = 1,
            .serial_number.bytes = {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C},
        },
        .sensor_values = {.data = 0x11, .int_flag = 0x12, .id = 0x13, .ac_data = 0x14},
        .sensor_state = BSC_SENSOR_STATE_HAND,
        .p_check_in = &firstSpotIn, // Simulate SPOT_CHECK_IN pull up input from previous bet spot
    },
    {
        .registry =
        {
            .address = 
            {
                .location = 
                {
                    .port = 0, .id = 2
                }
            },
            .led_count = 3,
            .hw_version = 1,
            .fw_version = 1,
            .serial_number.bytes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C},
        },
        .sensor_values = {.data = 0x21, .int_flag = 0x22, .id = 0x23, .ac_data = 0x24},
        .sensor_state = BSC_SENSOR_STATE_HAND,
        .p_check_in = &slave_objs[0].check_out, // Simulate SPOT_CHECK_IN pull up input from previous bet spot
    },

};

// *****************************************************************************
slave_t *SlaveObjectGet(int index)
{
    assert(index >= 0 && index < NUMBER_OF_SLAVES);
    return &slave_objs[index];
}

// *****************************************************************************
static void Reset_Address(slave_t *p_slave_obj)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_registry_entry_t *p_registry = &p_slave_obj->registry;

    p_bs_uart->addr = 0;
    p_registry->address.addr = 0;
    p_slave_obj->check_out = false;
}

// *****************************************************************************
static void Set_Address(slave_t *p_slave_obj, bs_msg_buf_t *p_msg)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;

    bs_set_address_t *msg_set_address = (bs_set_address_t *)p_msg->data;
    bs_registry_entry_t *registry = &p_slave_obj->registry;
    if (memcmp(msg_set_address->serial_number.bytes, registry->serial_number.bytes, sizeof(bs_serial_number_t)) == 0)
    {
        p_slave_obj->registry.address.addr = msg_set_address->addr;
        p_bs_uart->addr = msg_set_address->addr;
        BS_UART_BuildMessage(p_rsp, BS_OP_SET_ADDRESS, MASTER_ADDRESS, p_bs_uart->addr, NULL, 0);
        BS_UART_SendMessage(p_bs_uart);
        p_slave_obj->check_out = true; // Set the check out status to true
    }
}

// *****************************************************************************
static void Set_Sensor_Parameters(slave_t *p_slave_obj, bs_msg_buf_t *p_msg)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;

    bs_set_sensor_mode_parameter_t *p_set_params = (bs_set_sensor_mode_parameter_t *)p_msg->data;
    bs_sensor_mode_t mode = p_set_params->mode;
    if (mode < BSC_SENSOR_MODE_MAX)
    {
        p_slave_obj->sensor_parameters[mode] = p_set_params->parameters;
        BS_UART_BuildMessage(p_rsp, BS_OP_SET_SENSOR_PARAMETERS, MASTER_ADDRESS, my_addr, NULL, 0);
        BS_UART_SendMessage(p_bs_uart);
    }
}

// *****************************************************************************
static void Set_Sensor_Mode(slave_t *p_slave_obj, bs_msg_buf_t *p_msg)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;

    bs_sensor_mode_t *p_mode = (bs_sensor_mode_t *)p_msg->data;
    bs_sensor_mode_t mode = *p_mode;
    if (mode < BSC_SENSOR_MODE_MAX)
    {
        p_slave_obj->sensor_mode = mode;
        BS_UART_BuildMessage(p_rsp, BS_OP_SET_SENSOR_MODE, MASTER_ADDRESS, my_addr, NULL, 0);
        BS_UART_SendMessage(p_bs_uart);
    }
}

// *****************************************************************************
static void Set_LED_Colors(slave_t *p_slave_obj, bs_msg_buf_t *p_msg)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;

    if (p_msg->data_len < sizeof(color_t))
    {
        printu("Error: Invalid LED color data length %d\n", p_msg->data_len);
        return;
    }

    color_t *p_color = (color_t *)p_msg->data;

    // Set the same color for each LED
    for (int i = 0; i < p_slave_obj->registry.led_count; i++)
    {
        p_slave_obj->colors[i] = *p_color;
    }

    BS_UART_BuildMessage(p_rsp, BS_OP_SET_LED_COLORS, MASTER_ADDRESS, my_addr, NULL, 0);
    BS_UART_SendMessage(p_bs_uart);
}

// *****************************************************************************
static void Get_Registry(slave_t *p_slave_obj, bs_msg_buf_t *p_msg)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;
    uint8_t req_addr = p_msg->to_addr;

    if (req_addr == GLOBAL_ADDRESS)
    {
        if ((my_addr != GLOBAL_ADDRESS) || (*p_slave_obj->p_check_in == false))
        {
            return;
        }
        int delay_ms = rand() % 50;
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
    else if (req_addr != my_addr)
    {
        return;
    }
    BS_UART_BuildMessage(p_rsp,
                         BS_OP_GET_REGISTRY,
                         MASTER_ADDRESS,
                         my_addr,
                         (uint8_t *)&p_slave_obj->registry,
                         sizeof(bs_registry_entry_t));
    BS_UART_SendMessage(p_bs_uart);
}

// *****************************************************************************
static void Get_Sensor_Values(slave_t *p_slave_obj)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;

    BS_UART_BuildMessage(p_rsp, BS_OP_GET_SENSOR_VALUES, MASTER_ADDRESS, my_addr, (uint8_t *)&p_slave_obj->sensor_values, sizeof(sensor_values_t));
    BS_UART_SendMessage(p_bs_uart);
}

// *****************************************************************************
static void Get_Sensor_State(slave_t *p_slave_obj)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;

    BS_UART_BuildMessage(p_rsp, BS_OP_GET_SENSOR_STATE, MASTER_ADDRESS, my_addr, (uint8_t *)&p_slave_obj->sensor_state, sizeof(bs_sensor_state_t));
    BS_UART_SendMessage(p_bs_uart);
}

// *****************************************************************************
static void Set_Test(slave_t *p_slave_obj, bs_msg_buf_t *p_msg)
{
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;
    bs_msg_buf_t *p_rsp = p_bs_uart->p_msg_buf;
    uint8_t my_addr = p_slave_obj->registry.address.addr;

    bs_test_message_t test_rsp = { .count = ((bs_test_message_t *)p_msg->data)->count + 1 }; // Set response count with high bit set
    BS_UART_BuildMessage(p_rsp, BS_OP_SET_TEST, MASTER_ADDRESS, my_addr, (uint8_t *)&test_rsp, sizeof(test_rsp));
    BS_UART_SendMessage(p_bs_uart);
}

// *****************************************************************************
static void Block_Read(slave_t *p_slave_obj)
{
    bs_msg_buf_t *p_msg;
    bs_uart_t *p_bs_uart = p_slave_obj->p_bs_uart;

    // Slave receives messages from master
    if (BS_UART_WaitRxPacket(p_bs_uart, &p_msg, BS_OP_ANY, 100))
    {
        TP4_Set();

        BS_UART_PrintMessage(p_msg);

        uint8_t req_addr = p_msg->to_addr;
        BS_OP_t op = p_msg->op;

        if (req_addr == GLOBAL_ADDRESS)
        {
            switch (op)
            {
            case BS_OP_RESET_ADDRESS:
                Reset_Address(p_slave_obj);
                break;
            case BS_OP_SET_ADDRESS:
                Set_Address(p_slave_obj, p_msg);
                break;
            case BS_OP_GET_REGISTRY:
                Get_Registry(p_slave_obj, p_msg);
                break;
            default:
                printu("  Unknown operation received: %d\n", op);
                break;
            }
        }
        else
        {
            switch (op)
            {
            case BS_OP_SET_TEST:
                Set_Test(p_slave_obj, p_msg);
                break;
            case BS_OP_RESET_ADDRESS:
                Reset_Address(p_slave_obj);
                break;
            case BS_OP_SET_ADDRESS:
                Set_Address(p_slave_obj, p_msg);
                break;
            case BS_OP_SET_SENSOR_PARAMETERS:
                Set_Sensor_Parameters(p_slave_obj, p_msg);
                break;
            case BS_OP_SET_SENSOR_MODE:
                Set_Sensor_Mode(p_slave_obj, p_msg);
                break;
            case BS_OP_SET_LED_COLORS:
                Set_LED_Colors(p_slave_obj, p_msg);
                break;
            case BS_OP_GET_REGISTRY:
                Get_Registry(p_slave_obj, p_msg);
                break;
            case BS_OP_GET_SENSOR_VALUES:
                Get_Sensor_Values(p_slave_obj);
                break;
            case BS_OP_GET_SENSOR_STATE:
                Get_Sensor_State(p_slave_obj);
                break;
            default:
                printu("  Unknown operation received: %d\n", op);
                break;
            }
        }
        BS_UART_AdvanceRxPacket(p_bs_uart);
        TP4_Clear();

    }
}

// *****************************************************************************
void SLAVE_Tasks(void *argument)
{
    int slave_index = (int)argument;
    slave_t *p_slave_obj = SlaveObjectGet(slave_index);
    p_slave_obj->p_bs_uart = BS_UART_GetObject(SLAVE_SERCOM_ID_START + slave_index);
    while (true)
    {
        switch (p_slave_obj->state)
        {
        case SLAVE_STATE_INIT:
            p_slave_obj->state = SLAVE_STATE_WAITING_FOR_MESSAGE;
            break;
        case SLAVE_STATE_WAITING_FOR_MESSAGE:
            Block_Read(p_slave_obj);
            break;
        case SLAVE_STATE_TRANSMITTING_RESPONSE:
            break;
        default:
            break;
        }
    }
}
