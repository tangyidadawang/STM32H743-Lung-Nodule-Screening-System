#include "app_runtime.h"

#include <stdio.h>
#include <string.h>
#include "./BSP/LCD/lcd.h"
#include "./BSP/PCF8574/pcf8574.h"
#include "app_verify.h"
#include "syn6288.h"
#include "tactile_sensor.h"
#include "task.h"

#define APP_ALARM_BEEP_ON_LEVEL     0U
#define APP_ALARM_BEEP_OFF_LEVEL    1U
#define APP_SPEECH_VOLUME_MIN       6U
#define APP_SPEECH_VOLUME_DEFAULT   12U

/*
 * ATK-BLE04 on Apollo V2 ATK MODULE:
 *   GBC_LED / module status output -> PA4.
 * BLE04 STA is high when disconnected and low after a BLE central
 * such as an Android phone connects to the module.
 *
 * Important: ATK MODULE TX/RX use USART3 PB10/PB11.  SYN6288 has been
 * moved to UART4 PC10/PC11 so BLE04 can own USART3 and USART1 can remain
 * the USB-UART debug/printf port.
 */
#define APP_BLE04_STA_GPIO_PORT              GPIOA
#define APP_BLE04_STA_GPIO_PIN               GPIO_PIN_4
#define APP_BLE04_STA_GPIO_CLK_ENABLE()      do{ __HAL_RCC_GPIOA_CLK_ENABLE(); }while(0)
#define APP_BLE04_STA_CONNECTED_LEVEL        GPIO_PIN_RESET

static QueueHandle_t g_raw_frame_queue;
static QueueHandle_t g_feature_queue;
static QueueHandle_t g_ui_queue;
static QueueHandle_t g_speech_queue;
static QueueHandle_t g_ble_tx_queue;
static SemaphoreHandle_t g_sensor_io_mutex;
static SemaphoreHandle_t g_voice_uart_mutex;
static uint8_t g_speech_volume = APP_SPEECH_VOLUME_DEFAULT;
static uint8_t g_sensor_fps = 10U;
static uint8_t g_lcd_brightness = 100U;
static uint8_t g_bluetooth_user_enabled = 1U;
static uint8_t g_bluetooth_connected;
static uint8_t g_bluetooth_uart_connected;
static uint8_t g_detection_enabled;
static uint8_t g_vitals_detection_enabled;
static uint8_t g_alarm_ready;
static uint8_t g_alarm_active;
static uint8_t g_alarm_sources;
static char g_ble_log_lines[APP_BLE_LOG_LINE_COUNT][APP_BLE_LOG_LINE_LEN];
static uint8_t g_ble_log_head;
static uint8_t g_ble_log_count;
static uint32_t g_ble_log_seq;

static void app_bluetooth_hw_init(void);
static uint8_t app_bluetooth_read_hw_connected(void);
static uint8_t app_bluetooth_refresh_connected(void);

static const uint8_t g_phrase_boot_title[] = {0xBF, 0xAA, 0xBB, 0xFA};
static const uint8_t g_phrase_ai_diagnosis[] = {0xB7, 0xCE, 0xBD, 0xE1, 0xBD, 0xDA, 0x41, 0x49, 0xD5, 0xEF, 0xB6, 0xCF};
static const uint8_t g_phrase_system_settings[] = {0xCF, 0xB5, 0xCD, 0xB3, 0xC9, 0xE8, 0xD6, 0xC3};
static const uint8_t g_phrase_start_detect[] = {0xBF, 0xAA, 0xCA, 0xBC, 0xBC, 0xEC, 0xB2, 0xE2};
static const uint8_t g_phrase_detect_done[] = {0xBC, 0xEC, 0xB2, 0xE2, 0xCD, 0xEA, 0xB3, 0xC9};
static const uint8_t g_phrase_close[] = {0xB9, 0xD8, 0xB1, 0xD5};
static const uint8_t g_phrase_volume_up[] = {0xD2, 0xF4, 0xC1, 0xBF, 0xBC, 0xD3};
static const uint8_t g_phrase_volume_down[] = {0xD2, 0xF4, 0xC1, 0xBF, 0xBC, 0xF5};
static const uint8_t g_phrase_sensor_fps_up[] = {0xCB, 0xD9, 0xC2, 0xCA, 0xBC, 0xD3};
static const uint8_t g_phrase_sensor_fps_down[] = {0xCB, 0xD9, 0xC2, 0xCA, 0xBC, 0xF5};
static const uint8_t g_phrase_brightness_up[] = {0xC1, 0xC1, 0xB6, 0xC8, 0xBC, 0xD3};
static const uint8_t g_phrase_brightness_down[] = {0xC1, 0xC1, 0xB6, 0xC8, 0xBC, 0xF5};
static const uint8_t g_phrase_min_value[] = {0xD7, 0xEE, 0xD0, 0xA1};
static const uint8_t g_phrase_max_value[] = {0xD7, 0xEE, 0xB4, 0xF3};
static const uint8_t g_phrase_bluetooth_on[] = {0xC0, 0xB6, 0xD1, 0xC0, 0xD2, 0xD1, 0xB4, 0xF2, 0xBF, 0xAA};
static const uint8_t g_phrase_bluetooth_off[] = {0xC0, 0xB6, 0xD1, 0xC0, 0xD2, 0xD1, 0xB9, 0xD8, 0xB1, 0xD5};
static const uint8_t g_phrase_bluetooth_settings[] = {0xC0, 0xB6, 0xD1, 0xC0, 0xC9, 0xE8, 0xD6, 0xC3};
static const uint8_t g_phrase_bluetooth_connected[] = {0xC0, 0xB6, 0xD1, 0xC0, 0xC1, 0xAC, 0xBD, 0xD3, 0xB3, 0xC9, 0xB9, 0xA6};
static const uint8_t g_phrase_heart_spo2_monitor[] = {0xD0, 0xC4, 0xC2, 0xCA, 0xD1, 0xAA, 0xD1, 0xF5, 0xBC, 0xE0, 0xB2, 0xE2};

BaseType_t app_runtime_init(void)
{
    g_raw_frame_queue = xQueueCreate(1, sizeof(app_sensor_frame_t));
    g_feature_queue = xQueueCreate(1, sizeof(app_feature_frame_t));
    g_ui_queue = xQueueCreate(16, sizeof(app_ui_msg_t));
    g_speech_queue = xQueueCreate(8, sizeof(app_speech_cmd_t));
    g_ble_tx_queue = xQueueCreate(8, sizeof(app_ble_msg_t));
    g_sensor_io_mutex = xSemaphoreCreateMutex();
    g_voice_uart_mutex = xSemaphoreCreateMutex();

    if ((g_raw_frame_queue == NULL) || (g_feature_queue == NULL) ||
        (g_ui_queue == NULL) || (g_speech_queue == NULL) || (g_ble_tx_queue == NULL) ||
        (g_sensor_io_mutex == NULL) || (g_voice_uart_mutex == NULL))
    {
        return pdFAIL;
    }

    g_alarm_ready = (pcf8574_init() == 0U) ? 1U : 0U;
    if (g_alarm_ready != 0U)
    {
        pcf8574_write_bit(BEEP_IO, APP_ALARM_BEEP_OFF_LEVEL);
    }
    g_alarm_active = 0U;
    g_alarm_sources = 0U;
    g_detection_enabled = 0U;
    g_vitals_detection_enabled = 0U;
    g_bluetooth_user_enabled = 1U;
    lcd_backlight_set(g_lcd_brightness);
    app_bluetooth_hw_init();
    g_bluetooth_uart_connected = 0U;
    g_bluetooth_connected = app_bluetooth_refresh_connected();
    app_ble_log_line("BOOT BLE runtime ready");

    return pdPASS;
}

QueueHandle_t app_raw_frame_queue(void)
{
    return g_raw_frame_queue;
}

QueueHandle_t app_feature_queue(void)
{
    return g_feature_queue;
}

QueueHandle_t app_ui_queue(void)
{
    return g_ui_queue;
}

QueueHandle_t app_speech_queue(void)
{
    return g_speech_queue;
}

QueueHandle_t app_ble_tx_queue(void)
{
    return g_ble_tx_queue;
}

SemaphoreHandle_t app_sensor_io_mutex(void)
{
    return g_sensor_io_mutex;
}

SemaphoreHandle_t app_iic_mutex(void)
{
    return g_sensor_io_mutex;
}

SemaphoreHandle_t app_voice_uart_mutex(void)
{
    return g_voice_uart_mutex;
}

BaseType_t app_ui_post(const app_ui_msg_t *msg, TickType_t timeout)
{
    if ((g_ui_queue == NULL) || (msg == NULL))
    {
        return pdFAIL;
    }

    return xQueueSend(g_ui_queue, msg, timeout);
}

BaseType_t app_speech_post_gbk(const uint8_t *gbk, uint16_t len, TickType_t timeout)
{
    app_speech_cmd_t cmd;
    app_speech_cmd_t dropped_cmd;
    BaseType_t ret;
    uint8_t framed[APP_SPEECH_GBK_MAX_LEN];
    uint16_t framed_len = 0U;
    int head_len;

    if ((g_speech_queue == NULL) || (gbk == NULL) || (len == 0U) || (len > APP_SPEECH_GBK_MAX_LEN))
    {
        return pdFAIL;
    }

    if (g_speech_volume < APP_SPEECH_VOLUME_MIN)
    {
        g_speech_volume = APP_SPEECH_VOLUME_MIN;
    }

    head_len = snprintf((char *)framed, sizeof(framed), "[D][V%u][M0][T4]", (unsigned int)g_speech_volume);
    if ((head_len <= 0) || ((uint16_t)head_len >= APP_SPEECH_GBK_MAX_LEN))
    {
        return pdFAIL;
    }
    if (((uint16_t)head_len + len) > APP_SPEECH_GBK_MAX_LEN)
    {
        return pdFAIL;
    }
    memcpy(&framed[head_len], gbk, len);
    framed_len = (uint16_t)head_len + len;

    app_verify_note_speech_request();

    memset(&cmd, 0, sizeof(cmd));
    memcpy(cmd.gbk, framed, framed_len);
    cmd.len = framed_len;

    ret = xQueueSend(g_speech_queue, &cmd, timeout);
    if ((ret != pdPASS) && (timeout == 0U))
    {
        (void)xQueueReceive(g_speech_queue, &dropped_cmd, 0U);
        ret = xQueueSend(g_speech_queue, &cmd, 0U);
    }

    return ret;
}

BaseType_t app_ble_post_text(const char *text, TickType_t timeout)
{
    app_ble_msg_t msg;

    if ((g_ble_tx_queue == NULL) || (text == NULL) || (text[0] == '\0'))
    {
        return pdFAIL;
    }

    memset(&msg, 0, sizeof(msg));
    strncpy(msg.text, text, APP_BLE_MSG_TEXT_LEN - 1U);
    msg.text[APP_BLE_MSG_TEXT_LEN - 1U] = '\0';

    return xQueueSend(g_ble_tx_queue, &msg, timeout);
}

void app_ble_log_line(const char *text)
{
    char line[APP_BLE_LOG_LINE_LEN];
    int len;

    if ((text == NULL) || (text[0] == '\0'))
    {
        return;
    }

    len = snprintf(line, sizeof(line), "%03lu %s",
                   (unsigned long)g_ble_log_seq,
                   text);
    if (len <= 0)
    {
        return;
    }
    line[APP_BLE_LOG_LINE_LEN - 1U] = '\0';

    taskENTER_CRITICAL();
    strncpy(g_ble_log_lines[g_ble_log_head], line, APP_BLE_LOG_LINE_LEN - 1U);
    g_ble_log_lines[g_ble_log_head][APP_BLE_LOG_LINE_LEN - 1U] = '\0';
    g_ble_log_head++;
    if (g_ble_log_head >= APP_BLE_LOG_LINE_COUNT)
    {
        g_ble_log_head = 0U;
    }
    if (g_ble_log_count < APP_BLE_LOG_LINE_COUNT)
    {
        g_ble_log_count++;
    }
    g_ble_log_seq++;
    taskEXIT_CRITICAL();
}

uint8_t app_ble_log_get_text(char *dst, uint16_t dst_len)
{
    uint8_t i;
    uint8_t index;
    uint8_t count;
    uint16_t used;
    int len;

    if ((dst == NULL) || (dst_len == 0U))
    {
        return 0U;
    }

    taskENTER_CRITICAL();
    count = g_ble_log_count;
    if (count == 0U)
    {
        taskEXIT_CRITICAL();
        strncpy(dst, "No BLE log yet.", dst_len - 1U);
        dst[dst_len - 1U] = '\0';
        return 0U;
    }

    dst[0] = '\0';
    used = 0U;
    index = (uint8_t)((g_ble_log_head + APP_BLE_LOG_LINE_COUNT - count) % APP_BLE_LOG_LINE_COUNT);
    for (i = 0U; i < count; i++)
    {
        len = snprintf(&dst[used], (uint16_t)(dst_len - used), "%s%s",
                       g_ble_log_lines[index],
                       (i + 1U < count) ? "\n" : "");
        if (len <= 0)
        {
            break;
        }
        if ((uint16_t)len >= (uint16_t)(dst_len - used))
        {
            used = (uint16_t)(dst_len - 1U);
            break;
        }
        used = (uint16_t)(used + (uint16_t)len);
        index++;
        if (index >= APP_BLE_LOG_LINE_COUNT)
        {
            index = 0U;
        }
    }
    dst[dst_len - 1U] = '\0';
    taskEXIT_CRITICAL();

    return count;
}

BaseType_t app_speech_post_phrase(app_speech_phrase_t phrase, TickType_t timeout)
{
    const uint8_t *src = NULL;
    uint16_t src_len = 0U;

    switch (phrase)
    {
        case APP_SPEECH_PHRASE_BOOT_TITLE:
            src = g_phrase_boot_title;
            src_len = (uint16_t)sizeof(g_phrase_boot_title);
            break;

        case APP_SPEECH_PHRASE_AI_DIAGNOSIS:
            src = g_phrase_ai_diagnosis;
            src_len = (uint16_t)sizeof(g_phrase_ai_diagnosis);
            break;

        case APP_SPEECH_PHRASE_SYSTEM_SETTINGS:
            src = g_phrase_system_settings;
            src_len = (uint16_t)sizeof(g_phrase_system_settings);
            break;

        case APP_SPEECH_PHRASE_START_DETECT:
            src = g_phrase_start_detect;
            src_len = (uint16_t)sizeof(g_phrase_start_detect);
            break;

        case APP_SPEECH_PHRASE_DETECT_DONE:
            src = g_phrase_detect_done;
            src_len = (uint16_t)sizeof(g_phrase_detect_done);
            break;

        case APP_SPEECH_PHRASE_CLOSE:
            src = g_phrase_close;
            src_len = (uint16_t)sizeof(g_phrase_close);
            break;

        case APP_SPEECH_PHRASE_VOLUME_UP:
            src = g_phrase_volume_up;
            src_len = (uint16_t)sizeof(g_phrase_volume_up);
            break;

        case APP_SPEECH_PHRASE_VOLUME_DOWN:
            src = g_phrase_volume_down;
            src_len = (uint16_t)sizeof(g_phrase_volume_down);
            break;

        case APP_SPEECH_PHRASE_SENSOR_FPS_UP:
            src = g_phrase_sensor_fps_up;
            src_len = (uint16_t)sizeof(g_phrase_sensor_fps_up);
            break;

        case APP_SPEECH_PHRASE_SENSOR_FPS_DOWN:
            src = g_phrase_sensor_fps_down;
            src_len = (uint16_t)sizeof(g_phrase_sensor_fps_down);
            break;

        case APP_SPEECH_PHRASE_BRIGHTNESS_UP:
            src = g_phrase_brightness_up;
            src_len = (uint16_t)sizeof(g_phrase_brightness_up);
            break;

        case APP_SPEECH_PHRASE_BRIGHTNESS_DOWN:
            src = g_phrase_brightness_down;
            src_len = (uint16_t)sizeof(g_phrase_brightness_down);
            break;

        case APP_SPEECH_PHRASE_MIN_VALUE:
            src = g_phrase_min_value;
            src_len = (uint16_t)sizeof(g_phrase_min_value);
            break;

        case APP_SPEECH_PHRASE_MAX_VALUE:
            src = g_phrase_max_value;
            src_len = (uint16_t)sizeof(g_phrase_max_value);
            break;

        case APP_SPEECH_PHRASE_BLUETOOTH_ON:
            src = g_phrase_bluetooth_on;
            src_len = (uint16_t)sizeof(g_phrase_bluetooth_on);
            break;

        case APP_SPEECH_PHRASE_BLUETOOTH_OFF:
            src = g_phrase_bluetooth_off;
            src_len = (uint16_t)sizeof(g_phrase_bluetooth_off);
            break;

        case APP_SPEECH_PHRASE_BLUETOOTH_SETTINGS:
            src = g_phrase_bluetooth_settings;
            src_len = (uint16_t)sizeof(g_phrase_bluetooth_settings);
            break;

        case APP_SPEECH_PHRASE_BLUETOOTH_CONNECTED:
            src = g_phrase_bluetooth_connected;
            src_len = (uint16_t)sizeof(g_phrase_bluetooth_connected);
            break;

        case APP_SPEECH_PHRASE_HEART_SPO2_MONITOR:
            src = g_phrase_heart_spo2_monitor;
            src_len = (uint16_t)sizeof(g_phrase_heart_spo2_monitor);
            break;

        default:
            return pdFAIL;
    }

    if (src_len > APP_SPEECH_GBK_MAX_LEN)
    {
        return pdFAIL;
    }

    return app_speech_post_gbk(src, src_len, timeout);
}

void app_speech_set_volume(uint8_t volume)
{
    if (volume < APP_SPEECH_VOLUME_MIN)
    {
        volume = APP_SPEECH_VOLUME_MIN;
    }
    if (volume > 16U)
    {
        volume = 16U;
    }
    g_speech_volume = volume;
}

uint8_t app_speech_get_volume(void)
{
    return g_speech_volume;
}

void app_sensor_set_fps(uint8_t fps)
{
    if (fps < 1U)
    {
        fps = 1U;
    }
    if (fps > TACTILE_SENSOR_UART_FRAME_RATE_HZ)
    {
        fps = TACTILE_SENSOR_UART_FRAME_RATE_HZ;
    }
    g_sensor_fps = fps;
}

uint8_t app_sensor_get_fps(void)
{
    return g_sensor_fps;
}

void app_lcd_set_brightness(uint8_t percent)
{
    if (percent > 100U)
    {
        percent = 100U;
    }
    g_lcd_brightness = percent;
    lcd_backlight_set(percent);
}

uint8_t app_lcd_get_brightness(void)
{
    return g_lcd_brightness;
}

void app_bluetooth_set_enabled(uint8_t enabled)
{
    uint8_t next_enabled = (enabled != 0U) ? 1U : 0U;

    if (next_enabled != g_bluetooth_user_enabled)
    {
        app_ble_log_line((next_enabled != 0U) ? "BLE switch ON" : "BLE switch OFF");
    }
    g_bluetooth_user_enabled = next_enabled;
    if (g_bluetooth_user_enabled == 0U)
    {
        g_bluetooth_uart_connected = 0U;
    }
    (void)app_bluetooth_refresh_connected();
}

uint8_t app_bluetooth_is_enabled(void)
{
    return g_bluetooth_user_enabled;
}

void app_bluetooth_set_connected(uint8_t connected)
{
    g_bluetooth_uart_connected = (connected != 0U) ? 1U : 0U;
    (void)app_bluetooth_refresh_connected();
}

void app_bluetooth_note_uart_rx(const char *text)
{
    if (text == NULL)
    {
        return;
    }

    if ((strstr(text, "STA:disconnect") != NULL) ||
        (strstr(text, "STA:DISCONNECT") != NULL))
    {
        g_bluetooth_uart_connected = 0U;
    }
    else if ((strstr(text, "STA:connect") != NULL) ||
             (strstr(text, "STA:CONNECT") != NULL) ||
             (text[0] != '\0'))
    {
        if (g_bluetooth_user_enabled == 0U)
        {
            app_ble_log_line("BLE auto ON by PC RX");
        }
        g_bluetooth_user_enabled = 1U;
        g_bluetooth_uart_connected = 1U;
    }

    (void)app_bluetooth_refresh_connected();
}

uint8_t app_bluetooth_is_connected(void)
{
    return app_bluetooth_refresh_connected();
}

void app_detection_set_enabled(uint8_t enabled)
{
    g_detection_enabled = (enabled != 0U) ? 1U : 0U;
    if (g_detection_enabled == 0U)
    {
        app_alarm_set_source(APP_ALARM_SOURCE_DIAGNOSIS, 0U);
    }
}

uint8_t app_detection_is_enabled(void)
{
    return g_detection_enabled;
}

void app_vitals_detection_set_enabled(uint8_t enabled)
{
    g_vitals_detection_enabled = (enabled != 0U) ? 1U : 0U;
    if (g_vitals_detection_enabled == 0U)
    {
        app_alarm_set_source(APP_ALARM_SOURCE_VITALS, 0U);
    }
}

uint8_t app_vitals_detection_is_enabled(void)
{
    return g_vitals_detection_enabled;
}

void app_alarm_set_active(uint8_t active)
{
    app_alarm_set_source(APP_ALARM_SOURCE_DIAGNOSIS, active);
}

void app_alarm_set_source(uint8_t source, uint8_t active)
{
    uint8_t next_active;

    if (source == 0U)
    {
        return;
    }

    taskENTER_CRITICAL();
    if (active != 0U)
    {
        g_alarm_sources = (uint8_t)(g_alarm_sources | source);
    }
    else
    {
        g_alarm_sources = (uint8_t)(g_alarm_sources & (uint8_t)(~source));
    }
    next_active = (g_alarm_sources != 0U) ? 1U : 0U;
    taskEXIT_CRITICAL();

    if ((g_alarm_ready == 0U) || (next_active == g_alarm_active))
    {
        return;
    }

    if ((g_sensor_io_mutex != NULL) &&
        (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        if (xSemaphoreTake(g_sensor_io_mutex, pdMS_TO_TICKS(10)) != pdTRUE)
        {
            return;
        }
        pcf8574_write_bit(BEEP_IO, next_active ? APP_ALARM_BEEP_ON_LEVEL : APP_ALARM_BEEP_OFF_LEVEL);
        xSemaphoreGive(g_sensor_io_mutex);
    }
    else
    {
        pcf8574_write_bit(BEEP_IO, next_active ? APP_ALARM_BEEP_ON_LEVEL : APP_ALARM_BEEP_OFF_LEVEL);
    }

    g_alarm_active = next_active;
}

uint8_t app_alarm_is_active(void)
{
    return g_alarm_active;
}

static void app_bluetooth_hw_init(void)
{
    GPIO_InitTypeDef gpio_init_struct;

    APP_BLE04_STA_GPIO_CLK_ENABLE();

    gpio_init_struct.Pin = APP_BLE04_STA_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_INPUT;
    gpio_init_struct.Pull = GPIO_PULLUP;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(APP_BLE04_STA_GPIO_PORT, &gpio_init_struct);
}

static uint8_t app_bluetooth_read_hw_connected(void)
{
    return (HAL_GPIO_ReadPin(APP_BLE04_STA_GPIO_PORT, APP_BLE04_STA_GPIO_PIN) ==
            APP_BLE04_STA_CONNECTED_LEVEL) ? 1U : 0U;
}

static uint8_t app_bluetooth_refresh_connected(void)
{
    g_bluetooth_connected = ((g_bluetooth_user_enabled != 0U) &&
                             ((app_bluetooth_read_hw_connected() != 0U) ||
                              (g_bluetooth_uart_connected != 0U))) ? 1U : 0U;
    return g_bluetooth_connected;
}
