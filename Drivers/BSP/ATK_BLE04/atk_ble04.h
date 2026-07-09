#ifndef __ATK_BLE04_H
#define __ATK_BLE04_H

#include <stdint.h>
#include "./SYSTEM/sys/sys.h"

#define ATK_BLE04_DEFAULT_BAUDRATE      115200U

void atk_ble04_init(uint32_t baudrate);
void atk_ble04_force_default_config(void);
HAL_StatusTypeDef atk_ble04_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms);
HAL_StatusTypeDef atk_ble04_send_string(const char *text, uint32_t timeout_ms);
uint8_t atk_ble04_is_connected(void);
uint8_t atk_ble04_read_byte(uint8_t *byte);
void atk_ble04_uart_rx_complete_callback(UART_HandleTypeDef *huart);
void atk_ble04_uart_error_callback(UART_HandleTypeDef *huart);

#endif
