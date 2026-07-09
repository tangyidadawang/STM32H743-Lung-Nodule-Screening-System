#include "atk_ble04.h"

#include <string.h>

#define ATK_BLE04_UART                         USART3
#define ATK_BLE04_UART_CLK_ENABLE()            do{ __HAL_RCC_USART3_CLK_ENABLE(); }while(0)
#define ATK_BLE04_UART_IRQn                    USART3_IRQn

#define ATK_BLE04_TX_GPIO_PORT                 GPIOB
#define ATK_BLE04_TX_GPIO_PIN                  GPIO_PIN_10
#define ATK_BLE04_TX_GPIO_AF                   GPIO_AF7_USART3
#define ATK_BLE04_TX_GPIO_CLK_ENABLE()         do{ __HAL_RCC_GPIOB_CLK_ENABLE(); }while(0)

#define ATK_BLE04_RX_GPIO_PORT                 GPIOB
#define ATK_BLE04_RX_GPIO_PIN                  GPIO_PIN_11
#define ATK_BLE04_RX_GPIO_AF                   GPIO_AF7_USART3
#define ATK_BLE04_RX_GPIO_CLK_ENABLE()         do{ __HAL_RCC_GPIOB_CLK_ENABLE(); }while(0)

#define ATK_BLE04_STA_GPIO_PORT                GPIOA
#define ATK_BLE04_STA_GPIO_PIN                 GPIO_PIN_4
#define ATK_BLE04_STA_GPIO_CLK_ENABLE()        do{ __HAL_RCC_GPIOA_CLK_ENABLE(); }while(0)
#define ATK_BLE04_STA_CONNECTED_LEVEL          GPIO_PIN_RESET

#define ATK_BLE04_RX_RING_SIZE                 256U

static UART_HandleTypeDef g_atk_ble04_uart_handle;
static uint8_t g_atk_ble04_rx_byte;
static uint8_t g_atk_ble04_rx_ring[ATK_BLE04_RX_RING_SIZE];
static volatile uint16_t g_atk_ble04_rx_head;
static volatile uint16_t g_atk_ble04_rx_tail;

static void atk_ble04_gpio_init(void);
static void atk_ble04_uart_reinit(uint32_t baudrate);
static void atk_ble04_send_config_cmd(const char *cmd, uint32_t wait_ms);
static void atk_ble04_ring_push(uint8_t byte);

void atk_ble04_init(uint32_t baudrate)
{
    atk_ble04_gpio_init();
    atk_ble04_uart_reinit(baudrate);
}

void atk_ble04_force_default_config(void)
{
    static const uint32_t bauds[] = {
        115200U, 9600U, 38400U, 57600U, 19200U, 230400U, 460800U
    };
    uint32_t i;

    /*
     * BLE04 keeps UART settings in flash.  If the module was configured by
     * previous tests, this sweep usually brings it back to the manual's
     * default 115200 8N1 without needing an external USB-TTL adapter.
     */
    for (i = 0U; i < (sizeof(bauds) / sizeof(bauds[0])); i++)
    {
        atk_ble04_uart_reinit(bauds[i]);
        HAL_Delay(80U);
        atk_ble04_send_config_cmd("+++atk", 120U);
        atk_ble04_send_config_cmd("AT+UART=10,0\r\n", 120U);
        atk_ble04_send_config_cmd("AT+UARTTIM=1\r\n", 80U);
        atk_ble04_send_config_cmd("AT+LINKLOG=1\r\n", 80U);
        atk_ble04_send_config_cmd("AT+ADV=1\r\n", 80U);
        atk_ble04_send_config_cmd("AT+RESET\r\n", 350U);
    }

    atk_ble04_uart_reinit(ATK_BLE04_DEFAULT_BAUDRATE);
    HAL_Delay(350U);
    atk_ble04_send_config_cmd("+++atk", 120U);
    atk_ble04_send_config_cmd("AT+UARTTIM=1\r\n", 80U);
    atk_ble04_send_config_cmd("AT+LINKLOG=1\r\n", 80U);
    atk_ble04_send_config_cmd("AT+ADV=1\r\n", 80U);
    atk_ble04_send_config_cmd("AT+ENTM\r\n", 100U);
}

static void atk_ble04_uart_reinit(uint32_t baudrate)
{
    if (g_atk_ble04_uart_handle.Instance == ATK_BLE04_UART)
    {
        (void)HAL_UART_AbortReceive_IT(&g_atk_ble04_uart_handle);
        (void)HAL_UART_DeInit(&g_atk_ble04_uart_handle);
    }

    g_atk_ble04_uart_handle.Instance = ATK_BLE04_UART;
    g_atk_ble04_uart_handle.Init.BaudRate = baudrate;
    g_atk_ble04_uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    g_atk_ble04_uart_handle.Init.StopBits = UART_STOPBITS_1;
    g_atk_ble04_uart_handle.Init.Parity = UART_PARITY_NONE;
    g_atk_ble04_uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    g_atk_ble04_uart_handle.Init.Mode = UART_MODE_TX_RX;
    g_atk_ble04_uart_handle.Init.OverSampling = UART_OVERSAMPLING_16;
    g_atk_ble04_uart_handle.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    g_atk_ble04_uart_handle.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    g_atk_ble04_uart_handle.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    (void)HAL_UART_Init(&g_atk_ble04_uart_handle);
    (void)HAL_UARTEx_SetTxFifoThreshold(&g_atk_ble04_uart_handle, UART_TXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_SetRxFifoThreshold(&g_atk_ble04_uart_handle, UART_RXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_DisableFifoMode(&g_atk_ble04_uart_handle);

    HAL_NVIC_SetPriority(ATK_BLE04_UART_IRQn, 7, 0);
    HAL_NVIC_EnableIRQ(ATK_BLE04_UART_IRQn);

    g_atk_ble04_rx_head = 0U;
    g_atk_ble04_rx_tail = 0U;
    (void)HAL_UART_Receive_IT(&g_atk_ble04_uart_handle, &g_atk_ble04_rx_byte, 1U);
}

HAL_StatusTypeDef atk_ble04_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms)
{
    if ((buf == NULL) || (len == 0U))
    {
        return HAL_ERROR;
    }

    return HAL_UART_Transmit(&g_atk_ble04_uart_handle, (uint8_t *)buf, len, timeout_ms);
}

HAL_StatusTypeDef atk_ble04_send_string(const char *text, uint32_t timeout_ms)
{
    size_t len;

    if (text == NULL)
    {
        return HAL_ERROR;
    }

    len = strlen(text);
    if ((len == 0U) || (len > 65535U))
    {
        return HAL_ERROR;
    }

    return atk_ble04_send((const uint8_t *)text, (uint16_t)len, timeout_ms);
}

uint8_t atk_ble04_is_connected(void)
{
    return (HAL_GPIO_ReadPin(ATK_BLE04_STA_GPIO_PORT, ATK_BLE04_STA_GPIO_PIN) ==
            ATK_BLE04_STA_CONNECTED_LEVEL) ? 1U : 0U;
}

uint8_t atk_ble04_read_byte(uint8_t *byte)
{
    uint16_t tail;

    if (byte == NULL)
    {
        return 0U;
    }

    tail = g_atk_ble04_rx_tail;
    if (tail == g_atk_ble04_rx_head)
    {
        return 0U;
    }

    *byte = g_atk_ble04_rx_ring[tail];
    tail++;
    if (tail >= ATK_BLE04_RX_RING_SIZE)
    {
        tail = 0U;
    }
    g_atk_ble04_rx_tail = tail;
    return 1U;
}

void atk_ble04_uart_rx_complete_callback(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != ATK_BLE04_UART))
    {
        return;
    }

    atk_ble04_ring_push(g_atk_ble04_rx_byte);
    (void)HAL_UART_Receive_IT(&g_atk_ble04_uart_handle, &g_atk_ble04_rx_byte, 1U);
}

void atk_ble04_uart_error_callback(UART_HandleTypeDef *huart)
{
    if ((huart == NULL) || (huart->Instance != ATK_BLE04_UART))
    {
        return;
    }

    (void)HAL_UART_AbortReceive_IT(&g_atk_ble04_uart_handle);
    (void)HAL_UART_Receive_IT(&g_atk_ble04_uart_handle, &g_atk_ble04_rx_byte, 1U);
}

void USART3_IRQHandler(void)
{
    HAL_UART_IRQHandler(&g_atk_ble04_uart_handle);
}

static void atk_ble04_gpio_init(void)
{
    GPIO_InitTypeDef gpio_init_struct;

    ATK_BLE04_UART_CLK_ENABLE();
    ATK_BLE04_TX_GPIO_CLK_ENABLE();
    ATK_BLE04_RX_GPIO_CLK_ENABLE();
    ATK_BLE04_STA_GPIO_CLK_ENABLE();

    gpio_init_struct.Pin = ATK_BLE04_TX_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_AF_PP;
    gpio_init_struct.Pull = GPIO_PULLUP;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init_struct.Alternate = ATK_BLE04_TX_GPIO_AF;
    HAL_GPIO_Init(ATK_BLE04_TX_GPIO_PORT, &gpio_init_struct);

    gpio_init_struct.Pin = ATK_BLE04_RX_GPIO_PIN;
    gpio_init_struct.Alternate = ATK_BLE04_RX_GPIO_AF;
    HAL_GPIO_Init(ATK_BLE04_RX_GPIO_PORT, &gpio_init_struct);

    gpio_init_struct.Pin = ATK_BLE04_STA_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_INPUT;
    gpio_init_struct.Pull = GPIO_PULLUP;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ATK_BLE04_STA_GPIO_PORT, &gpio_init_struct);
}

static void atk_ble04_send_config_cmd(const char *cmd, uint32_t wait_ms)
{
    if (cmd != NULL)
    {
        (void)atk_ble04_send_string(cmd, 100U);
    }
    HAL_Delay(wait_ms);
}

static void atk_ble04_ring_push(uint8_t byte)
{
    uint16_t next_head;

    next_head = (uint16_t)(g_atk_ble04_rx_head + 1U);
    if (next_head >= ATK_BLE04_RX_RING_SIZE)
    {
        next_head = 0U;
    }

    if (next_head == g_atk_ble04_rx_tail)
    {
        g_atk_ble04_rx_tail++;
        if (g_atk_ble04_rx_tail >= ATK_BLE04_RX_RING_SIZE)
        {
            g_atk_ble04_rx_tail = 0U;
        }
    }

    g_atk_ble04_rx_ring[g_atk_ble04_rx_head] = byte;
    g_atk_ble04_rx_head = next_head;
}
