#ifndef _MASTER_H
#define _MASTER_H

#ifdef __cplusplus
extern "C" {
#endif

// *****************************************************************************
typedef enum
{
    MASTER_STATE_INIT = 0,
    MASTER_STATE_SERVICE_HOST,
    MASTER_STATE_DIAG,
} MASTER_STATES;

// *****************************************************************************
#define SLAVES_ADDRESS_START  0x1
#define MASTER_SERCOM_ID  BS_UART_USART1_ID
#define SLAVE_SERCOM_ID_START BS_UART_USART4_ID
#define NUMBER_OF_SLAVES 2

// *****************************************************************************
typedef struct
{
    bs_uart_t *p_bs_uart; // pointer to the BSC USART object
    MASTER_STATES state;
    int diag_counter;
    uint8_t test_count;
    int bs_count;
} MASTER_DATA;

// *****************************************************************************
void MASTER_Tasks(void *argument);

#ifdef __cplusplus
}
#endif

#endif /* _MASTER_H */

