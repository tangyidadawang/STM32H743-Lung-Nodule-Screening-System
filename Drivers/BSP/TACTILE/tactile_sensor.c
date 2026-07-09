#include "tactile_sensor.h"

#include "./SYSTEM/sys/sys.h"
#include "./BSP/IIC/myiic.h"

#if TACTILE_SENSOR_USE_UART_MODULE

#define TACTILE_UART                    USART2
#define TACTILE_UART_CLK_ENABLE()       do{ __HAL_RCC_USART2_CLK_ENABLE(); }while(0)
#define TACTILE_UART_IRQn               USART2_IRQn

#define TACTILE_TX_GPIO_PORT            GPIOA
#define TACTILE_TX_GPIO_PIN             GPIO_PIN_2
#define TACTILE_TX_GPIO_AF              GPIO_AF7_USART2
#define TACTILE_TX_GPIO_CLK_ENABLE()    do{ __HAL_RCC_GPIOA_CLK_ENABLE(); }while(0)

#define TACTILE_RX_GPIO_PORT            GPIOA
#define TACTILE_RX_GPIO_PIN             GPIO_PIN_3
#define TACTILE_RX_GPIO_AF              GPIO_AF7_USART2
#define TACTILE_RX_GPIO_CLK_ENABLE()    do{ __HAL_RCC_GPIOA_CLK_ENABLE(); }while(0)

#define TACTILE_UART_RX_RING_SIZE       512U

static UART_HandleTypeDef g_tactile_uart_handle;
static uint8_t g_tactile_uart_rx_byte;
static uint8_t g_tactile_uart_rx_ring[TACTILE_UART_RX_RING_SIZE];
static volatile uint16_t g_tactile_uart_rx_head;
static volatile uint16_t g_tactile_uart_rx_tail;
static uint8_t g_tactile_parse_frame[TACTILE_SENSOR_UART_FRAME_LEN];
static uint16_t g_tactile_parse_pos;

static void tactile_sensor_uart_gpio_init(void);
static uint8_t tactile_sensor_read_uart_frame(uint8_t *buf, uint16_t len);
static uint8_t tactile_sensor_uart_frame_valid(const uint8_t *frame);
static void tactile_sensor_uart_ring_push(uint8_t byte);
static uint8_t tactile_sensor_uart_ring_pop(uint8_t *byte);

#else

static uint8_t g_tactile_i2c_addr_7bit = TACTILE_SENSOR_ADDR_7BIT;

static uint8_t tactile_sensor_select_i2c_addr(void);
static uint8_t tactile_sensor_i2c_probe_addr(uint8_t addr_7bit);
static uint8_t tactile_sensor_read_i2c_raw(uint8_t addr_7bit, uint8_t *raw);
static uint8_t tactile_sensor_read_i2c_frame(uint8_t *buf, uint16_t len);

#endif

static void tactile_sensor_copy_sensor_order(uint8_t *dst, const uint8_t *src);

void tactile_sensor_init(void)
{
#if TACTILE_SENSOR_USE_UART_MODULE
    /*
     * 使用传感器配套 I2C 转 TTL 串口控制模块：
     * USART2_TX=PA2，USART2_RX=PA3，115200 8N1。
     * 模块每帧 104 字节，数据区为 C1R1..C12R8 的列优先顺序。
     */
    tactile_sensor_uart_gpio_init();

    g_tactile_uart_handle.Instance = TACTILE_UART;
    g_tactile_uart_handle.Init.BaudRate = TACTILE_SENSOR_UART_BAUDRATE;
    g_tactile_uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    g_tactile_uart_handle.Init.StopBits = UART_STOPBITS_1;
    g_tactile_uart_handle.Init.Parity = UART_PARITY_NONE;
    g_tactile_uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    g_tactile_uart_handle.Init.Mode = UART_MODE_TX_RX;
    HAL_UART_Init(&g_tactile_uart_handle);

    HAL_NVIC_SetPriority(TACTILE_UART_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(TACTILE_UART_IRQn);
    (void)HAL_UART_Receive_IT(&g_tactile_uart_handle, &g_tactile_uart_rx_byte, 1U);
#else
    /*
     * 传感器四线直连 IIC：
     * T=SCL 接 PH4，R=SDA 接 PH5，7bit 地址 0x2D，寄存器 0x00 连续读取 96 字节。
     */
    iic_init();
    (void)tactile_sensor_select_i2c_addr();
#endif
}

uint8_t tactile_sensor_probe(void)
{
#if TACTILE_SENSOR_USE_UART_MODULE
    /*
     * UART bridge mode has no register-level ACK handshake like I2C.
     * The link is considered really online only after runtime frames arrive.
     */
    return 0U;
#else
    iic_init();
    return tactile_sensor_select_i2c_addr();
#endif
}

uint8_t tactile_sensor_i2c_active_addr(void)
{
#if TACTILE_SENSOR_USE_UART_MODULE
    return 0U;
#else
    return g_tactile_i2c_addr_7bit;
#endif
}

uint8_t tactile_sensor_read_frame(uint8_t *buf, uint16_t len)
{
    if ((buf == 0) || (len < TACTILE_SENSOR_POINT_COUNT))
    {
        return 0U;
    }

#if TACTILE_SENSOR_USE_UART_MODULE
    return tactile_sensor_read_uart_frame(buf, len);
#else
    return tactile_sensor_read_i2c_frame(buf, len);
#endif
}

#if TACTILE_SENSOR_USE_UART_MODULE

static void tactile_sensor_uart_gpio_init(void)
{
    GPIO_InitTypeDef gpio_init_struct;

    TACTILE_UART_CLK_ENABLE();
    TACTILE_TX_GPIO_CLK_ENABLE();
    TACTILE_RX_GPIO_CLK_ENABLE();

    gpio_init_struct.Pin = TACTILE_TX_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_AF_PP;
    gpio_init_struct.Pull = GPIO_PULLUP;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init_struct.Alternate = TACTILE_TX_GPIO_AF;
    HAL_GPIO_Init(TACTILE_TX_GPIO_PORT, &gpio_init_struct);

    gpio_init_struct.Pin = TACTILE_RX_GPIO_PIN;
    gpio_init_struct.Alternate = TACTILE_RX_GPIO_AF;
    HAL_GPIO_Init(TACTILE_RX_GPIO_PORT, &gpio_init_struct);
}

static uint8_t tactile_sensor_read_uart_frame(uint8_t *buf, uint16_t len)
{
    uint8_t byte;
    uint8_t latest_ok = 0U;

    (void)len;

    /*
     * 与 Python 版 FastProtocolParser 的低延迟思路一致：
     * 一次调用尽量吃完当前串口缓冲区，如果期间解析到多帧，只把最新帧留给上层。
     */
    while (tactile_sensor_uart_ring_pop(&byte))
    {
        if (g_tactile_parse_pos == 0U)
        {
            if (byte == TACTILE_SENSOR_UART_HEADER0)
            {
                g_tactile_parse_frame[g_tactile_parse_pos++] = byte;
            }
            continue;
        }

        if (g_tactile_parse_pos == 1U)
        {
            if (byte == TACTILE_SENSOR_UART_HEADER1)
            {
                g_tactile_parse_frame[g_tactile_parse_pos++] = byte;
            }
            else
            {
                g_tactile_parse_pos = (byte == TACTILE_SENSOR_UART_HEADER0) ? 1U : 0U;
                g_tactile_parse_frame[0] = byte;
            }
            continue;
        }

        g_tactile_parse_frame[g_tactile_parse_pos++] = byte;

        if (g_tactile_parse_pos >= TACTILE_SENSOR_UART_FRAME_LEN)
        {
            if (tactile_sensor_uart_frame_valid(g_tactile_parse_frame))
            {
                tactile_sensor_copy_sensor_order(buf, &g_tactile_parse_frame[TACTILE_SENSOR_UART_DATA_OFFSET]);
                g_tactile_parse_pos = 0U;
                latest_ok = 1U;
                continue;
            }

            g_tactile_parse_pos = 0U;
        }
    }

    return latest_ok;
}

static uint8_t tactile_sensor_uart_frame_valid(const uint8_t *frame)
{
    if (frame == 0)
    {
        return 0U;
    }

    /*
     * Align the MCU parser with the PC-side validated parser:
     * A5 5A header + fixed 104-byte frame + payload at frame[6:102].
     *
     * The public handoff docs do not define checksum semantics, so we only
     * validate the frame header here to maximize interoperability with the
     * vendor TTL bridge module used on the board.
     */
    return ((frame[0] == TACTILE_SENSOR_UART_HEADER0) &&
            (frame[1] == TACTILE_SENSOR_UART_HEADER1)) ? 1U : 0U;
}

static void tactile_sensor_uart_ring_push(uint8_t byte)
{
    uint16_t next_head = (uint16_t)((g_tactile_uart_rx_head + 1U) % TACTILE_UART_RX_RING_SIZE);

    if (next_head == g_tactile_uart_rx_tail)
    {
        g_tactile_uart_rx_tail = (uint16_t)((g_tactile_uart_rx_tail + 1U) % TACTILE_UART_RX_RING_SIZE);
    }

    g_tactile_uart_rx_ring[g_tactile_uart_rx_head] = byte;
    g_tactile_uart_rx_head = next_head;
}

static uint8_t tactile_sensor_uart_ring_pop(uint8_t *byte)
{
    uint8_t ok = 0U;

    if (byte == 0)
    {
        return 0U;
    }

    __disable_irq();
    if (g_tactile_uart_rx_tail != g_tactile_uart_rx_head)
    {
        *byte = g_tactile_uart_rx_ring[g_tactile_uart_rx_tail];
        g_tactile_uart_rx_tail = (uint16_t)((g_tactile_uart_rx_tail + 1U) % TACTILE_UART_RX_RING_SIZE);
        ok = 1U;
    }
    __enable_irq();

    return ok;
}

void tactile_sensor_uart_rx_complete_callback(UART_HandleTypeDef *huart)
{
    if ((huart != 0) && (huart->Instance == TACTILE_UART))
    {
        tactile_sensor_uart_ring_push(g_tactile_uart_rx_byte);
        (void)HAL_UART_Receive_IT(&g_tactile_uart_handle, &g_tactile_uart_rx_byte, 1U);
    }
}

void tactile_sensor_uart_error_callback(UART_HandleTypeDef *huart)
{
    if ((huart != 0) && (huart->Instance == TACTILE_UART))
    {
        (void)HAL_UART_Receive_IT(&g_tactile_uart_handle, &g_tactile_uart_rx_byte, 1U);
    }
}

void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&g_tactile_uart_handle);
}

#else

static uint8_t tactile_sensor_select_i2c_addr(void)
{
    if (tactile_sensor_i2c_probe_addr(TACTILE_SENSOR_ADDR_7BIT))
    {
        g_tactile_i2c_addr_7bit = TACTILE_SENSOR_ADDR_7BIT;
        return 1U;
    }

    if ((TACTILE_SENSOR_ADDR_ALT_7BIT != 0U) &&
        (TACTILE_SENSOR_ADDR_ALT_7BIT != TACTILE_SENSOR_ADDR_7BIT) &&
        tactile_sensor_i2c_probe_addr(TACTILE_SENSOR_ADDR_ALT_7BIT))
    {
        g_tactile_i2c_addr_7bit = TACTILE_SENSOR_ADDR_ALT_7BIT;
        return 1U;
    }

    return 0U;
}

static uint8_t tactile_sensor_i2c_probe_addr(uint8_t addr_7bit)
{
    uint8_t ack_fail;

    iic_start();
    iic_send_byte((uint8_t)(addr_7bit << 1));
    ack_fail = iic_wait_ack();
    iic_stop();

    return ack_fail ? 0U : 1U;
}

static uint8_t tactile_sensor_read_i2c_raw(uint8_t addr_7bit, uint8_t *raw)
{
    uint16_t i;

    if (raw == 0)
    {
        return 0U;
    }

    iic_start();
    iic_send_byte((uint8_t)(addr_7bit << 1));
    if (iic_wait_ack()) goto fail;

    iic_send_byte(TACTILE_SENSOR_REG_FRAME);
    if (iic_wait_ack()) goto fail;

    iic_start();
    iic_send_byte((uint8_t)((addr_7bit << 1) | 0x01U));
    if (iic_wait_ack()) goto fail;

    for (i = 0U; i < TACTILE_SENSOR_POINT_COUNT; i++)
    {
        raw[i] = iic_read_byte((i + 1U) < TACTILE_SENSOR_POINT_COUNT);
    }

    iic_stop();
    return 1U;

fail:
    iic_stop();
    return 0U;
}

static uint8_t tactile_sensor_read_i2c_frame(uint8_t *buf, uint16_t len)
{
    uint8_t raw[TACTILE_SENSOR_POINT_COUNT];

    (void)len;

    if (tactile_sensor_read_i2c_raw(g_tactile_i2c_addr_7bit, raw) == 0U)
    {
        if ((tactile_sensor_select_i2c_addr() == 0U) ||
            (tactile_sensor_read_i2c_raw(g_tactile_i2c_addr_7bit, raw) == 0U))
        {
            return 0U;
        }
    }

    tactile_sensor_copy_sensor_order(buf, raw);
    return 1U;
}

#endif

static void tactile_sensor_copy_sensor_order(uint8_t *dst, const uint8_t *src)
{
    uint8_t row;
    uint8_t col;

    /*
     * 资料给出的阵列数据顺序按 C1R1..C1R8, C2R1..C2R8 ... C12R8 处理。
     * GUI 热力图采用行优先 R1C1..R1C12, R2C1..R8C12。
     * 在驱动层转换一次，后续 FreeRTOS 队列、算法、LVGL 都只处理统一坐标。
     */
    for (row = 0U; row < TACTILE_SENSOR_ROW_COUNT; row++)
    {
        for (col = 0U; col < TACTILE_SENSOR_COL_COUNT; col++)
        {
            dst[(row * TACTILE_SENSOR_COL_COUNT) + col] =
                src[(col * TACTILE_SENSOR_ROW_COUNT) + row];
        }
    }
}
