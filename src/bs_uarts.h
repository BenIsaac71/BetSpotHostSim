#ifndef BS_UART_H
#define BS_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bs_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif


// *****************************************************************************
#define FIFO_SIZE 4
#define FIFO_MASK (FIFO_SIZE - 1)  // For power of 2 sizes

// *****************************************************************************
typedef enum
{
    BS_UART_USART1_ID,
    BS_UART_USART4_ID,
    BS_UART_USART5_ID,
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
    uint8_t                 addr;
    BS_UART_ID              bs_usart_id;
//    UART_HandleTypeDef      *huart;

    TE_PIN_FUNCTION         te_set[BS_USART_BANK_MAX];
    TE_PIN_FUNCTION         te_clr[BS_USART_BANK_MAX];

    bs_msg_buf_t            *p_msg_buf;         // Pointer to the transmit buffer

    // Simple buffer pool with semaphore protection
    bs_msg_buf_t            buffers[FIFO_SIZE]; // Fixed memory array
    volatile uint32_t       write_index;        // ISR writes here
    volatile uint32_t       read_index;         // App reads here
    SemaphoreHandle_t         data_semaphore;     // Counts available packets
    SemaphoreHandle_t         *semaphore_handle;  // Pointer to existing semaphore handle

    bs_msg_buf_t            *current_dma_buffer; 
} bs_uart_t;

// *****************************************************************************
bs_uart_t *BS_UART_GetObject(BS_UART_ID usart_id);

bool BS_UART_PeekRxPacket(bs_uart_t *p_bs_uart, bs_msg_buf_t **pp_packet, BS_OP_t expected_op, uint32_t timeout_ms);
void BS_UART_AdvanceRxPacket(bs_uart_t *p_bs_uart);

void BS_UART_SendMessage(bs_uart_t *p_bs_uart);
void BS_UART_BuildMessage(bs_msg_buf_t *p_msg, BS_OP_t op, uint8_t to_addr, uint8_t from_addr, uint8_t *data, uint8_t data_len);

void print_hex_data(const void *data, size_t size);
char *bs_op_to_string(BS_OP_t op);
char *bs_error_to_string(BS_ERROR_t error);
void BS_UART_PrintMessage(bs_msg_buf_t *p_msg);

void BS_UART_BeginReading(bs_uart_t *p_bs_uart);
void BS_UART_BlockWriteComplete(bs_uart_t *p_bs_uart);

void BS_USART_TE_Clear(BS_USART_BANK bank, uint8_t index);
void BS_USART_TE_Set(BS_USART_BANK bank, uint8_t index);

extern bs_uart_t bs_usart_objs[BS_UART_MAX];
#define MASTER_BS_UART &bs_usart_objs[BS_UART_USART2_ID]
#define SLAVE_BS_UART &bs_usart_objs[BS_UART_USART3_ID]


#ifdef __cplusplus
}
#endif

#endif // BS_UART_H
