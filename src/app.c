#include "app.h"
#include "bs_protocol.h"
#include "bs_uarts.h"
#include "definitions.h"

// *****************************************************************************
APP_DATA appData;

QueueHandle_t master_message_queueHandle;
QueueHandle_t master_response_queueHandle;

// *****************************************************************************
void cmd_com_test(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // Parse the first argument (count)
    const char *arg1 = argv[0];
    int count = (arg1 != NULL) ? atoi(arg1) : 1;

    bs_multicast_set_messages_t msg = {
        .command = BS_OP_SET_TEST,
        .count = 1,
        .set.test_message = {.number_of_times = count}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_reset_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg = {
        .command = BS_OP_RESET_REGISTRY,
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_sensor_parameters(SYS_CMD_DEVICE_NODE *pCmdIO, int argc,
                               char **argv)
{
    bs_multicast_set_messages_t msg = {
        .command = BS_OP_SET_SENSOR_PARAMETERS,
        .count = 1,
        .set.sensor_parameter = {{.index = 0,
                                  .sensor = {.mode = BSC_SENSOR_MODE_HAND,
                                             .parameters = {.conf1 = 0x08,
                                                            .conf2 = 0x09,
                                                            .conf3 = 0x0A,
                                                            .thdl = 0x0B,
                                                            .thdh = 0x0C,
                                                            .canc = 0x0D,
                                                            .conf4 = 0x0E}}}}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_sensor_mode(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg = {
        .command = BS_OP_SET_SENSOR_MODE,
        .count = 1,
        .set.sensor_mode = {{.index = 0, .mode = BSC_SENSOR_MODE_CHIP}}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_led_colors(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg = {
        .command = BS_OP_SET_LED_COLORS,
        .count = 1,
        .set.led_colors = {{.index = 0, .color = {0x00, 0x00, 0xFF}}}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_get_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg = {
        .command = BS_OP_GET_REGISTRY,
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_get_sensor_values(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg = {
        .command = BS_OP_GET_SENSOR_VALUES,
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_get_sensor_state(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg = {
        .command = BS_OP_GET_SENSOR_STATE,
    };
    // Send the get sensor state message to the master task
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}
// *****************************************************************************
static const SYS_CMD_DESCRIPTOR comm_cmds[] = {
    {"ctst", cmd_com_test, ": Comm test command      "},
    {"sreg", cmd_set_reset_registry, ": Reset bet spot registry"},
    {"spar", cmd_set_sensor_parameters, ": Set sensor parameters  "},
    {"smod", cmd_set_sensor_mode, ": Set sensor mode        "},
    {"sled", cmd_set_led_colors, ": Set leds color         "},
    {"greg", cmd_get_registry, ": Get bet spot registry  "},
    {"gval", cmd_get_sensor_values, ": Get sensor values      "},
    {"gsta", cmd_get_sensor_state, ": Get sensor state       "},
};

// *****************************************************************************
static void APP_State_Service_Tasks(void)
{
    bs_multicast_get_messages_t rsp;

    // Wait for the master task to respond (timeout 100ms)
    if (xQueueReceive(master_response_queueHandle, &rsp, 0) == pdPASS)
    {
        switch (rsp.command)
        {
        case BS_OP_GET_REGISTRY:
            printu("Get Bet Spot Registry for %d bet spots:\n", rsp.count);
            for (int i = 0; i < rsp.count; i++)
            {
                bs_get_registry_t *registry = &rsp.get.registry[i];
                printu(" Address: %d.%d, LED Count: %d, HW "
                       "Version: %02X, "
                       "Serial Number: ",
                       registry->address.location.port,
                       registry->address.location.id, registry->led_count,
                       registry->hw_version);
                print_hex_data(registry->serial_number.bytes,
                               sizeof(registry->serial_number));
            }
            break;
        case BS_OP_GET_SENSOR_VALUES:
            printu("Get Sensor Values for %d bet spots:\n", rsp.count);
            for (int i = 0; i < rsp.count; i++)
            {
                bs_get_get_sensor_values_t *sensor_values =
                    &rsp.get.sensor_values[i];
                printu(" Index: %d, Data: %04X, Int Flag: "
                       "%04X, ID: %04X, AC "
                       "Data: %04X\n",
                       sensor_values->index, sensor_values->values.data,
                       sensor_values->values.int_flag, sensor_values->values.id,
                       sensor_values->values.ac_data);
            }
            break;
        case BS_OP_GET_SENSOR_STATE:
            printu("Get Sensor States for %d bet spots:\n", rsp.count);
            for (int i = 0; i < rsp.count; i++)
            {
                bs_get_sensor_state_t *sensor_state = &rsp.get.sensor_state[i];
                printu(" Index: %d, State: %d\n", sensor_state->index,
                       sensor_state->state);
            }
            break;
        case BS_OP_ERROR:
            printu("ERROR - Command: %s, Index: %d, Error: "
                   "%s\n",
                   bs_op_to_string(rsp.get.error.command), rsp.get.error.index,
                   bs_error_to_string(rsp.get.error.error));
            break;
        default:
            printu("Unknown command response: %d\n", rsp.command);
            break;
        }
    }
}

// *****************************************************************************
void APP_Initialize(void)
{
    TC0_TimerStart();
    SYS_CMD_ADDGRP(comm_cmds, sizeof(comm_cmds) / sizeof(SYS_CMD_DESCRIPTOR),
                   "bsc", ": Bet Spot Controller protocol commands");

    BS_USART_Initialize();

    appData.state = APP_STATE_INIT;
}

// *****************************************************************************
static void APP_State_Service_Tasks_Test(void)
{
    static uint8_t test_count = 0;

    bs_msg_buf_t *p_msg; // Pointer instead of copy
    bs_uart_t *p_bs_uart_master = BS_UART_GetObject(BS_UART_USART1_ID);

    printu("M->S\n");
    for (int i = SLAVE_ADDRESS; i <= SLAVE_ADDRESS + 1; i++)
    {
        bs_test_message_t test_msg = {.count = test_count};
        BS_UART_BuildMessage(p_bs_uart_master->p_msg_buf, BS_OP_SET_TEST, i & 3,
                             MASTER_ADDRESS, (uint8_t *)&test_msg,
                             sizeof(test_msg));
        BS_UART_SendMessage(p_bs_uart_master);
        // Wait for transmission complete
        BS_UART_BlockWriteComplete(p_bs_uart_master);

        bs_uart_t *p_bs_uart_slave = BS_UART_GetObject(i);

        // Slave receives messages from master
        if (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 10) ==
            pdPASS)
        {
            BS_UART_PrintMessage(p_msg);
            bs_test_message_t test_rsp = {
                .count = ((bs_test_message_t *)p_msg->data)->count | 0x80};
            // Set response count with high bitset
            BS_UART_BuildMessage(p_bs_uart_slave->p_msg_buf, BS_OP_SET_TEST,
                                 MASTER_ADDRESS, SLAVE_ADDRESS,
                                 (uint8_t *)&test_rsp, sizeof(test_rsp));
            // Send response back to sender
            BS_UART_SendMessage(p_bs_uart_slave);

            // Advance the FIFO tail pointer
            BS_UART_AdvanceRxPacket(p_bs_uart_slave);
        }

        printu("S->M\n");
        // Master receives messages from slave
        if (BS_UART_PeekRxPacket(p_bs_uart_master, &p_msg, BS_OP_SET_TEST,
                                 10) == pdPASS)
        {
            BS_UART_PrintMessage(p_msg);
            // Advance the FIFO tail pointer
            BS_UART_AdvanceRxPacket(p_bs_uart_master);
        }
    }
    test_count++; // Increment the test count for the next iteration
    printu("\n");

    vTaskDelay(10);
}

// *****************************************************************************
void APP_Tasks(void)
{
    switch (appData.state)
    {
    case APP_STATE_INIT:
        // Choose which state you want to go to
        appData.state = APP_STATE_SERVICE_TASKS_TEST; // For testing
        break;
    case APP_STATE_SERVICE_TASKS:
        APP_State_Service_Tasks();
        break;
    case APP_STATE_SERVICE_TASKS_TEST:
        APP_State_Service_Tasks_Test();
        break;
    default:
        break;
    }
}
