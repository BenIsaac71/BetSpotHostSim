#ifndef BS_UART_H
#define BS_UART_H

// *****************************************************************************
#include "bs_protocol.h"
#include "definitions.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// *****************************************************************************
#define FIFO_SIZE 4
#define FIFO_MASK (FIFO_SIZE - 1) // For power of 2 sizes

// *****************************************************************************
typedef enum {
  BS_UART_USART1_ID = DRV_USART_INDEX_0,    //USART1
  BS_UART_USART4_ID = DRV_USART_INDEX_1,    //USART4
  BS_UART_USART5_ID = DRV_USART_INDEX_2,    //USART5
  BS_UART_MAX
} BS_UART_ID;

// *****************************************************************************
typedef enum {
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
    uint8_t addr;
    BS_UART_ID bs_usart_id;
    DRV_HANDLE huart;
    
    PORT_PIN te_pins[2];    // [BANK_A, BANK_B]
    bool (*transmit_complete_fn)(void);
    
    bs_msg_buf_t *p_msg_buf;
    SemaphoreHandle_t *semaphore_handle;
    
    // FIFO members
    bs_msg_buf_t buffers[FIFO_SIZE]     __ALIGNED(4);
    volatile uint32_t write_index;
    volatile uint32_t read_index;
    SemaphoreHandle_t data_semaphore;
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

void BS_UART_BeginReading(bs_uart_t *p_bs_uart);
void BS_UART_BlockWriteComplete(bs_uart_t *p_bs_uart);

void BS_USART_Initialize(void);

#ifdef __cplusplus
}
#endif

#endif // BS_UART_H
