#include "app.h"
#include "bs_uarts.h"
#include "definitions.h"
#include "bs_protocol.h"
#include "bs_uarts.h"
#include "FreeRTOS.h"
#include "driver/usart/src/drv_usart_local.h"
#include "port/plib_port.h"
#include "queue.h"

// *****************************************************************************
APP_DATA appData;

QueueHandle_t master_message_queueHandle;
QueueHandle_t master_response_queueHandle;

// USART handle declarations with clear SERCOM mapping
DRV_HANDLE usart0Handle = DRV_HANDLE_INVALID; // Maps to SERCOM1
DRV_HANDLE usart1Handle = DRV_HANDLE_INVALID; // Maps to SERCOM4
DRV_HANDLE usart2Handle = DRV_HANDLE_INVALID; // Maps to SERCOM5

// *****************************************************************************
void cmd_com_test(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    // Parse the first argument (count)
    const char *arg1 = argv[0];
    int count = (arg1 != NULL) ? atoi(arg1) : 1;

    bs_multicast_set_messages_t msg =
    {
        .command = BS_OP_SET_TEST,
        .count = 1,
        .set.test_message =
        {
            .number_of_times = count
        }
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_reset_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
    {
        .command = BS_OP_RESET_REGISTRY,
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_sensor_parameters(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
    {
        .command = BS_OP_SET_SENSOR_PARAMETERS,
        .count = 1,
        .set.sensor_parameter = {
            {
                .index = 0,
                .sensor = {
                    .mode = BSC_SENSOR_MODE_HAND,
                    .parameters = {
                        .conf1 = 0x08,
                        .conf2 = 0x09,
                        .conf3 = 0x0A,
                        .thdl = 0x0B,
                        .thdh = 0x0C,
                        .canc = 0x0D,
                        .conf4 = 0x0E
                    }
                }
            }
        }
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_sensor_mode(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
    {
        .command = BS_OP_SET_SENSOR_MODE,
        .count = 1,
        .set.sensor_mode = {
            {
                .index = 0,
                .mode = BSC_SENSOR_MODE_CHIP
            }
        }
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_set_led_colors(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_set_messages_t msg =
    {
        .command = BS_OP_SET_LED_COLORS,
        .count = 1,
        .set.led_colors =
        {
            {
                .index = 0,
                .color = {0x00, 0x00, 0xFF}
            }
        }
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_get_registry(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg =
    {
        .command = BS_OP_GET_REGISTRY,
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
}

// *****************************************************************************
void cmd_get_sensor_values(SYS_CMD_DEVICE_NODE *pCmdIO, int argc, char **argv)
{
    bs_multicast_get_messages_t msg =
    {
        .command = BS_OP_GET_SENSOR_VALUES,
    };
    xQueueSend(master_message_queueHandle, &msg, pdMS_TO_TICKS(1000));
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
}
// *****************************************************************************
static const SYS_CMD_DESCRIPTOR comm_cmds[] =
{
    {"ctst", cmd_com_test,              ": Comm test command      "},
    {"sreg", cmd_set_reset_registry,    ": Reset bet spot registry"},
    {"spar", cmd_set_sensor_parameters, ": Set sensor parameters  "},
    {"smod", cmd_set_sensor_mode,       ": Set sensor mode        "},
    {"sled", cmd_set_led_colors,        ": Set leds color         "},
    {"greg", cmd_get_registry,          ": Get bet spot registry  "},
    {"gval", cmd_get_sensor_values,     ": Get sensor values      "},
    {"gsta", cmd_get_sensor_state,      ": Get sensor state       "},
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
                printu(" Address: %d.%d, LED Count: %d, HW Version: %02X, Serial Number: ",
                       registry->address.location.port, registry->address.location.id,
                       registry->led_count,
                       registry->hw_version);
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
            // Print the error details using to string functions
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

// Add to your globals
SemaphoreHandle_t uartBusMutex;

void usartEventHandler(DRV_USART_BUFFER_EVENT event, DRV_USART_BUFFER_HANDLE bufferHandle, uintptr_t context)
{
    switch (event)
    {
    case DRV_USART_BUFFER_EVENT_COMPLETE:
        // Wait for transmission complete, then clear TE and release bus
        BS_USART_TE_Clear(BS_USART_BANK_A, context);
        xSemaphoreGive(uartBusMutex); // Release bus for next transmission
        break;
    case DRV_USART_BUFFER_EVENT_ERROR:
        BS_USART_TE_Clear(BS_USART_BANK_A, context);
        xSemaphoreGive(uartBusMutex); // Release on error too
        break;
    default:
        break;
    }
}

// *****************************************************************************
void APP_Initialize(void)
{
    // Create mutex for bus arbitration
    uartBusMutex = xSemaphoreCreateMutex();
    
    // Open USART drivers first
    usart0Handle = DRV_USART_Open(DRV_USART_INDEX_0, DRV_IO_INTENT_READWRITE);
    usart1Handle = DRV_USART_Open(DRV_USART_INDEX_1, DRV_IO_INTENT_READWRITE);
    usart2Handle = DRV_USART_Open(DRV_USART_INDEX_2, DRV_IO_INTENT_READWRITE);

    // Set up callbacks for async operation
    DRV_USART_BufferEventHandlerSet(usart0Handle, usartEventHandler, 0);
    DRV_USART_BufferEventHandlerSet(usart1Handle, usartEventHandler, 1);
    DRV_USART_BufferEventHandlerSet(usart2Handle, usartEventHandler, 2);

    TC0_TimerStart();
    SYS_CMD_ADDGRP(comm_cmds, sizeof(comm_cmds) / sizeof(SYS_CMD_DESCRIPTOR), "bsc", ": Bet Spot Controller protocol commands");

    appData.state = APP_STATE_INIT;
}


// Improved USART send function with error checking
void usart_send_string(DRV_HANDLE handle, const char *message)
{
    DRV_USART_BUFFER_HANDLE bufferHandle;

    if (handle == DRV_HANDLE_INVALID) {
        printu("USART handle is invalid!\n");
        return;
    }

    // Take bus mutex before transmitting
    if (xSemaphoreTake(uartBusMutex, pdMS_TO_TICKS(1000)) == pdTRUE)
    {
        uint8_t drvIndex = (uint8_t)((handle & DRV_USART_INSTANCE_MASK) >> 8);
        
        // Set TE before sending
        BS_USART_TE_Set(BS_USART_BANK_A, drvIndex);
        
        size_t bytesToWrite = strlen(message);
        DRV_USART_WriteBufferAdd(handle, (void *)message, bytesToWrite, &bufferHandle);
        
        if (bufferHandle == DRV_USART_BUFFER_HANDLE_INVALID) {
            printu("USART write failed!\n");
            BS_USART_TE_Clear(BS_USART_BANK_A, drvIndex);
            xSemaphoreGive(uartBusMutex); // Release on failure
        }
        // Note: Don't release mutex here - release in callback after TX complete
    }
    else
    {
        printu("Bus busy - couldn't acquire mutex!\n");
    }
}

static void APP_State_Service_Tasks_Test(void)
{
    TP0_Set();

    usart_send_string(usart0Handle, "Hello from SERCOM1 via usart0Handle!\r\n");
    usart_send_string(usart1Handle, "Hello from SERCOM4 via usart1Handle!\r\n");
    usart_send_string(usart2Handle, "Hello from SERCOM5 via usart2Handle!\r\n");

    TP0_Clear();

//    vTaskDelay(pdMS_TO_TICKS(50));
}


// *****************************************************************************
void APP_Tasks(void)
{
    switch (appData.state)
    {
    case APP_STATE_INIT:
        // Choose which state you want to go to
        appData.state = APP_STATE_SERVICE_TASKS_TEST; // For testing USART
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
