#include "app.h"
#include "sys_tasks.h"

// *****************************************************************************
static APP_DATA appData;
TaskHandle_t MasterTaskHandle;

extern QueueHandle_t master_message_queueHandle;
extern QueueHandle_t master_response_queueHandle;

static bs_multicast_set_messages_t msg;

// *****************************************************************************
static void cmd_set_service_tasks(bs_multicast_set_messages_t *p_msg)
{
    // Start the service tasks
    xQueueSend(master_message_queueHandle, p_msg, pdMS_TO_TICKS(100));
    vTaskResume(MasterTaskHandle); // Resumes the master task
    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        vTaskResume(SlaveObjectGet(i)->xTaskHandle); // Resumes the slave tasks
    }
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
static void cmd_com_test(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // Parse the first argument (count)
    int count = (argc > 1) ? atoi(argv[1]) : 1;

    msg.command = BS_OP_SET_TEST,
    msg.count = 1,
    msg.set.test_message.number_of_times = count;
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_set_reset_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_RESET_REGISTRY;
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_set_reset_all(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_RESET;
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_set_sensor_parameters(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_SET_SENSOR_PARAMETERS;
    msg.count = 1;
    msg.set.sensor_parameter[0] = (bs_set_sensor_parameters_t)
    {
        .index = 0,
        .sensor =
        {
            .mode = BSC_SENSOR_MODE_HAND,
            .parameters =
            {
                .conf1 = 0x08,
                .conf2 = 0x09,
                .conf3 = 0x0A,
                .thdl  = 0x0B,
                .thdh  = 0x0C,
                .canc  = 0x0D,
                .conf4 = 0x0E
            }
        }
    };
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_set_sensor_mode(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_SET_SENSOR_MODE;
    msg.count = 1;
    msg.set.sensor_mode[0] = (bs_set_sensor_mode_t)
    {
        .index = 0,
        .mode = BSC_SENSOR_MODE_CHIP
    };
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_set_led_colors(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_SET_LED_COLORS;
    msg.count = 1;
    msg.set.led_colors[0] = (bs_set_led_colors_t)
    {
        .header = { .index = 0, .color_count = 20 },
    };
    color_t *p_colors = msg.set.led_colors[0].color;

    // Example LED colors to set note testing equal/more/less than device count to same slave
    if (argc == 1)
    {

        for (int i = 0; i < 20; i++)
        {
            p_colors[i] = (color_t)
            {
                .r = 0x00, .g = 0x00, .b = 0x00
            };
        }
    }
    else if (argc == 2)
    {
        // 1 arg: 6-digit hex RGB for all 20 LEDs
        unsigned int rgb = (int)strtol(argv[1], NULL, 16);
        for (int i = 0; i < 20; i++)
        {
            p_colors[i] = (color_t)
            {
                .r = (rgb >> 16) & 0xFF,
                .g = (rgb >> 8) & 0xFF,
                .b = rgb & 0xFF
            };
        }
    }
    else if (argc == 3)
    {
        // 2 args: first 15 LEDs = first RGB, last 5 = second RGB
        unsigned int rgb;
        rgb = (int)strtol(argv[1], NULL, 16);
        for (int i = 0; i < 14; i++)
        {
            p_colors[i] = (color_t)
            {
                .r = (rgb >> 16) & 0xFF,
                .g = (rgb >> 8) & 0xFF,
                .b = rgb & 0xFF
            };
        }
        rgb = (int)strtol(argv[2], NULL, 16);
        for (int i = 14; i < 20; i++)
        {
            p_colors[i] = (color_t)
            {
                .r = (rgb >> 16) & 0xFF,
                .g = (rgb >> 8) & 0xFF,
                .b = rgb & 0xFF
            };
        }
    }
    else
    {
        printu("Usage: sled [RRGGBB] [RRGGBB]\n");
        return;
    }

    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_get_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_GET_REGISTRY,
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_get_sensor_values(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_GET_SENSOR_VALUES,
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_get_sensor_state(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    msg.command = BS_OP_GET_SENSOR_STATE,
    cmd_set_service_tasks(&msg);
}

// *****************************************************************************
static void cmd_test_a(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    vTaskSuspend(MasterTaskHandle); // Suspends the master task
    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        vTaskSuspend(SlaveObjectGet(i)->xTaskHandle); // Suspends the slave tasks
    }
    appData.state = APP_STATE_TEST_A;
}

// *****************************************************************************
static void cmd_test_b(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    vTaskSuspend(MasterTaskHandle); // Suspends the master task
    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        vTaskSuspend(SlaveObjectGet(i)->xTaskHandle); // Suspends the slave tasks
    }
    appData.state = APP_STATE_TEST_B;
}

// *****************************************************************************
static void cmd_idle(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    vTaskResume(MasterTaskHandle); // Resumes the master task
    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        vTaskResume(SlaveObjectGet(i)->xTaskHandle); // Resumes the slave tasks
    }
    appData.state = APP_STATE_SERVICE_TASKS;
}

// *****************************************************************************
static const SYS_CMD_DESCRIPTOR comm_cmds[] =
{
    {"ct", cmd_com_test,              ": Comm test command      "},
    {"sr", cmd_set_reset_registry,    ": Reset bet spot registry"},
    {"sx", cmd_set_reset_all,         ": Reset all bet spots    "},
    {"sp", cmd_set_sensor_parameters, ": Set sensor parameters  "},
    {"sm", cmd_set_sensor_mode,       ": Set sensor mode        "},
    {"sl", cmd_set_led_colors,        ": Set leds color         "},
    {"gr", cmd_get_registry,          ": Get bet spot registry  "},
    {"gv", cmd_get_sensor_values,     ": Get sensor values      "},
    {"gs", cmd_get_sensor_state,      ": Get sensor state       "},
    {"ta", cmd_test_a,                ": Test A                 "},
    {"tb", cmd_test_b,                ": Test B                 "},
    {"id", cmd_idle,                  ": Idle test looping      "}
};

// *****************************************************************************
static void APP_State_Service_Tasks(void)
{
    bs_multicast_get_messages_t rsp;

    // Wait for the master task to respond (timeout 100ms)
    if (xQueueReceive(master_response_queueHandle, &rsp, 100) == pdPASS)
    {
        switch (rsp.command)
        {
        case BS_OP_GET_REGISTRY:
            printu("Get Bet Spot Registry for %d bet spots:\n", rsp.count);
            for (int i = 0; i < rsp.count; i++)
            {
                bs_get_registry_t *registry = &rsp.get.registry[i];
                printu(" Address: %d.%d, LED Count: %d, "
                       "HW Version: %02X, "
                       "FW Version: %02X, "
                       "Serial Number: ",
                       registry->address.location.port,
                       registry->address.location.id, registry->led_count,
                       registry->hw_version, registry->fw_version);
                print_hex_data(registry->serial_number.bytes, sizeof(registry->serial_number));
            }
            break;
        case BS_OP_GET_SENSOR_VALUES:
            printu("Get Sensor Values for %d bet spots:\n", rsp.count);
            for (int i = 0; i < rsp.count; i++)
            {
                bs_get_get_sensor_values_t *sensor_values = &rsp.get.sensor_values[i];
                printu(" Index: %d, Data: %04X, Int Flag: %04X, ID: %04X, AC Data: %04X\n",
                       sensor_values->index,
                       sensor_values->values.data,
                       sensor_values->values.int_flag,
                       sensor_values->values.id,
                       sensor_values->values.ac_data);
            }
            break;
        case BS_OP_GET_SENSOR_STATE:
            printu("Get Sensor States for %d bet spots:\n", rsp.count);
            for (int i = 0; i < rsp.count; i++)
            {
                bs_get_sensor_state_t *sensor_state = &rsp.get.sensor_state[i];
                printu(" Index: %d, State: %d\n",
                       sensor_state->index,
                       sensor_state->state);
            }
            break;
        case BS_OP_ERROR:
            printu("ERROR - Command: %s, Index: %d, Error: %s\n",
                   bs_op_to_string(rsp.get.error.command),
                   rsp.get.error.index,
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

    (void) xTaskCreate(
        (TaskFunction_t) MASTER_Tasks,
        "Master_Tasks",
        1024,
        NULL,
        1U,
        &MasterTaskHandle);
#ifndef MASTER_ONLY
    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        char slave_task_name[] = "SLAVEx_Tasks";
        slave_task_name[5] = '0' + i;
        (void) xTaskCreate(
            (TaskFunction_t) SLAVE_Tasks,
            slave_task_name,
            1024,
            (void *)i,
            1U,
            &SlaveObjectGet(i)->xTaskHandle);
    }
#endif // !MASTER_ONLY

    appData.state = APP_STATE_INIT;
}

// *****************************************************************************
static void APP_State_Service_Tasks_TestA(void)
{
    static uint8_t test_count = 0;

    bs_msg_buf_t *p_msg;
    bs_uart_t *p_bs_uart_master = BS_UART_GetObject(MASTER_SERCOM_ID);

    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        uint8_t slave_address = SLAVE_ADDRESS + i;

        bs_test_message_t test_msg = {.count = test_count};
        BS_UART_BuildMessage(p_bs_uart_master->p_msg_buf, BS_OP_SET_TEST, slave_address, MASTER_ADDRESS, (uint8_t *)&test_msg, sizeof(test_msg));
        BS_UART_SendMessage(p_bs_uart_master);

        BS_UART_BlockWriteComplete(p_bs_uart_master);

        bs_uart_t *p_bs_uart_slave = BS_UART_GetObject(slave_address);

        // Slave receives messages from master
        if (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 100) == pdPASS)
        {
            BS_UART_PrintMessage(p_msg);
            bs_test_message_t test_rsp =
            {
                .count = ((bs_test_message_t *)p_msg->data)->count + slave_address
            };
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
            printu("No message received from M\n");
            vTaskDelay(5000);
        }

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
    }
    test_count++;
    printu("\n\n");
    vTaskDelay(1000);
}

// *****************************************************************************
static void APP_State_Service_Tasks_TestB(void)
{
    static uint8_t test_count = 0;

    bs_msg_buf_t *p_msg;
    bs_uart_t *p_bs_uart_master = BS_UART_GetObject(MASTER_SERCOM_ID);

    for (int i = 0; i < NUMBER_OF_SLAVES; i++)
    {
        bs_uart_t *p_bs_uart_slave = BS_UART_GetObject(SLAVE_ADDRESS + i);

        // empty fifo test
        // while (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 10) == pdPASS);

        for (int j = 0; j < 4; j++)
        {
            TP4_Set();
            bs_test_message_t test_msg = {.count = test_count};
            BS_UART_BuildMessage(p_bs_uart_master->p_msg_buf, BS_OP_SET_TEST, SLAVE_ADDRESS + i, MASTER_ADDRESS, (uint8_t *)&test_msg, sizeof(test_msg));
            BS_UART_SendMessage(p_bs_uart_master);
            BS_UART_BlockWriteComplete(p_bs_uart_master);
            test_count++;
            TP4_Clear();
        }

        // Slave receives messages from master
        while (BS_UART_PeekRxPacket(p_bs_uart_slave, &p_msg, BS_OP_SET_TEST, 10) == pdPASS)
        {
            TP4_Set();
            BS_UART_PrintMessage(p_msg);
            // Advance the FIFO tail pointer
            BS_UART_AdvanceRxPacket(p_bs_uart_slave);
            TP4_Clear();
        }
    }

    printu("\n\n");
    vTaskDelay(1000);
}

// *****************************************************************************
void APP_Tasks(void)
{

    switch (appData.state)
    {
    case APP_STATE_INIT:
        vTaskDelay(1000); // Allow time for system initialization
        printu("\r\n");        // Wake up terminal
        printu("\33[2J");      // Clear screen
        printu("\33[H");       // Home cursor
        printu("Hello from APP_Tasks!\n");
        // appData.state = APP_STATE_TEST_A;
        // appData.state = APP_STATE_TEST_B;
        appData.state = APP_STATE_SERVICE_TASKS;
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
