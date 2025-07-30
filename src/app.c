#include "app.h"
#include "bs_protocol.h"
#include "bs_uarts.h"
#include "definitions.h"
#include "osal/osal_freertos.h"
#include "port/plib_port.h"

// *****************************************************************************
APP_DATA appData;

QueueHandle_t master_message_queueHandle;
QueueHandle_t master_response_queueHandle;

// *****************************************************************************
void cmd_com_test(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // Parse the first argument (count)
    const char *arg1 = argv[0];
    int count = (argc > 1) ? atoi(arg1) : 1;

    bs_multicast_set_messages_t msg =
        {
            .command = BS_OP_SET_TEST,
            .count = 1,
            .set.test_message = {.number_of_times = count}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_set_reset_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
        {
            .command = BS_OP_RESET_REGISTRY,
        };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_set_sensor_parameters(SYS_CMD_DEVICE_NODE *pCmdIO, int argc,
                               char **argv)
{
    bs_multicast_set_messages_t msg =
        {
            .command = BS_OP_SET_SENSOR_PARAMETERS,
            .count = 1,
            .set.sensor_parameter = {{.index = 0,
                                      .sensor = {
                                          .mode = BSC_SENSOR_MODE_HAND,
                                          .parameters = {
                                              .conf1 = 0x08,
                                              .conf2 = 0x09,
                                              .conf3 = 0x0A,
                                              .thdl = 0x0B,
                                              .thdh = 0x0C,
                                              .canc = 0x0D,
                                              .conf4 = 0x0E}}}}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_set_sensor_mode(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
        {
            .command = BS_OP_SET_SENSOR_MODE,
            .count = 1,
            .set.sensor_mode = {{.index = 0, .mode = BSC_SENSOR_MODE_CHIP}}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_set_led_colors(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
        {
            .command = BS_OP_SET_LED_COLORS,
            .count = 1,
            .set.led_colors = {{.index = 0, .color = {0x00, 0x00, 0xFF}}}};
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_get_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg =
        {
            .command = BS_OP_GET_REGISTRY,
        };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_get_sensor_values(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg =
        {
            .command = BS_OP_GET_SENSOR_VALUES,
        };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_get_sensor_state(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg =
        {
            .command = BS_OP_GET_SENSOR_STATE,
        };
    // Send the get sensor state message to the master task
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
void cmd_test_a(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // This command is used to test the A state
    appData.state = APP_STATE_TEST_A;
}

// *****************************************************************************
void cmd_test_b(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // This command is used to test the B state
    appData.state = APP_STATE_TEST_B;
}

// *****************************************************************************
void cmd_idle(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // This command does nothing and is used to keep the application in idle state
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
static const SYS_CMD_DESCRIPTOR comm_cmds[] =
    {
        {"ctst", cmd_com_test, ": Comm test command      "},
        {"sreg", cmd_set_reset_registry, ": Reset bet spot registry"},
        {"spar", cmd_set_sensor_parameters, ": Set sensor parameters  "},
        {"smod", cmd_set_sensor_mode, ": Set sensor mode        "},
        {"sled", cmd_set_led_colors, ": Set leds color         "},
        {"greg", cmd_get_registry, ": Get bet spot registry  "},
        {"gval", cmd_get_sensor_values, ": Get sensor values      "},
        {"gsta", cmd_get_sensor_state, ": Get sensor state       "},
        {"tsta", cmd_test_a, ": Test A                 "},
        {"tstb", cmd_test_b, ": Test B                 "},
        {"idle", cmd_idle, ": Idle test looping      "}
    };

// *****************************************************************************
static void APP_State_Service_Tasks(void)
{
    bs_multicast_get_messages_t rsp;

    // Wait for the master task to respond (timeout 100ms)
    if (xQueueReceive(master_response_queueHandle, &rsp, 1) == pdPASS)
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
    SYS_CMD_ADDGRP(comm_cmds, sizeof(comm_cmds) / sizeof(SYS_CMD_DESCRIPTOR),
                   "bsc", ": Bet Spot Controller protocol commands");

    master_message_queueHandle = xQueueCreate(10, sizeof(bs_multicast_set_messages_t));
    master_response_queueHandle = xQueueCreate(10, sizeof(bs_multicast_get_messages_t));

    BS_USART_Initialize();

    appData.state = APP_STATE_INIT;
}

// *****************************************************************************
static void APP_State_Service_Tasks_TestA(void)
{
    static uint8_t test_count = 0;

    bs_msg_buf_t *p_msg;
    bs_uart_t *p_bs_uart_master = BS_UART_GetObject(BS_UART_USART1_ID);

    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        printu("M->S%d\n", i);

        bs_test_message_t test_msg = {.count = test_count};
        BS_UART_BuildMessage(p_bs_uart_master->p_msg_buf, BS_OP_SET_TEST, SLAVE_ADDRESS + i, MASTER_ADDRESS, (uint8_t *)&test_msg, sizeof(test_msg));
        BS_UART_SendMessage(p_bs_uart_master);

        BS_UART_BlockWriteComplete(p_bs_uart_master);

        bs_uart_t *p_bs_uart_slave = BS_UART_GetObject(i + 1);

        // Slave receives messages from master
        if (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 100) == pdPASS)
        {
            BS_UART_PrintMessage(p_msg);
            bs_test_message_t test_rsp =
                {
                    .count = ((bs_test_message_t *)p_msg->data)->count |
                             p_bs_uart_slave->addr};
            // Advance the FIFO tail pointer
            BS_UART_AdvanceRxPacket(p_bs_uart_slave);

            // Set response
            BS_UART_BuildMessage(p_bs_uart_slave->p_msg_buf, BS_OP_SET_TEST, MASTER_ADDRESS, p_bs_uart_slave->addr, (uint8_t *)&test_rsp, sizeof(test_rsp));
            // Send response back to sender
            BS_UART_SendMessage(p_bs_uart_slave);
            BS_UART_BlockWriteComplete(p_bs_uart_slave);
        }
        else
        {
            printu("No message received from S%d\n", i);
        }

        printu("S%d->M\n", i);
        // Master receives messages from slave
        if (BS_UART_PeekRxPacket(p_bs_uart_master, &p_msg, BS_OP_SET_TEST, 100) == pdPASS)
        {
            BS_UART_PrintMessage(p_msg);
            // Advance the FIFO tail pointer
            BS_UART_AdvanceRxPacket(p_bs_uart_master);
        }
        else
        {
            printu("No message received from S%d\n", i);
        }
        printu("\n");
        vTaskDelay(100);
    }
    test_count = test_count + 0x10;
    printu("\n\n");
    vTaskDelay(100);
}

// *****************************************************************************
static void APP_State_Service_Tasks_TestB(void)
{
    static uint8_t test_count = 0;

    bs_msg_buf_t *p_msg;
    bs_uart_t *p_bs_uart_master = BS_UART_GetObject(BS_UART_USART1_ID);

    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        printu("M->S%d\n", i);

        bs_uart_t *p_bs_uart_slave = BS_UART_GetObject(SLAVE_ADDRESS + i);

        TP4_Set();
        // empty fifo test
        //while (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 10) == pdPASS)
            ;
        TP4_Clear();

        for (int j = 0; j < 6; j++)
        {
            bs_test_message_t test_msg = {.count = test_count + j};
            BS_UART_BuildMessage(p_bs_uart_master->p_msg_buf, BS_OP_SET_TEST, SLAVE_ADDRESS + i, MASTER_ADDRESS, (uint8_t *)&test_msg, sizeof(test_msg));
            BS_UART_SendMessage(p_bs_uart_master);
            BS_UART_BlockWriteComplete(p_bs_uart_master);
            //vTaskDelay(2);
        }

        TP4_Set();
        // Slave receives messages from master
        while (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 1) == pdPASS)
        {
            BS_UART_PrintMessage(p_msg);
            // Advance the FIFO tail pointer
            BS_UART_AdvanceRxPacket(p_bs_uart_slave);
            //vTaskDelay(2);
        }
        TP4_Clear();
        vTaskDelay(1);
        printu("\n");
    }
    test_count = test_count + 0x10;
    printu("\n\n");
    vTaskDelay(5);
}

// *****************************************************************************
void APP_Tasks(void)
{
    switch (appData.state)
    {
    case APP_STATE_INIT:
        vTaskDelay(2000); // Allow time for system initialization
        printu("Hello from APP_Tasks!\n");
        appData.state = APP_STATE_TEST_B; // For testing
        // appData.state = APP_STATE_SERVICE_TASKS;
        break;
    case APP_STATE_SERVICE_TASKS:
        APP_State_Service_Tasks();
        break;
    case APP_STATE_TEST_A:
        APP_State_Service_Tasks_TestA();
        break;
    case APP_STATE_TEST_B:
        APP_State_Service_Tasks_TestB();
        break;
    default:
        taskYIELD();
        break;
    }
}
