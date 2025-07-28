#include "bs_uarts.h"
#include "app.h"
#include "bs_protocol.h"
#include "cmsis_gcc.h"
#include "definitions.h"
#include "driver/driver_common.h"
#include "driver/usart/drv_usart.h"
#include "port/plib_port.h"
#include "samd51j19a.h"
#include "stdbool.h"

// *****************************************************************************
void BS_SERCOM1_USART_Write();
void BS_SERCOM4_USART_Write();
void BS_SERCOM5_USART_Write();

// *****************************************************************************
// Message buffer and FIFO definitions
#define DATA_LEN 1
bs_msg_buf_t tx_msg_buf_master = {0};
bs_msg_buf_t rx_msg_buf_slave = {0};

typedef struct
{
    void (*teSetFunction)(void);
    void (*teClearFunction)(void);
} DRV_USART_TE_CONTROL;

// *****************************************************************************
// BSC USART object initialization
bs_uart_t bs_usart_objs[BS_UART_MAX] = {
    {
        .addr = MASTER_ADDRESS,
        .bs_usart_id = BS_UART_USART1_ID,
        .te_pins = {SERCOM1_TE_A_PIN, SERCOM1_TE_B_PIN},
        .transmit_complete_fn = SERCOM1_USART_TransmitComplete,
        .p_msg_buf = &tx_msg_buf_master,
    },
    {
        .addr = SLAVE_ADDRESS,
        .bs_usart_id = BS_UART_USART4_ID,
        .te_pins = {SERCOM4_TE_A_PIN, SERCOM4_TE_B_PIN},
        .transmit_complete_fn = SERCOM4_USART_TransmitComplete,
        .p_msg_buf = &rx_msg_buf_slave,
    },
    {
        .addr = SLAVE_ADDRESS + 1,
        .bs_usart_id = BS_UART_USART5_ID,
        .te_pins = {SERCOM5_TE_A_PIN, SERCOM5_TE_B_PIN},
        .transmit_complete_fn = SERCOM5_USART_TransmitComplete,
        .p_msg_buf = &rx_msg_buf_slave,
    }

};

static BS_USART_BANK current_bank = BS_USART_BANK_A;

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
// Replace the complex TE functions with simple inline calls
static inline void BS_USART_TE_Set(bs_uart_t *p_bs_uart)
{
    if (p_bs_uart != NULL)
    {
        PORT_PinSet(p_bs_uart->te_pins[current_bank]);
    }
}

static inline void BS_USART_TE_Clear(bs_uart_t *p_bs_uart)
{
    if (p_bs_uart->bs_usart_id == BS_UART_USART1_ID)
    {
        return;
    }
    int counter = 100; //~ > 1 usart frame
    if (p_bs_uart != NULL)
    {
        while (!p_bs_uart->transmit_complete_fn())
        {
            if (--counter == 0)
            {
                // Timeout occurred
                break;
            }
        }
        PORT_PinClear(p_bs_uart->te_pins[current_bank]);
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
    configASSERT(0); // Invalid ID
    return NULL;
}
// *****************************************************************************
// Private CRC calculation functions

static void CRC_Initialize(void)
{
    PAC_PeripheralProtectSetup(PAC_PERIPHERAL_DSU, PAC_PROTECTION_CLEAR);
}

bool CRC_SW(const uint8_t *data, size_t length, uint32_t seed, uint32_t *crc)
{
    if (!crc)
        return false;
    uint32_t val = seed;
    for (size_t i = 0; i < length; i++)
    {
        val ^= data[i];
        for (int b = 0; b < 8; b++)
            val = (val >> 1) ^ (0xEDB88320 & -(val & 1));
    }
    *crc = val;
    return true;
}

// Data must be uint32_t aligned
bool CRC_HW(const uint8_t *data, size_t length, uint32_t seed, uint32_t *crc)
{
    if (!crc || !data)
        return false;
    uint32_t val = seed;
    size_t aligned_len = length & ~3; // Largest multiple of 4 <= length

    // DSU for aligned head
    if (aligned_len > 0)
    {
        if (!DSU_CRCCalculate((uint32_t)data, aligned_len, val, &val))
            return false;
    }

    // SW for tail
    for (size_t i = aligned_len; i < length; i++)
    {
        val ^= data[i];
        for (int b = 0; b < 8; b++)
            val = (val >> 1) ^ (0xEDB88320 & -(val & 1));
    }

    *crc = val;
    return true;
}

static uint32_t MessageCalculateCRC(bs_msg_buf_t *p_msg)
{
    uint32_t crc = 0;
    // Calculate CRC on everything EXCEPT the CRC field This includes: STX,
    // data_len, to_addr, from_addr, op,data[0..data_len-1]
    uint32_t crc_length = BS_MESSAGE_CRC_LEN(p_msg->data_len);

    CRC_HW((uint8_t *)p_msg, crc_length, 0xFFFFFFFF, &crc);
    return crc;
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
bool BS_UART_PeekRxPacket(bs_uart_t *p_bs_uart, bs_msg_buf_t **pp_packet,
                          BS_OP_t expected_op, uint32_t timeout_ms)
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

        // Check operation match and CRC (order optimized by
        // &&)
        if ((expected_op == BS_OP_ANY || packet_ptr->op == expected_op) &&
            MessageVerifyCRC(packet_ptr))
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

    // Any failure: timeout, bad CRC, wrong operation =
    // return NULL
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
    DRV_USART_ReadBufferAdd(p_bs_uart->huart, first_buffer,
                            sizeof(bs_msg_buf_t), &p_bs_uart->rxBufferHandle);
    // HAL_UARTEx_ReceiveToIdle_DMA(p_bs_uart->huart, (uint8_t *)first_buffer,
    // sizeof(bs_msg_buf_t));
}

// *****************************************************************************
// one UART byte time at 1Mbaud
void bs_delay_one_byte_time(void)
{
    volatile uint32_t cycles = 100;

    while (cycles--)
    {
        __NOP();
    }
}

// *****************************************************************************
// Send message function
void BS_UART_SendMessage(bs_uart_t *p_bs_uart)
{
    bs_msg_buf_t *tx_buffer = p_bs_uart->p_msg_buf;

    BS_USART_TE_Set(p_bs_uart);
    if (p_bs_uart->bs_usart_id == BS_UART_USART1_ID)
    {
        BS_SERCOM1_USART_Write();
    }
    else if (p_bs_uart->bs_usart_id == BS_UART_USART4_ID)
    {
        BS_SERCOM4_USART_Write();
    }
    else if (p_bs_uart->bs_usart_id == BS_UART_USART5_ID)
    {
        BS_SERCOM5_USART_Write();
    }

    MessageSetCRC(tx_buffer);
    uint32_t actual_length = BS_MESSAGE_LEN(tx_buffer->data_len);

    // Store the TX buffer handle for event handler comparison
    DRV_USART_WriteBufferAdd(p_bs_uart->huart, (void *)tx_buffer, actual_length,
                             &p_bs_uart->txBufferHandle);
}

// *****************************************************************************
void BS_UART_BuildMessage(bs_msg_buf_t *p_msg, BS_OP_t op, uint8_t to_addr,
                          uint8_t from_addr, uint8_t *data, uint8_t data_len)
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
        buffer_pos += snprintf(&buffer[buffer_pos], BUFFER_SIZE - buffer_pos,
                               "%02X,", byte_data[i]);

        // Print buffer when full or at end of data
        if (((i + 1) % MAX_HEX_PRINT == 0) || (i == size - 1))
        {
            buffer[buffer_pos] = '\0';
            printu("%s", buffer);
            buffer_pos = 0;
        }
    }

    printu("\n"); // Final newline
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

// *****************************************************************************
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
    printu("%02X>%s:", p_msg->from_addr, bs_op_to_string(p_msg->op));
    print_hex_data(&p_msg->data, p_msg->data_len);
}

// *****************************************************************************
void BS_UART_BlockWriteComplete(bs_uart_t *p_bs_uart)
{
    // while (!p_bs_uart->transmit_complete_fn())
    //     p_bs_uart->transmit_complete_fn();
}

// *****************************************************************************
static void usartEventHandler(DRV_USART_BUFFER_EVENT event,
                              DRV_USART_BUFFER_HANDLE bufferHandle,
                              uintptr_t context)
{
    bs_uart_t *p_bs_uart = (bs_uart_t *)context;

    switch (event)
    {
    case DRV_USART_BUFFER_EVENT_COMPLETE:
        // Determine TX vs RX by comparing buffer handles
        if (bufferHandle == p_bs_uart->txBufferHandle)
        {
            // TX Complete - clear TE pin
            BS_USART_TE_Clear(p_bs_uart);
        }
        else if (bufferHandle == p_bs_uart->rxBufferHandle)
        {
            TP0_Toggle();
            // RX Complete - process received data
            uint32_t current_buffer_index =
                (p_bs_uart->write_index - 1) & FIFO_MASK;
            bs_msg_buf_t *received_buffer =
                &p_bs_uart->buffers[current_buffer_index];

            if (received_buffer->stx == BS_MESSAGE_STX &&
                (received_buffer->to_addr == p_bs_uart->addr ||
                 received_buffer->to_addr == GLOBAL_ADDRESS) &&
                MessageVerifyCRC(received_buffer))
            {
                // Valid packet - signal semaphore
                BaseType_t xHigherPriorityTaskWoken = pdFALSE;
                xSemaphoreGiveFromISR(p_bs_uart->data_semaphore,
                                      &xHigherPriorityTaskWoken);
                portYIELD_FROM_ISR(xHigherPriorityTaskWoken);

                // Get next buffer and advance
                bs_msg_buf_t *next_buffer = GetNextWriteBuffer(p_bs_uart);
                DRV_USART_ReadBufferAdd(p_bs_uart->huart, next_buffer, 10,
                                        &p_bs_uart->rxBufferHandle);
            }
            else
            {
                // Bad packet - rewind and reuse buffer
                p_bs_uart->write_index = current_buffer_index;
                DRV_USART_ReadBufferAdd(p_bs_uart->huart, received_buffer, 10,
                                        &p_bs_uart->rxBufferHandle);
            }
        }
        break;

    case DRV_USART_BUFFER_EVENT_ERROR:
        if (bufferHandle == p_bs_uart->txBufferHandle)
        {
            // TX Error - clear TE pin
            BS_USART_TE_Clear(p_bs_uart);
        }
        else if (bufferHandle == p_bs_uart->rxBufferHandle)
        {
            // RX Error - restart with current buffer
            p_bs_uart->write_index = (p_bs_uart->write_index - 1) & FIFO_MASK;
            bs_msg_buf_t *current_buffer =
                &p_bs_uart->buffers[p_bs_uart->write_index];
            DRV_USART_ReadBufferAdd(p_bs_uart->huart, current_buffer, 10,
                                    &p_bs_uart->rxBufferHandle);
        }
        break;

    default:
        break;
    }
}

void CRC_Test(void)
{
    uint8_t test_data[] = {0x12, 0x34, 0x56, 0x78, 0x9a,
                           0xbc, 0xde, 0xf0, 0xff};
    uint32_t crc;

    int len = sizeof(test_data);

    // Software reference
    if (CRC_SW(test_data, len, 0xFFFFFFFF, &crc))
        printu("SW:  0x%08lX\n", crc ^ 0xFFFFFFFF);

    // Combine SW + DSU (first half SW, second half DSU)
    if (CRC_HW(test_data, len, 0xFFFFFFFF, &crc))
    {
        printu("HW:  0x%08lX\n", crc ^ 0xFFFFFFFF);
    }

    printu("\n\n");
}

void __attribute__((used)) SERCOM1_USART_InterruptHandlerTXC(void)
{
    SERCOM1_TE_A_Clear();

    SERCOM1_REGS->USART_INT.SERCOM_INTFLAG = SERCOM_USART_INT_INTFLAG_TXC_Msk;
    SERCOM1_REGS->USART_INT.SERCOM_INTENCLR = SERCOM_USART_INT_INTFLAG_TXC_Msk;
}

void __attribute__((used)) SERCOM4_USART_InterruptHandlerTXC(void)
{
    SERCOM4_TE_A_Clear();

    SERCOM4_REGS->USART_INT.SERCOM_INTFLAG = SERCOM_USART_INT_INTFLAG_TXC_Msk;
    SERCOM4_REGS->USART_INT.SERCOM_INTENCLR = SERCOM_USART_INT_INTFLAG_TXC_Msk;
}

void __attribute__((used)) SERCOM5_USART_InterruptHandlerTXC(void)
{
    SERCOM5_TE_A_Clear();

    SERCOM5_REGS->USART_INT.SERCOM_INTFLAG = SERCOM_USART_INT_INTFLAG_TXC_Msk;
    SERCOM5_REGS->USART_INT.SERCOM_INTENCLR = SERCOM_USART_INT_INTFLAG_TXC_Msk;
}

void BS_SERCOM1_USART_Write()
{
    SERCOM1_REGS->USART_INT.SERCOM_INTENSET =
        (uint8_t)SERCOM_USART_INT_INTFLAG_TXC_Msk;
}

void BS_SERCOM4_USART_Write()
{
    SERCOM4_REGS->USART_INT.SERCOM_INTENSET =
        (uint8_t)SERCOM_USART_INT_INTFLAG_TXC_Msk;
}

void BS_SERCOM5_USART_Write()
{
    SERCOM5_REGS->USART_INT.SERCOM_INTENSET =
        (uint8_t)SERCOM_USART_INT_INTFLAG_TXC_Msk;
}

// *****************************************************************************
void BS_USART_Initialize(void)
{
    CRC_Initialize();
    for (BS_UART_ID usart_id = 0; usart_id < BS_UART_MAX; usart_id++)
    {
        bs_uart_t *p_bs_uart = BS_UART_GetObject(usart_id);
        p_bs_uart->write_index = 0;
        p_bs_uart->read_index = 0;
        p_bs_uart->data_semaphore = xSemaphoreCreateCounting(FIFO_SIZE, 0);

        // Single client handle
        p_bs_uart->huart = DRV_USART_Open(usart_id, DRV_IO_INTENT_READWRITE);

        // Single event handler for both TX and RX
        DRV_USART_BufferEventHandlerSet(p_bs_uart->huart, usartEventHandler,
                                        (uintptr_t)p_bs_uart);

        // Start RX - store the buffer handle
        bs_msg_buf_t *first_buffer = GetNextWriteBuffer(p_bs_uart);
        DRV_USART_ReadBufferAdd(p_bs_uart->huart, first_buffer, 10,
                                &p_bs_uart->rxBufferHandle);
    }
}
