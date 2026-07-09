#ifndef __SYN6288_H
#define __SYN6288_H

#include <stdint.h>
#include "./SYSTEM/sys/sys.h"

/* Hardware allocation:
 *   SYN6288 voice module primary: UART4, PC10(TX) / PC11(RX), 9600 8N1.
 *   SYN6288 TX mirror for old wiring: USART6, PC6(TX) -> SYN6288_RXD.
 *   ATK MODULE / BLE04:   USART3, PB10(TX) / PB11(RX), via P8.
 * Do not connect SYN6288 to PB10/PB11; those pins are reserved for BLE04.
 * Keep USART1 PA9/PA10 for USB-UART printf/debug logs.
 */
#define SYN6288_DEFAULT_BAUDRATE        9600U
#define SYN6288_TEXT_ENCODING_GBK       0x01U
#define SYN6288_STATUS_RX_OK            0x41U
#define SYN6288_STATUS_RX_FAIL          0x45U
#define SYN6288_STATUS_BUSY             0x4EU
#define SYN6288_STATUS_IDLE             0x4FU

void syn6288_init(uint32_t baudrate);
HAL_StatusTypeDef syn6288_speak_gbk(const uint8_t *gbk, uint16_t len, uint32_t timeout_ms);
HAL_StatusTypeDef syn6288_query_status(uint8_t *status, uint32_t timeout_ms);
HAL_StatusTypeDef syn6288_set_baudrate(uint32_t baudrate);
HAL_StatusTypeDef syn6288_stop(uint32_t timeout_ms);
HAL_StatusTypeDef syn6288_resume(uint32_t timeout_ms);
void syn6288_uart_rx_complete_callback(UART_HandleTypeDef *huart);
void syn6288_uart_error_callback(UART_HandleTypeDef *huart);

#endif
