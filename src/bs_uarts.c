#include "definitions.h"
#include "app.h"
#include "bs_protocol.h"
#include "bs_uarts.h"

// *****************************************************************************
// extern CRC_HandleTypeDef hcrc;
// extern UART_HandleTypeDef huart2;
// extern UART_HandleTypeDef huart3;
// extern osSemaphoreId_t bs_usart2CountingSemHandle;
// extern osSemaphoreId_t bs_usart3CountingSemHandle;


// *****************************************************************************
// Message buffer and FIFO definitions
#define DATA_LEN 1
bs_msg_buf_t tx_msg_buf_master = {0};
bs_msg_buf_t rx_msg_buf_slave = {0};

#define BS_USART_TE_funcs(SERCOM_NUM) \
    static void BS_TE_SET_USART##SERCOM_NUM##_BANKA(void) { SERCOM##SERCOM_NUM##_TE_A_Set(); } \
    static void BS_TE_CLR_USART##SERCOM_NUM##_BANKA(void) {while (!SERCOM##SERCOM_NUM##_USART_TransmitComplete());SERCOM##SERCOM_NUM##_TE_A_Clear(); } \
    static void BS_TE_SET_USART##SERCOM_NUM##_BANKB(void) { SERCOM##SERCOM_NUM##_TE_B_Set(); } \
    static void BS_TE_CLR_USART##SERCOM_NUM##_BANKB(void) {while (!SERCOM##SERCOM_NUM##_USART_TransmitComplete());SERCOM##SERCOM_NUM##_TE_B_Clear(); }

BS_USART_TE_funcs(1);
BS_USART_TE_funcs(4);
BS_USART_TE_funcs(5);


typedef struct
{
    void (*teSetFunction)(void);
    void (*teClearFunction)(void);
} DRV_USART_TE_CONTROL;

static DRV_USART_TE_CONTROL gDrvUSARTTEControl[BS_USART_BANK_MAX][DRV_USART_INSTANCES_NUMBER] =
{
    [BS_USART_BANK_A] = {
        [DRV_USART_INDEX_0] = {
            BS_TE_SET_USART1_BANKA,
            BS_TE_CLR_USART1_BANKA
        },
        [DRV_USART_INDEX_1] = {
            BS_TE_SET_USART4_BANKA,
            BS_TE_CLR_USART4_BANKA
        },
        [DRV_USART_INDEX_2] = {
            BS_TE_SET_USART5_BANKA,
            BS_TE_CLR_USART5_BANKA
        }
    },
    [BS_USART_BANK_B] = {
        [DRV_USART_INDEX_0] = {
            BS_TE_SET_USART1_BANKB,
            BS_TE_CLR_USART1_BANKB
        },
        [DRV_USART_INDEX_1] = {
            BS_TE_SET_USART4_BANKB,
            BS_TE_CLR_USART4_BANKB
        },
        [DRV_USART_INDEX_2] = {
            BS_TE_SET_USART5_BANKB,
            BS_TE_CLR_USART5_BANKB
        }
    }
};
// *****************************************************************************
void BS_USART_TE_Set(BS_USART_BANK bank, uint8_t index)
{
    if (bank < BS_USART_BANK_MAX && index < DRV_USART_INSTANCES_NUMBER)
    {
        gDrvUSARTTEControl[bank][index].teSetFunction();
    }
}

void BS_USART_TE_Clear(BS_USART_BANK bank, uint8_t index)
{
    if (bank < BS_USART_BANK_MAX && index < DRV_USART_INSTANCES_NUMBER)
    {
        gDrvUSARTTEControl[bank][index].teClearFunction();
    }
}

// *****************************************************************************
// BSC USART object initialization
bs_uart_t bs_usart_objs[BS_UART_MAX] =
{
    {
        .addr = MASTER_ADDRESS,
        .bs_usart_id = BS_UART_USART1_ID,
        //.huart = &huart2,
        // .te_set = {BS_TE_SET_USART1_BANKA, BS_TE_SET_USART1_BANKB},
        // .te_clr = {BS_TE_CLR_USART1_BANKA, BS_TE_CLR_USART1_BANKB},
        .p_msg_buf = &tx_msg_buf_master,
        //.semaphore_handle = &bs_usart2CountingSemHandle,  // Add this
    },
    {
        .addr = SLAVE_ADDRESS,
        .bs_usart_id = BS_UART_USART4_ID,
        //.huart = &huart3,
        // .te_set = {BS_TE_SET_USART4_BANKA, BS_TE_SET_USART4_BANKB},
        // .te_clr = {BS_TE_CLR_USART4_BANKA, BS_TE_CLR_USART4_BANKB},
        .p_msg_buf = &rx_msg_buf_slave,
        //.semaphore_handle = &bs_usart3CountingSemHandle,  // Add this
    },
    {
        .addr = SLAVE_ADDRESS,
        .bs_usart_id = BS_UART_USART5_ID,
        //.huart = &huart3,
        // .te_set = {BS_TE_SET_USART5_BANKA, BS_TE_SET_USART5_BANKB},
        // .te_clr = {BS_TE_CLR_USART5_BANKA, BS_TE_CLR_USART5_BANKB},
        .p_msg_buf = &rx_msg_buf_slave,
        //.semaphore_handle = &bs_usart3CountingSemHandle,  // Add this
    }

};

static BS_USART_BANK  current_bank = BS_USART_BANK_A;

void BS_USART_SetBank(BS_USART_BANK bank)
{
    if (bank == BS_USART_BANK_A)
    {
        BANK_SEL_A_Clear();
        BANK_SEL_B_Set();
        current_bank = BS_USART_BANK_A;
    }
    else
    {
        BANK_SEL_A_Set();
        BANK_SEL_B_Clear();
        current_bank = BS_USART_BANK_B;
    }
}

// *****************************************************************************
// Function to get the BSC USART object by ID
inline bs_uart_t *BS_UART_GetObject(BS_UART_ID usart_id)
{
    if (usart_id < BS_UART_MAX)
    {
        return &bs_usart_objs[usart_id];
    }
    configASSERT(0);  // Invalid ID
    return NULL;
}

// // *****************************************************************************
// static inline bs_uart_t *GetBSUartByInstance(USART_TypeDef *instance)
// {
//     // Compile-time switch - compiler will optimize to jump table or if/else
//     switch ((uint32_t)instance)
//     {
//     case (uint32_t)USART2:
//         return &bs_usart_objs[BS_UART_USART2_ID];
//     case (uint32_t)USART3:
//         return &bs_usart_objs[BS_UART_USART3_ID];
//     default:
//         configASSERT(0);
//         return NULL;  // Invalid instance
//     }
// }

// *****************************************************************************
// Private CRC calculation functions
uint32_t CRC_CalculateBytes(uint8_t *p_data, uint32_t length)
{
    uint32_t temp = 0;

//     // Reset CRC
//     __HAL_CRC_DR_RESET(&hcrc);

//     // Feed bytes one by one (hardware will handle the 32-bit conversion)
//     for (uint32_t i = 0; i < length; i++)
//     {
//         // Write byte to CRC data register
//         *((volatile uint8_t *)&hcrc.Instance->DR) = p_data[i];
//     }

//     // Read final CRC value
//     temp = hcrc.Instance->DR;

    return temp;
}

static uint32_t MessageCalculateCRC(bs_msg_buf_t *p_msg)
{
    // Calculate CRC on everything EXCEPT the CRC field
    // This includes: STX, data_len, to_addr, from_addr, op, data[0..data_len-1]
    uint32_t crc_length = BS_MESSAGE_CRC_LEN(p_msg->data_len);

    return CRC_CalculateBytes((uint8_t *)p_msg, crc_length);
}

static void MessageSetCRC(bs_msg_buf_t *p_msg)
{
    // Calculate CRC
    uint32_t crc = MessageCalculateCRC(p_msg);

    // Store CRC after the actual data (not at the fixed struct location)
    uint32_t *crc_location = (uint32_t *)&p_msg->data[p_msg->data_len];
    *crc_location = crc;
}

static bool MessageVerifyCRC(bs_msg_buf_t *p_msg)
{
    // Get CRC from after the actual data
    uint32_t *crc_location = (uint32_t *)&p_msg->data[p_msg->data_len];
    uint32_t received_crc = *crc_location;

    // Calculate expected CRC
    uint32_t calculated_crc = MessageCalculateCRC(p_msg);

    return (received_crc == calculated_crc);
}

// *****************************************************************************
void BS_UART_AdvanceRxPacket(bs_uart_t *p_bs_uart)
{
    // Just advance the read pointer - packet is consumed
    p_bs_uart->read_index = (p_bs_uart->read_index + 1) & FIFO_MASK;
}

// *****************************************************************************
bool BS_UART_PeekRxPacket(bs_uart_t *p_bs_uart, bs_msg_buf_t **pp_packet, BS_OP_t expected_op, uint32_t timeout_ms)
{
    // Add NULL pointer protection (optional but good practice)
    if (!p_bs_uart || !pp_packet)
    {
        return false;
    }

    // Try to acquire data semaphore with specified timeout
    if (xSemaphoreTake(p_bs_uart->data_semaphore, timeout_ms) == pdTRUE)
    {
        // Got data - get the buffer at read index
        bs_msg_buf_t *packet_ptr = &p_bs_uart->buffers[p_bs_uart->read_index];

        // Check operation match and CRC (order optimized by &&)
        if ((expected_op == BS_OP_ANY || packet_ptr->op == expected_op) && MessageVerifyCRC(packet_ptr))
        {
            // Found matching packet and CRC is valid
            *pp_packet = packet_ptr;
            return true;
        }
        else
        {
            // Wrong operation or bad CRC - advance and return NULL
            BS_UART_AdvanceRxPacket(p_bs_uart);
        }
    }

    // Any failure: timeout, bad CRC, wrong operation = return NULL
    *pp_packet = NULL;
    return false;
}

// *****************************************************************************
static bs_msg_buf_t *GetNextWriteBuffer(bs_uart_t *p_bs_uart)
{
    bs_msg_buf_t *buffer = &p_bs_uart->buffers[p_bs_uart->write_index];
    p_bs_uart->write_index = (p_bs_uart->write_index + 1) & FIFO_MASK;
    return buffer;
}

// *****************************************************************************
void BS_UART_BeginReading(bs_uart_t *p_bs_uart)
{
    // Assign the semaphore from the stored handle pointer
    p_bs_uart->data_semaphore = *(p_bs_uart->semaphore_handle);

    // Get first write buffer and start DMA
    bs_msg_buf_t *first_buffer = GetNextWriteBuffer(p_bs_uart);
    p_bs_uart->current_dma_buffer = first_buffer;  // ← CHANGE THIS LINE

    //HAL_UARTEx_ReceiveToIdle_DMA(p_bs_uart->huart, (uint8_t *)first_buffer, sizeof(bs_msg_buf_t));

}

// // *****************************************************************************
// void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
// {
//     bs_uart_t *p_bs_uart = GetBSUartByInstance(huart->Instance);

//     switch (huart->RxEventType)
//     {
//     case 0://HAL_UART_RXEVENT_TC:
//     case 1://HAL_UART_RXEVENT_IDLE:
//     {
//         // Get buffer that DMA was writing to
//         bs_msg_buf_t *received_buffer = p_bs_uart->current_dma_buffer;  // ← CHANGE THIS LINE

//         // Validate packet
//         if (received_buffer &&
//                 received_buffer->stx == BS_MESSAGE_STX &&
//                 (received_buffer->to_addr == p_bs_uart->addr || received_buffer->to_addr == GLOBAL_ADDRESS) &&
//                 Size == BS_MESSAGE_LEN(received_buffer->data_len))
//         {
//             // Valid packet - increment data semaphore count
//             if (xSemaphoreGive(p_bs_uart->data_semaphore) != pdTRUE)
//             {
//                 // Semaphore overflow - too many packets, app is too slow
//                 printu("UART%d: Data overflow - app too slow!\n", p_bs_uart->bs_usart_id + 2);
//             }
//         }
//         else
//         {
//             // Invalid packet - don't increment semaphore, effectively discarding it
//         }

//         // Get next write buffer for DMA
//         bs_msg_buf_t *next_buffer = GetNextWriteBuffer(p_bs_uart);
//         p_bs_uart->current_dma_buffer = next_buffer;
//         HAL_UARTEx_ReceiveToIdle_DMA(huart, (uint8_t *)next_buffer, sizeof(bs_msg_buf_t));
//     }
//     break;
//     }
// }

// *****************************************************************************
// one UART byte time at 1Mbaud
void bs_delay_one_byte_time(void)
{
    // Assuming 120MHz CPU clock (adjust for your actual clock speed)
    volatile uint32_t cycles = 100; // 120 cycles per microsecond at 120MHz

    while (cycles--)
    {
        __NOP(); // No operation - one cycle
    }
}


// *****************************************************************************
// Send message function
void BS_UART_SendMessage(bs_uart_t *p_bs_uart)
{
    //UART_HandleTypeDef *huart = p_bs_uart->huart;
    bs_msg_buf_t *tx_buffer = p_bs_uart->p_msg_buf;

    // Set TE pin before sending
    p_bs_uart->te_set[current_bank]();

    // Set CRC using proper helper function
    MessageSetCRC(tx_buffer);

    // Send the actual message length
    //uint32_t actual_length = BS_MESSAGE_LEN(tx_buffer->data_len);
    //HAL_UART_Transmit_DMA(huart, (uint8_t *)tx_buffer, actual_length);
}

// *****************************************************************************
void BS_UART_BuildMessage(bs_msg_buf_t *p_msg, BS_OP_t op, uint8_t to_addr, uint8_t from_addr, uint8_t *data, uint8_t data_len)
{
    p_msg->stx = BS_MESSAGE_STX;
    p_msg->to_addr = to_addr;
    p_msg->from_addr = from_addr;
    p_msg->op = op;
    p_msg->data_len = data_len;
    memcpy(p_msg->data, data, data_len);
}

// *****************************************************************************
void print_hex_data(const void *data, size_t size)
{
#define MAX_HEX_PRINT 16
#define BUFFER_SIZE (MAX_HEX_PRINT * 3 + 1) // 16 * "xx," + null terminator

    const uint8_t *byte_data = (const uint8_t *)data;
    char buffer[BUFFER_SIZE];
    int buffer_pos = 0;

    for (size_t i = 0; i < size; i++)
    {
        // Add hex value to buffer
        buffer_pos += snprintf(&buffer[buffer_pos], BUFFER_SIZE - buffer_pos, "%02X,", byte_data[i]);

        // Print buffer when full or at end of data
        if (((i + 1) % MAX_HEX_PRINT == 0) || (i == size - 1))
        {
            buffer[buffer_pos] = '\0';  // Null terminate
            printu("%s", buffer);
            buffer_pos = 0;  // Reset buffer position
        }
    }

    printu("\n");  // Final newline
}

// *****************************************************************************
char *bs_op_to_string(BS_OP_t op)
{
    switch (op)
    {
    case BS_OP_SET_TEST:
        return "SET_TST";
    case BS_OP_RESET_ADDRESS:
        return "RST_ADR/REG";
    case BS_OP_SET_ADDRESS:
        return "SET_ADR";
    case BS_OP_SET_SENSOR_PARAMETERS:
        return "SET_SEN_PARMS";
    case BS_OP_SET_SENSOR_MODE:
        return "SET_SEN_MODE";
    case BS_OP_SET_LED_COLORS:
        return "SET_LED_COLORS";
    case BS_OP_SET_ENTER_APP:
        return "SET_ENTER_APP";
    case BS_OP_SET_ENTER_BOOTLOADER:
        return "SET_ENTER_BTLDR";
    case BS_OP_GET_REGISTRY:
        return "GET_REGISTRY";
    case BS_OP_GET_SENSOR_VALUES:
        return "GET_SEN_VALS";
    case BS_OP_GET_SENSOR_STATE:
        return "GET_SEN_STATE";
    case BS_OP_GET_BOOT_LOADER_STATUS:
        return "GET_BTLDR_STATE";
    case BS_OP_ERROR:
        return "ERROR";
    default:
        return "UNKNOWN_OPERATION";
    }
}

char *bs_error_to_string(BS_ERROR_t error)
{
    switch (error)
    {
    case BSC_ERROR_NONE:
        return "NONE";
    case BSC_ERROR_TIMEOUT:
        return "TIMEOUT";
    case BSC_ERROR_INVALID_PARAMETER:
        return "INVALID_PARM";
    case BSC_ERROR_INVALID_OPERATION:
        return "INVALID_OP";
    case BSC_ERROR_INVALID_ADDRESS:
        return "INVALID_ADDR";
    case BSC_ERROR_INVALID_STATE:
        return "INVALID_STATE";
    case USART_ERROR_BUSY:
        return "USART_BUSY";
    default:
        return "UNKNOWN";
    }
}

// *****************************************************************************
void BS_UART_PrintMessage(bs_msg_buf_t *p_msg)
{
    printu("%s:", bs_op_to_string(p_msg->op));
    print_hex_data(&p_msg->data, p_msg->data_len);
}

// *****************************************************************************
void BS_UART_BlockWriteComplete(bs_uart_t *p_bs_uart)
{
    // UART_HandleTypeDef *huart = p_bs_uart->huart;
    // while (HAL_UART_GetState(huart) != HAL_UART_STATE_BUSY_RX);
    // bs_delay_one_byte_time();
}

// *****************************************************************************
// void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
// {
//     bs_uart_t *p_bs_uart = GetBSUartByInstance(huart->Instance);
//     p_bs_uart->te_clr[current_bank](); // Clear TE pin after transmission
// }

