#ifndef __TACTILE_SENSOR_H
#define __TACTILE_SENSOR_H

#include <stdint.h>
#include "./SYSTEM/sys/sys.h"

/* Current hardware uses the sensor vendor's TTL bridge module on USART2. */

/*
 * 当前工程使用传感器四线直连 IIC：
 * V=3.3V, G=GND, T=SCL, R=SDA。
 *
 * 阿波罗 H743 V2 开发板已有一组板级软件 IIC 总线：
 * PH4=IIC_SCL, PH5=IIC_SDA。该总线在开发板上带 4.7k 上拉，
 * 传感器板也自带 4.7k 上拉，所以两根信号线必须按 IIC 开漏方式使用。
 *
 * 如果以后重新使用 I2C 转 TTL 串口控制模块，再把本宏改为 1U。
 */
#define TACTILE_SENSOR_USE_UART_MODULE      1U

#define TACTILE_SENSOR_ADDR_7BIT            0x2DU
/* 有些资料会把 8bit 地址字节写成“设备地址”，现场自动兼容 0x2D>>1。 */
#define TACTILE_SENSOR_ADDR_ALT_7BIT        (TACTILE_SENSOR_ADDR_7BIT >> 1)
#define TACTILE_SENSOR_REG_FRAME            0x00U
#define TACTILE_SENSOR_I2C_MAX_HZ           400000UL
#define TACTILE_SENSOR_I2C_FRAME_RATE_HZ    15U

#define TACTILE_SENSOR_COL_COUNT            12U
#define TACTILE_SENSOR_ROW_COUNT            8U
#define TACTILE_SENSOR_POINT_COUNT          (TACTILE_SENSOR_COL_COUNT * TACTILE_SENSOR_ROW_COUNT)

#define TACTILE_SENSOR_UART_BAUDRATE        115200UL
#define TACTILE_SENSOR_UART_FRAME_RATE_HZ   15U
#define TACTILE_SENSOR_FRAME_PERIOD_MS      67U
#define TACTILE_SENSOR_UART_FRAME_LEN       104U
#define TACTILE_SENSOR_UART_DATA_OFFSET     6U
#define TACTILE_SENSOR_UART_DATA_LEN        TACTILE_SENSOR_POINT_COUNT
#define TACTILE_SENSOR_UART_HEADER0         0xA5U
#define TACTILE_SENSOR_UART_HEADER1         0x5AU
#define TACTILE_SENSOR_UART_FRAME_TYPE      0x01U
#define TACTILE_SENSOR_UART_PACKET_TYPE     0x01U
#define TACTILE_SENSOR_UART_PAYLOAD_LEN     (TACTILE_SENSOR_UART_FRAME_LEN - 2U)
#define TACTILE_SENSOR_READ_TIMEOUT_MS      120U

void tactile_sensor_init(void);
uint8_t tactile_sensor_probe(void);
uint8_t tactile_sensor_i2c_active_addr(void);
uint8_t tactile_sensor_read_frame(uint8_t *buf, uint16_t len);
#if TACTILE_SENSOR_USE_UART_MODULE
void tactile_sensor_uart_rx_complete_callback(UART_HandleTypeDef *huart);
void tactile_sensor_uart_error_callback(UART_HandleTypeDef *huart);
#endif

#endif
