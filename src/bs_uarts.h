#ifndef BS_UART_H
#define BS_UART_H

// *****************************************************************************
#include "bs_protocol.h"
#include "definitions.h"
#include "driver/usart/src/drv_usart_local.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// *****************************************************************************
#define FIFO_SIZE 4
#define FIFO_MASK (FIFO_SIZE - 1) // For power of 2 sizes

// *****************************************************************************
typedef enum
{
    BS_UART_USART1_ID = DRV_USART_INDEX_0, // USART1
    BS_UART_USART4_ID = DRV_USART_INDEX_1, // USART4
    BS_UART_USART5_ID = DRV_USART_INDEX_2, // USART5
    BS_UART_MAX
} BS_UART_ID;

// *****************************************************************************
typedef enum
{
    BS_USART_BANK_A,
    BS_USART_BANK_B,
    BS_USART_BANK_MAX
} BS_USART_BANK;

// *****************************************************************************
// Function pointer for TE pin operations
typedef void (*TE_PIN_FUNCTION)(void);

// *****************************************************************************
// BSC USART object structuretypedef struct
typedef struct
{
    // just for identification
    BS_UART_ID bs_usart_id;

    // device address
    uint8_t addr;

    // handle to SERCOM driver
    DRV_HANDLE huart;
    // SERCOM peripheral base address address
    sercom_registers_t *sercom_regs;

    // TE pin control functions [BANK_A, BANK_B]
    PORT_PIN te_pins[BS_USART_BANK_MAX];

    // transmit message buffer
    bs_msg_buf_t *p_msg_buf;

    // FIFO members
    bs_msg_buf_t rx_buffers[FIFO_SIZE] __ALIGNED(4);
    volatile uint32_t write_index;
    volatile uint32_t read_index;

    // Counting semaphore for RX data availability
    SemaphoreHandle_t data_semaphore;

    // Binary semaphore for TX complete
    SemaphoreHandle_t tx_complete_semaphore;

    // Buffer handles for RX and TX
    DRV_USART_BUFFER_HANDLE rxBufferHandle;
    DRV_USART_BUFFER_HANDLE txBufferHandle;

} bs_uart_t;

// *****************************************************************************
bs_uart_t *BS_UART_GetObject(BS_UART_ID usart_id);

bool BS_UART_PeekRxPacket(bs_uart_t *p_bs_uart, bs_msg_buf_t **pp_packet,
                          BS_OP_t expected_op, uint32_t timeout_ms);
void BS_UART_AdvanceRxPacket(bs_uart_t *p_bs_uart);

void BS_UART_SendMessage(bs_uart_t *p_bs_uart);
void BS_UART_BuildMessage(bs_msg_buf_t *p_msg, BS_OP_t op, uint8_t to_addr,
                          uint8_t from_addr, uint8_t *data, uint8_t data_len);

void print_hex_data(const void *data, size_t size);
char *bs_op_to_string(BS_OP_t op);
char *bs_error_to_string(BS_ERROR_t error);
void BS_UART_PrintMessage(bs_msg_buf_t *p_msg);

void BS_UART_BlockWriteComplete(bs_uart_t *p_bs_uart);

void BS_USART_Initialize(void);

#endif // BS_UART_H
