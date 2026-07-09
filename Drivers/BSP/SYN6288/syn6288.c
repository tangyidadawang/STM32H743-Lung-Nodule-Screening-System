#include "syn6288.h"

#include <string.h>

/*
 * SYN6288 is intentionally kept off USART3.
 *
 * Apollo V2 routes USART3 PB10/PB11 to COM3 or ATK MODULE through jumper P8.
 * The ATK-BLE04 module needs that path exclusively:
 *   PB10 / USART3_TX -> GBC_RX / BLE04_RXD
 *   PB11 / USART3_RX <- GBC_TX / BLE04_TXD
 *
 * Voice module wiring used by this project:
 *   Primary path:
 *     PC10 / UART4_TX -> SYN6288_RXD
 *     PC11 / UART4_RX <- SYN6288_TXD
 *   Compatibility TX mirror:
 *     PC6  / USART6_TX -> SYN6288_RXD
 *
 * USART1 PA9/PA10 is kept for USB-UART printf/debug logs.
 * USART2 PA2/PA3 is kept for the tactile sensor.
 * USART3 PB10/PB11 is kept for ATK MODULE / BLE04 through jumper P8.
 *
 * PC10/PC11 are routed to the main IO headers and are easier to wire than
 * PC6/PC7 on the OLED/CAMERA connector.  They are also SDIO D2/D3 pins, so do
 * not use the TF card SDIO interface at the same time as this UART4 voice path.
 * The USART6 mirror keeps old PC6 wiring usable for one-way speech output.
 */
#define SYN6288_UART                    UART4
#define SYN6288_UART_CLK_ENABLE()       do{ __HAL_RCC_UART4_CLK_ENABLE(); }while(0)
#define SYN6288_UART_IRQn               UART4_IRQn

#define SYN6288_TX_GPIO_PORT            GPIOC
#define SYN6288_TX_GPIO_PIN             GPIO_PIN_10
#define SYN6288_TX_GPIO_AF              GPIO_AF8_UART4
#define SYN6288_TX_GPIO_CLK_ENABLE()    do{ __HAL_RCC_GPIOC_CLK_ENABLE(); }while(0)

#define SYN6288_RX_GPIO_PORT            GPIOC
#define SYN6288_RX_GPIO_PIN             GPIO_PIN_11
#define SYN6288_RX_GPIO_AF              GPIO_AF8_UART4
#define SYN6288_RX_GPIO_CLK_ENABLE()    do{ __HAL_RCC_GPIOC_CLK_ENABLE(); }while(0)

#define SYN6288_MIRROR_USART6_ENABLE    1U

#if (SYN6288_MIRROR_USART6_ENABLE != 0U)
#define SYN6288_MIRROR_UART                  USART6
#define SYN6288_MIRROR_UART_CLK_ENABLE()     do{ __HAL_RCC_USART6_CLK_ENABLE(); }while(0)
#define SYN6288_MIRROR_TX_GPIO_PORT          GPIOC
#define SYN6288_MIRROR_TX_GPIO_PIN           GPIO_PIN_6
#define SYN6288_MIRROR_TX_GPIO_AF            GPIO_AF7_USART6
#define SYN6288_MIRROR_TX_GPIO_CLK_ENABLE()  do{ __HAL_RCC_GPIOC_CLK_ENABLE(); }while(0)
static UART_HandleTypeDef g_syn6288_mirror_uart_handle;
static void syn6288_mirror_uart_gpio_init(void);
static void syn6288_mirror_uart_init(uint32_t baudrate);
#endif

static const uint8_t g_syn6288_query_cmd[] = {0xFD, 0x00, 0x02, 0x21, 0xDE};
static const uint8_t g_syn6288_stop_cmd[] = {0xFD, 0x00, 0x02, 0x02, 0xFD};
static const uint8_t g_syn6288_resume_cmd[] = {0xFD, 0x00, 0x02, 0x04, 0xFB};

static UART_HandleTypeDef g_syn6288_uart_handle;
static volatile uint8_t g_syn6288_rx_byte;
static volatile uint8_t g_syn6288_last_status;
static volatile uint8_t g_syn6288_has_status;

static void syn6288_uart_gpio_init(void);
static HAL_StatusTypeDef syn6288_send_cmd(const uint8_t *buf, uint16_t len, uint32_t timeout_ms);
static uint8_t syn6288_status_is_valid(uint8_t status);

static void syn6288_uart_gpio_init(void)
{
    GPIO_InitTypeDef gpio_init_struct;

    SYN6288_UART_CLK_ENABLE();
    SYN6288_TX_GPIO_CLK_ENABLE();
    SYN6288_RX_GPIO_CLK_ENABLE();

    gpio_init_struct.Pin = SYN6288_TX_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_AF_PP;
    gpio_init_struct.Pull = GPIO_PULLUP;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init_struct.Alternate = SYN6288_TX_GPIO_AF;
    HAL_GPIO_Init(SYN6288_TX_GPIO_PORT, &gpio_init_struct);

    gpio_init_struct.Pin = SYN6288_RX_GPIO_PIN;
    gpio_init_struct.Alternate = SYN6288_RX_GPIO_AF;
    HAL_GPIO_Init(SYN6288_RX_GPIO_PORT, &gpio_init_struct);
}

#if (SYN6288_MIRROR_USART6_ENABLE != 0U)
static void syn6288_mirror_uart_gpio_init(void)
{
    GPIO_InitTypeDef gpio_init_struct;

    SYN6288_MIRROR_UART_CLK_ENABLE();
    SYN6288_MIRROR_TX_GPIO_CLK_ENABLE();

    gpio_init_struct.Pin = SYN6288_MIRROR_TX_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_AF_PP;
    gpio_init_struct.Pull = GPIO_PULLUP;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init_struct.Alternate = SYN6288_MIRROR_TX_GPIO_AF;
    HAL_GPIO_Init(SYN6288_MIRROR_TX_GPIO_PORT, &gpio_init_struct);
}

static void syn6288_mirror_uart_init(uint32_t baudrate)
{
    syn6288_mirror_uart_gpio_init();

    g_syn6288_mirror_uart_handle.Instance = SYN6288_MIRROR_UART;
    g_syn6288_mirror_uart_handle.Init.BaudRate = baudrate;
    g_syn6288_mirror_uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    g_syn6288_mirror_uart_handle.Init.StopBits = UART_STOPBITS_1;
    g_syn6288_mirror_uart_handle.Init.Parity = UART_PARITY_NONE;
    g_syn6288_mirror_uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    g_syn6288_mirror_uart_handle.Init.Mode = UART_MODE_TX;
    g_syn6288_mirror_uart_handle.Init.OverSampling = UART_OVERSAMPLING_16;
    g_syn6288_mirror_uart_handle.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    g_syn6288_mirror_uart_handle.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    g_syn6288_mirror_uart_handle.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    (void)HAL_UART_Init(&g_syn6288_mirror_uart_handle);
    (void)HAL_UARTEx_SetTxFifoThreshold(&g_syn6288_mirror_uart_handle, UART_TXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_DisableFifoMode(&g_syn6288_mirror_uart_handle);
}
#endif

void syn6288_init(uint32_t baudrate)
{
    syn6288_uart_gpio_init();

    g_syn6288_uart_handle.Instance = SYN6288_UART;
    g_syn6288_uart_handle.Init.BaudRate = baudrate;
    g_syn6288_uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    g_syn6288_uart_handle.Init.StopBits = UART_STOPBITS_1;
    g_syn6288_uart_handle.Init.Parity = UART_PARITY_NONE;
    g_syn6288_uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    g_syn6288_uart_handle.Init.Mode = UART_MODE_TX_RX;
    g_syn6288_uart_handle.Init.OverSampling = UART_OVERSAMPLING_16;
    g_syn6288_uart_handle.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    g_syn6288_uart_handle.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    g_syn6288_uart_handle.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    (void)HAL_UART_Init(&g_syn6288_uart_handle);
    (void)HAL_UARTEx_SetTxFifoThreshold(&g_syn6288_uart_handle, UART_TXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_SetRxFifoThreshold(&g_syn6288_uart_handle, UART_RXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_DisableFifoMode(&g_syn6288_uart_handle);

    HAL_NVIC_SetPriority(SYN6288_UART_IRQn, 7, 0);
    HAL_NVIC_EnableIRQ(SYN6288_UART_IRQn);

    g_syn6288_has_status = 0U;
    g_syn6288_last_status = 0U;
    (void)HAL_UART_Receive_IT(&g_syn6288_uart_handle, (uint8_t *)&g_syn6288_rx_byte, 1U);

#if (SYN6288_MIRROR_USART6_ENABLE != 0U)
    syn6288_mirror_uart_init(baudrate);
#endif
}

static HAL_StatusTypeDef syn6288_send_cmd(const uint8_t *buf, uint16_t len, uint32_t timeout_ms)
{
    HAL_StatusTypeDef primary_status;
#if (SYN6288_MIRROR_USART6_ENABLE != 0U)
    HAL_StatusTypeDef mirror_status;
#endif

    if ((buf == NULL) || (len == 0U))
    {
        return HAL_ERROR;
    }

    primary_status = HAL_UART_Transmit(&g_syn6288_uart_handle, (uint8_t *)buf, len, timeout_ms);

#if (SYN6288_MIRROR_USART6_ENABLE != 0U)
    mirror_status = HAL_UART_Transmit(&g_syn6288_mirror_uart_handle, (uint8_t *)buf, len, timeout_ms);
    if ((primary_status == HAL_OK) || (mirror_status == HAL_OK))
    {
        return HAL_OK;
    }
#endif

    return primary_status;
}

static uint8_t syn6288_status_is_valid(uint8_t status)
{
    return ((status == SYN6288_STATUS_RX_OK) ||
            (status == SYN6288_STATUS_RX_FAIL) ||
            (status == SYN6288_STATUS_BUSY) ||
            (status == SYN6288_STATUS_IDLE)) ? 1U : 0U;
}

HAL_StatusTypeDef syn6288_speak_gbk(const uint8_t *gbk, uint16_t len, uint32_t timeout_ms)
{
    uint8_t frame[6U + 96U];
    uint16_t payload_len;
    uint16_t i;

    if ((gbk == NULL) || (len == 0U) || (len > 96U))
    {
        return HAL_ERROR;
    }

    payload_len = (uint16_t)(len + 3U);
    frame[0] = 0xFD;
    frame[1] = (uint8_t)(payload_len >> 8);
    frame[2] = (uint8_t)(payload_len & 0xFFU);
    frame[3] = 0x01;
    frame[4] = SYN6288_TEXT_ENCODING_GBK;
    memcpy(&frame[5], gbk, len);
    frame[5U + len] = frame[0] ^ frame[1] ^ frame[2] ^ frame[3] ^ frame[4];

    for (i = 0U; i < len; i++)
    {
        frame[5U + len] ^= gbk[i];
    }

    g_syn6288_has_status = 0U;
    return syn6288_send_cmd(frame, (uint16_t)(len + 6U), timeout_ms);
}

HAL_StatusTypeDef syn6288_query_status(uint8_t *status, uint32_t timeout_ms)
{
    uint32_t start_tick;

    if (status == NULL)
    {
        return HAL_ERROR;
    }

    g_syn6288_has_status = 0U;
    if (syn6288_send_cmd(g_syn6288_query_cmd, (uint16_t)sizeof(g_syn6288_query_cmd), timeout_ms) != HAL_OK)
    {
        return HAL_ERROR;
    }

    start_tick = HAL_GetTick();
    while ((HAL_GetTick() - start_tick) < timeout_ms)
    {
        if (g_syn6288_has_status != 0U)
        {
            uint8_t rx_status = g_syn6288_last_status;

            g_syn6288_has_status = 0U;
            if (syn6288_status_is_valid(rx_status) != 0U)
            {
                *status = rx_status;
                return HAL_OK;
            }
        }
    }

    return HAL_TIMEOUT;
}

HAL_StatusTypeDef syn6288_set_baudrate(uint32_t baudrate)
{
    uint8_t cmd[6];
    uint8_t param;

    switch (baudrate)
    {
        case 9600U: param = 0x01U; break;
        case 19200U: param = 0x02U; break;
        case 38400U: param = 0x03U; break;
        default: return HAL_ERROR;
    }

    cmd[0] = 0xFD;
    cmd[1] = 0x00;
    cmd[2] = 0x03;
    cmd[3] = 0x31;
    cmd[4] = param;
    cmd[5] = (uint8_t)(cmd[0] ^ cmd[1] ^ cmd[2] ^ cmd[3] ^ cmd[4]);

    return syn6288_send_cmd(cmd, (uint16_t)sizeof(cmd), 100U);
}

HAL_StatusTypeDef syn6288_stop(uint32_t timeout_ms)
{
    return syn6288_send_cmd(g_syn6288_stop_cmd, (uint16_t)sizeof(g_syn6288_stop_cmd), timeout_ms);
}

HAL_StatusTypeDef syn6288_resume(uint32_t timeout_ms)
{
    return syn6288_send_cmd(g_syn6288_resume_cmd, (uint16_t)sizeof(g_syn6288_resume_cmd), timeout_ms);
}

void syn6288_uart_rx_complete_callback(UART_HandleTypeDef *huart)
{
    if ((huart != NULL) && (huart->Instance == SYN6288_UART))
    {
        g_syn6288_last_status = g_syn6288_rx_byte;
        g_syn6288_has_status = 1U;
        (void)HAL_UART_Receive_IT(&g_syn6288_uart_handle, (uint8_t *)&g_syn6288_rx_byte, 1U);
    }
}

void syn6288_uart_error_callback(UART_HandleTypeDef *huart)
{
    if ((huart != NULL) && (huart->Instance == SYN6288_UART))
    {
        (void)HAL_UART_Receive_IT(&g_syn6288_uart_handle, (uint8_t *)&g_syn6288_rx_byte, 1U);
    }
}

void UART4_IRQHandler(void)
{
    HAL_UART_IRQHandler(&g_syn6288_uart_handle);
}
