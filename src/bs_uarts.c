#include "app.h"
#include "bs_protocol.h"
#include "driver/driver_common.h"
#include "driver/usart/drv_usart.h"
#include "interrupts.h"
#include "port/plib_port.h"
#include "string.h"
#include "peripheral/pac/plib_pac.h"

// *****************************************************************************
// Message buffer and FIFO definitions
static bs_msg_buf_t tx_msg_buf_master = {0};
static bs_msg_buf_t tx_msg_buf_slave[NUMBER_OF_SLAVES] = {0};

// *****************************************************************************
// BSC USART object initialization
static bs_uart_t bs_usart_objs[BS_UART_MAX] =
{
    {
        .addr = MASTER_ADDRESS,
        .bs_usart_id = MASTER_SERCOM_ID,
        .sercom_regs = SERCOM1_REGS,
        .te_pins = {SERCOM1_TE_A_PIN, SERCOM1_TE_B_PIN},
        .p_msg_buf = &tx_msg_buf_master,
    },
    {
        .addr = SLAVE_ADDRESS,
        .bs_usart_id = SLAVE_SERCOM_ID_START,
        .sercom_regs = SERCOM4_REGS,
        .te_pins = {SERCOM4_TE_A_PIN, SERCOM4_TE_B_PIN},
        .p_msg_buf = &tx_msg_buf_slave[0],
    },
    {
        .addr = SLAVE_ADDRESS + 1,
        .bs_usart_id = SLAVE_SERCOM_ID_START + 1,
        .sercom_regs = SERCOM5_REGS,
        .te_pins = {SERCOM5_TE_A_PIN, SERCOM5_TE_B_PIN},
        .p_msg_buf = &tx_msg_buf_slave[1],
    }
};

// *****************************************************************************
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
        if (p_bs_uart->bs_usart_id == BS_UART_USART1_ID)
        {
            SERCOM1_TE_ECHO_Set();
        }
    }
}

static inline void BS_USART_TE_Clear(bs_uart_t *p_bs_uart)
{
    if (p_bs_uart != NULL)
    {
        PORT_PinClear(p_bs_uart->te_pins[current_bank]);
        if (p_bs_uart->bs_usart_id == BS_UART_USART1_ID)
        {
            SERCOM1_TE_ECHO_Clear();
        }
    }
}

// *****************************************************************************
// Function to get the BSC USART object by ID
inline bs_uart_t *BS_UART_GetObject(BS_UART_ID usart_id)
{
    //assert if BS_UART_ID is out of range
    configASSERT(usart_id < BS_UART_MAX);
    return &bs_usart_objs[usart_id];
}

// *****************************************************************************
// Private CRC calculation functions
static void CRC_Initialize(void)
{
    PAC_PeripheralProtectSetup(PAC_PERIPHERAL_DSU, PAC_PROTECTION_CLEAR);
}

static bool CRC_SW(const uint8_t *data, size_t length, uint32_t seed,
                   uint32_t *crc)
{
    if (!crc)
        return false;
    uint32_t val = seed;
    for (size_t i = 0; i < length; i++)
    {
        val ^= data[i];
        for (int b = 0; b < 8; b++)
        {
            val = (val >> 1) ^ (0xEDB88320 & -(val & 1));
        }
    }
    *crc = val;
    return true;
}

// Data must be uint32_t aligned
static bool CRC_HW(const uint8_t *data, size_t length, uint32_t seed,
                   uint32_t *crc)
{
    if (!crc || !data)
        return false;
    uint32_t val = seed;
    size_t aligned_len = length & ~3; // Largest multiple of 4 <= length

    // DSU for aligned head
    if (aligned_len > 0)
    {
        if (!DSU_CRCCalculate((uint32_t)data, aligned_len, val, &val))
        {
            return false;
        }
    }

    // SW for tail
    for (size_t i = aligned_len; i < length; i++)
    {
        val ^= data[i];
        for (int b = 0; b < 8; b++)
        {
            val = (val >> 1) ^ (0xEDB88320 & -(val & 1));
        }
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

static bool MessageCheckCRC(bs_msg_buf_t *p_msg)
{
    // Calculate CRC
    uint32_t crc = MessageCalculateCRC(p_msg);

    // Check if the calculated CRC matches the stored CRC
    uint32_t *crc_location = (uint32_t *)&p_msg->data[p_msg->data_len];
    return (*crc_location == crc);
}

// *****************************************************************************
// Send message function
void BS_UART_SendMessage(bs_uart_t *p_bs_uart)
{
    // calculate CRC
    bs_msg_buf_t *p_msg = p_bs_uart->p_msg_buf;
    MessageSetCRC(p_msg);

    // Set TE pin
    BS_USART_TE_Set(p_bs_uart);

    // Send the message
    DRV_USART_WriteBufferAdd(p_bs_uart->huart, (void *)p_msg, BS_MESSAGE_LEN(p_msg->data_len), &p_bs_uart->txBufferHandle);
    __NOP();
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
    printu("%02X>%02X:%s:", p_msg->from_addr, p_msg->to_addr, bs_op_to_string(p_msg->op));
    print_hex_data(&p_msg->data, p_msg->data_len);
}

// *****************************************************************************
void BS_UART_BlockWriteComplete(bs_uart_t *p_bs_uart)
{
    xSemaphoreTake(p_bs_uart->tx_complete_semaphore, portMAX_DELAY);
}

static inline uint32_t fifo_count(bs_uart_t *p_bs_uart)
{
    return (p_bs_uart->write_index - p_bs_uart->read_index + FIFO_MASK) & FIFO_MASK;
}

// *****************************************************************************
void BS_UART_AdvanceRxPacket(bs_uart_t *p_bs_uart)
{
    if (fifo_count(p_bs_uart) == 0)
    {
        printu("FIFO UNDERRUN:\n");
        return; // Do NOT advance read_index if FIFO is empty
    }
    p_bs_uart->read_index = (p_bs_uart->read_index + 1) & FIFO_MASK;
}

// *****************************************************************************
bool BS_UART_PeekRxPacket(bs_uart_t *p_bs_uart, bs_msg_buf_t **pp_msg, BS_OP_t expected_op, uint32_t timeout_ms)
{
    if (!p_bs_uart || !pp_msg)
        return false;

    // Check if FIFO is empty
    if (fifo_count(p_bs_uart) < 1)
        xSemaphoreTake(p_bs_uart->rx_complete_semaphore, timeout_ms);

    // After possible wait, check again
    if (fifo_count(p_bs_uart) > 0)
    {
        bs_msg_buf_t *packet_ptr = &p_bs_uart->rx_buffers[p_bs_uart->read_index];
        if (((expected_op == BS_OP_ANY) || (packet_ptr->op == expected_op)) &&
                (MessageCheckCRC(packet_ptr)))
        {
            *pp_msg = packet_ptr;
            return true;
        }
        BS_UART_AdvanceRxPacket(p_bs_uart);
    }

    *pp_msg = NULL;
    return false;
}

bool BS_UART_WaitRxPacket(bs_uart_t *p_bs_uart, bs_msg_buf_t **pp_msg, BS_OP_t expected_op, uint32_t timeout_ms)
{
    if (!p_bs_uart || !pp_msg)
        return false;

    if (xSemaphoreTake(p_bs_uart->rx_complete_semaphore, timeout_ms) == pdTRUE)
    {
        bs_msg_buf_t *packet_ptr = &p_bs_uart->rx_buffers[p_bs_uart->read_index];
        if (((expected_op == BS_OP_ANY) || (packet_ptr->op == expected_op)) &&
                (MessageCheckCRC(packet_ptr)))
        {
            *pp_msg = packet_ptr;
            return true;
        }
        BS_UART_AdvanceRxPacket(p_bs_uart);
    }

    *pp_msg = NULL;
    return false;
}


// *****************************************************************************
static bs_msg_buf_t *GetNextWriteBuffer(bs_uart_t *p_bs_uart)
{
    uint32_t next_write = (p_bs_uart->write_index + 1) & FIFO_MASK;
    if (next_write == p_bs_uart->read_index)
    {
        printu("FIFO OVERFLOW:\n");
        uint32_t prev_write = (p_bs_uart->write_index - 1) & FIFO_MASK;
        return &p_bs_uart->rx_buffers[prev_write]; // reuse the last buffer
    }

    bs_msg_buf_t *buffer = &p_bs_uart->rx_buffers[p_bs_uart->write_index];
    p_bs_uart->write_index = next_write;
    return buffer;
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
        if (bufferHandle == p_bs_uart->rxBufferHandle)
        {

            // int bytes_received = DRV_USART_BufferCompletedBytesGet(p_bs_uart->rxBufferHandle); //This only work for usart interrupt mode
            int bytes_received = DMAC_ChannelGetTransferredCount(DRV_USART_RCV_DMA_CH_IDX0 + p_bs_uart->bs_usart_id); // assumes channels are in order

            //  Check if the last received buffer is valid
            uint32_t current_buffer_index = (p_bs_uart->write_index - 1) & FIFO_MASK;
            bs_msg_buf_t *p_msg = &p_bs_uart->rx_buffers[current_buffer_index];
            if (
                (p_msg->stx == BS_MESSAGE_STX) &&
                ((p_msg->to_addr == p_bs_uart->addr) || (p_msg->to_addr == GLOBAL_ADDRESS)) &&
                ((bytes_received == BS_MESSAGE_LEN(p_msg->data_len)) || (bytes_received == BS_MESSAGE_LEN(p_msg->data_len) - 1)) // DMA hw can report n or n -1 when xfer aborted
            )
            {
                // Valid packet, get next buffer to store new read
                bs_msg_buf_t *next_buffer = GetNextWriteBuffer(p_bs_uart);
                DRV_USART_ReadBufferAdd(p_bs_uart->huart, next_buffer, sizeof(bs_msg_buf_t), &p_bs_uart->rxBufferHandle);

                // Signal valid packet to the application
                BaseType_t xHigherPriorityTaskWoken = pdFALSE;
                xSemaphoreGiveFromISR(p_bs_uart->rx_complete_semaphore,
                                      &xHigherPriorityTaskWoken);
                portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
            }
            else
            {
                // invalid packet, reuse the current buffer for next read
                DRV_USART_ReadBufferAdd(p_bs_uart->huart, p_msg, sizeof(bs_msg_buf_t), &p_bs_uart->rxBufferHandle);
            }
        }
        else
        {
            __NOP(); // TX Complete - do nothing, handled by ISR
        }
        break;

    case DRV_USART_BUFFER_EVENT_ERROR:
        if (bufferHandle == p_bs_uart->rxBufferHandle)
        {
            // RX Error - restart with current buffer
            p_bs_uart->write_index = (p_bs_uart->write_index - 1) & FIFO_MASK;
            bs_msg_buf_t *current_buffer = &p_bs_uart->rx_buffers[p_bs_uart->write_index];
            DRV_USART_ReadBufferAdd(p_bs_uart->huart, current_buffer, sizeof(bs_msg_buf_t), &p_bs_uart->rxBufferHandle);
        }
        break;

    default:
        __NOP();
        break;
    }
}

void CRC_Test(void)
{
    static uint8_t test_data[60] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    static int len = sizeof(test_data) - 4;

    printu("Len:%d, Data:", len);
    print_hex_data(test_data, len);

    uint32_t crc;

    TP0_Set();
    if (CRC_SW(test_data, len, 0xFFFFFFFF, &crc))
    {
        printu("SW:  0x%08lX\n", crc ^ 0xFFFFFFFF);
    }
    TP0_Clear();

    // Combine SW + DSU (first half SW, second half DSU)
    TP1_Set();
    if (CRC_HW(test_data, len, 0xFFFFFFFF, &crc))
    {
        printu("HW:  0x%08lX\n", crc ^ 0xFFFFFFFF);
    }
    TP1_Clear();

    test_data[0]++;
    len = sizeof(test_data) - 4 + (test_data[0] & 0x03); // Make sure length is not a multiple of 4

    printu("\n\n");
}

// *****************************************************************************
// Timer based IDLE detection handlers for USARTS
static void SERCOM_USART_IdleHandler(bs_uart_t *p_bs_uart)
{
    TP3_Set();
    // call event handler to signal read complete and restart next read
    usartEventHandler(DRV_USART_BUFFER_EVENT_COMPLETE, p_bs_uart->rxBufferHandle, (uintptr_t)p_bs_uart);

    // abort the outstanding read
    DRV_USART_ReadAbort(p_bs_uart->huart);
    TP3_Clear();
}

static void SERCOM_USART1_IdleHandler(TC_TIMER_STATUS status, uintptr_t context)
{
    SERCOM_USART_IdleHandler((bs_uart_t *)context);
}
#ifndef MASTER_ONLY
static void SERCOM_USART4_IdleHandler(TC_TIMER_STATUS status, uintptr_t context)
{
    SERCOM_USART_IdleHandler((bs_uart_t *)context);
}
static void SERCOM_USART5_IdleHandler(TC_TIMER_STATUS status, uintptr_t context)
{
    SERCOM_USART_IdleHandler((bs_uart_t *)context);
}
#endif

// *****************************************************************************
// TXC interrupt handlers for SERCOM USARTS
static void inline SERCOM_USART_InterruptHandlerTXC(bs_uart_t *p_bs_uart)
{
    // Clear the TXC interrupt flag
    p_bs_uart->sercom_regs->USART_INT.SERCOM_INTFLAG = SERCOM_USART_INT_INTFLAG_TXC_Msk;

    // Clear the TE pin
    BS_USART_TE_Clear(p_bs_uart);

    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xSemaphoreGiveFromISR(
        p_bs_uart->tx_complete_semaphore,
        &xHigherPriorityTaskWoken);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

void SERCOM1_USART_InterruptHandlerTXC(void)
{
    SERCOM_USART_InterruptHandlerTXC(&bs_usart_objs[BS_UART_USART1_ID]);
}
void SERCOM4_USART_InterruptHandlerTXC(void)
{
    SERCOM_USART_InterruptHandlerTXC(&bs_usart_objs[BS_UART_USART4_ID]);
}
void SERCOM5_USART_InterruptHandlerTXC(void)
{
    SERCOM_USART_InterruptHandlerTXC(&bs_usart_objs[BS_UART_USART5_ID]);
}

// *****************************************************************************
// RXC interrupt handlers for SERCOM USARTS
void SERCOM1_USART_InterruptHandlerRXC(void)
{
    TP0_Set();
    TC1_TimerStart();
    TP0_Clear();
}

void SERCOM4_USART_InterruptHandlerRXC(void)
{
    TP1_Set();
    TC4_TimerStart();
    TP1_Set();
}
void SERCOM5_USART_InterruptHandlerRXC(void)
{
    TP2_Set();
    TC5_TimerStart();
    TP2_Clear();
}

// *****************************************************************************
void BS_USART_Initialize(void)
{
    CRC_Initialize();

    // Timer callbacks for idle handlers
    TC1_TimerCallbackRegister(SERCOM_USART1_IdleHandler, (uintptr_t)BS_UART_GetObject(BS_UART_USART1_ID));
#ifndef MASTER_ONLY
    TC4_TimerCallbackRegister(SERCOM_USART4_IdleHandler, (uintptr_t)BS_UART_GetObject(BS_UART_USART4_ID));
    TC5_TimerCallbackRegister(SERCOM_USART5_IdleHandler, (uintptr_t)BS_UART_GetObject(BS_UART_USART5_ID));
#endif
    for (BS_UART_ID usart_id = 0; usart_id < BS_UART_MAX; usart_id++)
    {
#ifdef MASTER_ONLY
        if (usart_id != MASTER_SERCOM_ID)
            continue;
#endif
        bs_uart_t *p_bs_uart = BS_UART_GetObject(usart_id);
        
        p_bs_uart->rx_complete_semaphore = xSemaphoreCreateBinary();
        assert(p_bs_uart->rx_complete_semaphore != NULL);
        
        p_bs_uart->tx_complete_semaphore = xSemaphoreCreateBinary();
        assert(p_bs_uart->tx_complete_semaphore != NULL);

        // Single client handle
        p_bs_uart->huart = DRV_USART_Open(usart_id, DRV_IO_INTENT_READWRITE);

        // Single event handler for both TX and RX
        DRV_USART_BufferEventHandlerSet(p_bs_uart->huart, usartEventHandler, (uintptr_t)p_bs_uart);

        // Enable RX interrupt for idle detection on data is received over dma
        p_bs_uart->sercom_regs->USART_INT.SERCOM_INTENSET = (uint8_t)SERCOM_USART_INT_INTFLAG_RXC_Msk;

        // enable TX complete interrupt
        p_bs_uart->sercom_regs->USART_INT.SERCOM_INTENSET = (uint8_t)SERCOM_USART_INT_INTFLAG_TXC_Msk;

        // Start RX - store the buffer handle
        bs_msg_buf_t *first_buffer = GetNextWriteBuffer(p_bs_uart);
        DRV_USART_ReadBufferAdd(p_bs_uart->huart, first_buffer, sizeof(bs_msg_buf_t), &p_bs_uart->rxBufferHandle);
    }
}
