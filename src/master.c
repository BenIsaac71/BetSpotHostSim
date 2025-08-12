#include "app.h"

// *****************************************************************************
QueueHandle_t master_message_queueHandle;
QueueHandle_t master_response_queueHandle;

// *****************************************************************************
bs_object_t bs_objects[MAX_BET_SPOTS] = {};

static MASTER_DATA master_data =
{
    .state = MASTER_STATE_INIT,
};

// *****************************************************************************
// BSC Object Functions
// *****************************************************************************
static void Error(BS_OP_t command, int index, BS_ERROR_t error)
{
    bs_multicast_get_messages_t response =
    {
        .command = BS_OP_ERROR,
        .count = 1, // Only send one error response
        .get.error = {.command = command, .index = (uint8_t)index, .error = error}
    };
    xQueueSend(master_response_queueHandle, &response, portMAX_DELAY);
}

// *****************************************************************************
static bs_object_t *BSObjectGetValid(BS_OP_t command, int index)
{
    if (index < 0 || index >= master_data.bs_count)
    {
        Error(command, index, BSC_ERROR_INVALID_ADDRESS);
        return NULL;
    }
    return &bs_objects[index];
}

// *****************************************************************************
static bs_object_t *BSObjectGet(int index)
{
    assert(index >= 0 && index < NUMBER_OF_SLAVES);
    return &bs_objects[index];
}

// *****************************************************************************
static bool BSModeValid(BS_OP_t command, int index, bs_sensor_mode_t mode)
{
    if (mode < BSC_SENSOR_MODE_MAX)
    {
        return true;
    }
    Error(command, index, BSC_ERROR_INVALID_ADDRESS);
    return false;
}

// *****************************************************************************
static void ComTest(bs_multicast_set_messages_t *set)
{
    int count = set->set.test_message.number_of_times - 1; // Get the count from the set message
    master_data.diag_counter =  count; // Set the diagnostic counter to the count value
    master_data.state = MASTER_STATE_DIAG;
}

// *****************************************************************************
static bool SetAddress(uint8_t addr)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    // Set the address of the bet spot
    bs_set_address_t msg_set_address =
    {
        .addr = addr,
        .serial_number = bs_objects[addr - 1].registry.serial_number
    };
    BS_UART_BuildMessage(p_msg_buf, BS_OP_SET_ADDRESS, GLOBAL_ADDRESS, MASTER_ADDRESS, (uint8_t *)&msg_set_address, sizeof(bs_set_address_t));
    BS_UART_SendMessage(p_bs_uart);
    if (BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_SET_ADDRESS, 10) == pdPASS)
    {
        if (p_rsp->from_addr == addr)
        {
            BS_UART_PrintMessage(p_rsp);
            //store new address in the registry
            bs_objects[master_data.bs_count].registry.address.addr = addr;
            BS_UART_AdvanceRxPacket(p_bs_uart);
            return true;
        }
    }
    return false;
}

// *****************************************************************************
static bool GetRegistry(uint8_t addr)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    // get the registry
    BS_UART_BuildMessage(p_msg_buf, BS_OP_GET_REGISTRY, addr, MASTER_ADDRESS, NULL, 0);
    BS_UART_SendMessage(p_bs_uart);
    if (BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_GET_REGISTRY, 100) == pdPASS)
    {
        if (p_rsp->from_addr == addr)
        {
            // Received the registry response, save it in the registry
            BS_UART_PrintMessage(p_rsp);
            bs_get_registry_t *p_rsp_registry = (bs_get_registry_t *) p_rsp->data;
            bs_objects[master_data.bs_count].registry = *p_rsp_registry;
            BS_UART_AdvanceRxPacket(p_bs_uart);
            return true;
        }
    }
    return false;
}

// *****************************************************************************
static void ResetRegistry(void)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;

    // Reset all bet spot addresses, no reply expected
    memset(bs_objects, 0, sizeof(bs_objects));

    BS_UART_BuildMessage(p_msg_buf, BS_OP_RESET_ADDRESS, GLOBAL_ADDRESS, MASTER_ADDRESS, NULL, 0);
    BS_UART_SendMessage(p_bs_uart);
    BS_UART_BlockWriteComplete(p_bs_uart);
    master_data.bs_count = 0;
    vTaskDelay(pdMS_TO_TICKS(10));

    // Assign addresses to all bet spots
    for (int i = 0; i < MAX_BET_SPOTS; i++)
    {
        if (GetRegistry(GLOBAL_ADDRESS) && SetAddress(i + 1))
        {
            master_data.bs_count++;
        }
    }
    printu("%d Bet spots initialized\n", master_data.bs_count);
}

static void ResetAll(void)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;

    // Reset all bet spot addresses, no reply expected
    memset(bs_objects, 0, sizeof(bs_objects));

    BS_UART_BuildMessage(p_msg_buf, BS_OP_RESET, GLOBAL_ADDRESS, MASTER_ADDRESS, NULL, 0);
    BS_UART_SendMessage(p_bs_uart);
    BS_UART_BlockWriteComplete(p_bs_uart);
    vTaskDelay(pdMS_TO_TICKS(1000));
    ResetRegistry();
}

// *****************************************************************************
static void SetSensorParameters(bs_multicast_set_messages_t *set)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    for (int i = 0; i < set->count; i++)
    {
        bs_set_sensor_parameters_t *p_parms = &set->set.sensor_parameter[i];
        bs_object_t *bs_object = BSObjectGetValid(set->command, p_parms->index);

        if ((bs_object != NULL) && !BSModeValid(set->command, p_parms->index, p_parms->sensor.mode))
        {
            break;
        }

        uint8_t slave_addr = bs_object->registry.address.addr;
        BS_UART_BuildMessage(p_msg_buf, BS_OP_SET_SENSOR_PARAMETERS, slave_addr, MASTER_ADDRESS, (uint8_t *)&p_parms->sensor, sizeof(bs_set_sensor_mode_parameter_t));
        BS_UART_SendMessage(p_bs_uart); // Send the set address command to the bet spot

        if (BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_SET_SENSOR_PARAMETERS, 10) == pdPASS)
        {
            printu("Bet spot %d sensor parameters set\n", slave_addr);
            BS_UART_AdvanceRxPacket(p_bs_uart);
        }
    }
}

// *****************************************************************************
static void SetSensorMode(bs_multicast_set_messages_t *set)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    for (int i = 0; i < set->count; i++)
    {
        bs_set_sensor_mode_t *p_mode = &set->set.sensor_mode[i];
        bs_object_t *bs_object = BSObjectGetValid(set->command, p_mode->index);
        if ((bs_object != NULL) && !BSModeValid(set->command, p_mode->index, p_mode->mode))
        {
            break;
        }

        if (p_mode->mode < BSC_SENSOR_MODE_MAX)
        {
            uint8_t slave_addr = bs_object->registry.address.addr;
            BS_UART_BuildMessage(p_msg_buf, BS_OP_SET_SENSOR_MODE, slave_addr, MASTER_ADDRESS, (uint8_t *)&p_mode->mode, sizeof(bs_sensor_mode_t));
            BS_UART_SendMessage(p_bs_uart);

            if (BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_SET_SENSOR_MODE, 10) == pdPASS)
            {
                printu("Bet spot %d sensor mode set\n", slave_addr);
                BS_UART_AdvanceRxPacket(p_bs_uart);
            }
        }
    }
}

// *****************************************************************************
static void SetLEDColors(bs_multicast_set_messages_t *set)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    // Iterate through each bet spot's LED colors (   uint8_t index;    uint8_t color_count;    color_t color[color_count])
    uint8_t *p = (uint8_t *)set->set.led_colors;

    for (int i = 0; i < set->count; i++)
    {
        bs_set_led_colors_t *curr_led_colors = (bs_set_led_colors_t *)p;
        uint8_t index = curr_led_colors->header.index;

        bs_object_t *bs_object = BSObjectGetValid(set->command, index);

        if (bs_object == NULL)
        {
            break;
        }
        bs_registry_entry_t *p_registry = &bs_object->registry;

        //from host message led count
        uint8_t color_count = curr_led_colors->header.color_count;

        // send no more than the registry's LED count
        if (color_count > p_registry->led_count)
        {
            color_count = p_registry->led_count;
        }

        uint8_t slave_addr = p_registry->address.addr;
        BS_UART_BuildMessage(p_msg_buf, BS_OP_SET_LED_COLORS, slave_addr, MASTER_ADDRESS, (uint8_t *)&curr_led_colors->color, sizeof(color_t)* color_count);
        BS_UART_SendMessage(p_bs_uart);

        if ((BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_SET_LED_COLORS, 10) == pdPASS))
        {
            printu("Bet spot %d LED color set\n", slave_addr);
            BS_UART_AdvanceRxPacket(p_bs_uart);
        }
        // increment the pointer to the next color set
        p += sizeof(bs_set_led_colors_t) - sizeof(color_t)*MAX_RGB_COLORS  + sizeof(color_t) * curr_led_colors->header.color_count;
    }
}

// *****************************************************************************
static void GetRegistries()
{
    bs_multicast_get_messages_t response =
    {
        .command = BS_OP_GET_REGISTRY,
        .count = (uint8_t)(master_data.bs_count)
    };

    for (int i = 0; i < master_data.bs_count; i++)
    {
        response.get.registry[i] = BSObjectGet(i)->registry;
    }
    // Send the response to the master response queue
    xQueueSend(master_response_queueHandle, &response, portMAX_DELAY);
}

// *****************************************************************************
static void GetSensorValues(void)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    bs_multicast_get_messages_t response =
    {
        .command = BS_OP_GET_SENSOR_VALUES,
    };

    for (int i = 0; i < master_data.bs_count; i++)
    {
        uint8_t slave_addr = BSObjectGet(i)->registry.address.addr;
        BS_UART_BuildMessage(p_msg_buf, BS_OP_GET_SENSOR_VALUES, slave_addr, MASTER_ADDRESS, NULL, 0);
        BS_UART_SendMessage(p_bs_uart);

        if (BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_GET_SENSOR_VALUES, 10) == pdPASS)
        {
            bs_get_get_sensor_values_t *sensor_values = &response.get.sensor_values[i];
            sensor_values->index = (uint8_t)i; // Set the index of the bet spot
            sensor_values->values = *(sensor_values_t *)p_rsp->data;
            response.count++;
            BS_UART_AdvanceRxPacket(p_bs_uart);
        }
    }
    // Send the response to the master response queue
    xQueueSend(master_response_queueHandle, &response, portMAX_DELAY);
}

// *****************************************************************************
static void GetSensorState(void)
{
    bs_uart_t *p_bs_uart = master_data.p_bs_uart;
    bs_msg_buf_t *p_msg_buf = p_bs_uart->p_msg_buf;
    bs_msg_buf_t *p_rsp;

    bs_multicast_get_messages_t response =
    {
        .command = BS_OP_GET_SENSOR_STATE,
        .count = 0
    };

    for (int i = 0; i < master_data.bs_count; i++)
    {
        uint8_t slave_addr = BSObjectGet(i)->registry.address.addr;
        BS_UART_BuildMessage(p_msg_buf, BS_OP_GET_SENSOR_STATE, slave_addr, MASTER_ADDRESS, NULL, 0);
        BS_UART_SendMessage(p_bs_uart); // Send the get sensor values command to the bet spot

        if (BS_UART_PeekRxPacket(p_bs_uart, &p_rsp, BS_OP_GET_SENSOR_STATE, 10) == pdPASS)
        {
            bs_get_sensor_state_t *sensor_state = &response.get.sensor_state[i];
            sensor_state->index = (uint8_t)i;
            sensor_state->state = *(bs_sensor_state_t *)p_rsp->data;
            response.count++;
            BS_UART_AdvanceRxPacket(p_bs_uart);
        }
    }
    // Send the response to the master response queue
    xQueueSend(master_response_queueHandle, &response, portMAX_DELAY);
}

// *****************************************************************************
static void StateServiceHost(void)
{
    bs_multicast_set_messages_t set;

    if (xQueueReceive(master_message_queueHandle, &set, 100) == pdPASS)
    {
        switch (set.command)
        {
        case BS_OP_SET_TEST:
            ComTest(&set);
            break;
        case BS_OP_RESET_REGISTRY:
            ResetRegistry();
            break;
        case BS_OP_RESET:
            ResetAll();
            break;
        case BS_OP_SET_SENSOR_PARAMETERS:
            SetSensorParameters(&set);
            break;
        case BS_OP_SET_SENSOR_MODE:
            SetSensorMode(&set);
            break;
        case BS_OP_SET_LED_COLORS:
            SetLEDColors(&set);
            break;
        case BS_OP_GET_REGISTRY:
            GetRegistries();
            break;
        case BS_OP_GET_SENSOR_VALUES:
            GetSensorValues();
            break;
        case BS_OP_GET_SENSOR_STATE:
            GetSensorState();
            break;
        default:
            Error(set.command, 0, BSC_ERROR_INVALID_OPERATION); // Send NACK for unknown command
            break;
        }
    }
}

// *****************************************************************************
static void StateDiag(void)
{
    static uint8_t test_count = 0;
    bs_msg_buf_t *p_msg;
    bs_uart_t *p_bs_uart_master = master_data.p_bs_uart;

    for (int i = 0; i < master_data.bs_count; i++)
    {
        uint8_t slave_address = SLAVE_ADDRESS + i;

        bs_test_message_t test_msg = { .count = test_count};
        BS_UART_BuildMessage(p_bs_uart_master->p_msg_buf, BS_OP_SET_TEST, slave_address, MASTER_ADDRESS, (uint8_t *)&test_msg, sizeof(test_msg));
        BS_UART_SendMessage(p_bs_uart_master);

        BS_UART_BlockWriteComplete(p_bs_uart_master);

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
    if (master_data.diag_counter > 0)
    {
        master_data.diag_counter--; // Decrement diagnostic counter
    }
    else
    {
        master_data.state = MASTER_STATE_SERVICE_HOST; // Switch back to service host state
    }

}

// *****************************************************************************
void MASTER_Tasks(void *argument)
{
    master_message_queueHandle = xQueueCreate(2, sizeof(bs_multicast_get_messages_t));
    master_response_queueHandle = xQueueCreate(2, sizeof(bs_multicast_set_messages_t));

    master_data.p_bs_uart = BS_UART_GetObject(MASTER_SERCOM_ID);

    while (true)
    {
        switch (master_data.state)
        {
        case MASTER_STATE_INIT:
            master_data.state = MASTER_STATE_SERVICE_HOST;
            break;
        case MASTER_STATE_SERVICE_HOST:
            StateServiceHost();
            break;
        case MASTER_STATE_DIAG:
            StateDiag();
            vTaskDelay(10);
            break;
        default:
            break;
        }
    }
}
