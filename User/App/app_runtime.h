#ifndef __APP_RUNTIME_H
#define __APP_RUNTIME_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"

#define APP_SENSOR_COL_COUNT            12U
#define APP_SENSOR_ROW_COUNT            8U
#define APP_SENSOR_POINT_COUNT          (APP_SENSOR_COL_COUNT * APP_SENSOR_ROW_COUNT)
#define APP_UI_MSG_TEXT_LEN             64U
#define APP_SPEECH_GBK_MAX_LEN          96U
#define APP_BLE_MSG_TEXT_LEN            256U
#define APP_BLE_LOG_LINE_COUNT          8U
#define APP_BLE_LOG_LINE_LEN            96U
#define APP_BLE_LOG_TEXT_LEN            768U

#define APP_ALARM_SOURCE_DIAGNOSIS      0x01U
#define APP_ALARM_SOURCE_VITALS         0x02U

typedef struct
{
    uint8_t data[APP_SENSOR_POINT_COUNT];
    uint32_t seq;
    uint32_t tick_ms;
    uint8_t ok;
} app_sensor_frame_t;

typedef struct
{
    uint32_t seq;
    uint8_t ok;
    uint8_t data[APP_SENSOR_POINT_COUNT];
    uint8_t max_value;
    uint8_t min_value;
    uint16_t sum_value;
    uint16_t active_points;
} app_feature_frame_t;

typedef enum
{
    APP_UI_MSG_SENSOR = 1,
    APP_UI_MSG_INFERENCE,
    APP_UI_MSG_SPEECH,
    APP_UI_MSG_SYSTEM,
    APP_UI_MSG_BLE_RX,
    APP_UI_MSG_VITALS
} app_ui_msg_type_t;

typedef struct
{
    app_ui_msg_type_t type;
    uint32_t tick_ms;
    uint32_t value0;
    uint32_t value1;
    uint8_t sensor_data[APP_SENSOR_POINT_COUNT];
    uint8_t sensor_len;
    uint8_t sensor_ok;
    uint8_t ml_valid;
    uint8_t ml_gate_open;
    uint8_t ml_size_class;
    uint8_t ml_depth_class;
    float ml_p_det;
    float ml_size_cm;
    uint16_t ecg_value;
    uint16_t ecg_filtered;
    uint8_t ecg_quality;
    uint8_t ecg_lead_off;
    uint8_t max30102_ok;
    uint8_t ad8232_ok;
    uint8_t heart_rate_valid;
    uint8_t spo2_valid;
    uint8_t heart_rate_bpm;
    uint8_t spo2_percent;
    uint8_t heart_rate_source;
    uint8_t ecg_heart_rate_valid;
    uint8_t ecg_heart_rate_bpm;
    uint8_t ppg_heart_rate_valid;
    uint8_t ppg_heart_rate_bpm;
    uint8_t resp_rate_valid;
    uint8_t resp_rate_bpm;
    uint8_t perf_index_valid;
    uint16_t perf_index_x100;
    int32_t ppg_value;
    uint8_t vitals_alarm;
    char text[APP_UI_MSG_TEXT_LEN];
} app_ui_msg_t;

typedef struct
{
    uint8_t gbk[APP_SPEECH_GBK_MAX_LEN];
    uint16_t len;
} app_speech_cmd_t;

typedef struct
{
    char text[APP_BLE_MSG_TEXT_LEN];
} app_ble_msg_t;

typedef enum
{
    APP_SPEECH_PHRASE_BOOT_TITLE = 0,
    APP_SPEECH_PHRASE_AI_DIAGNOSIS,
    APP_SPEECH_PHRASE_SYSTEM_SETTINGS,
    APP_SPEECH_PHRASE_START_DETECT,
    APP_SPEECH_PHRASE_DETECT_DONE,
    APP_SPEECH_PHRASE_CLOSE,
    APP_SPEECH_PHRASE_VOLUME_UP,
    APP_SPEECH_PHRASE_VOLUME_DOWN,
    APP_SPEECH_PHRASE_SENSOR_FPS_UP,
    APP_SPEECH_PHRASE_SENSOR_FPS_DOWN,
    APP_SPEECH_PHRASE_BRIGHTNESS_UP,
    APP_SPEECH_PHRASE_BRIGHTNESS_DOWN,
    APP_SPEECH_PHRASE_MIN_VALUE,
    APP_SPEECH_PHRASE_MAX_VALUE,
    APP_SPEECH_PHRASE_BLUETOOTH_ON,
    APP_SPEECH_PHRASE_BLUETOOTH_OFF,
    APP_SPEECH_PHRASE_BLUETOOTH_SETTINGS,
    APP_SPEECH_PHRASE_BLUETOOTH_CONNECTED,
    APP_SPEECH_PHRASE_HEART_SPO2_MONITOR
} app_speech_phrase_t;

BaseType_t app_runtime_init(void);

QueueHandle_t app_raw_frame_queue(void);
QueueHandle_t app_feature_queue(void);
QueueHandle_t app_ui_queue(void);
QueueHandle_t app_speech_queue(void);
QueueHandle_t app_ble_tx_queue(void);
SemaphoreHandle_t app_sensor_io_mutex(void);
SemaphoreHandle_t app_iic_mutex(void);
SemaphoreHandle_t app_voice_uart_mutex(void);

BaseType_t app_ui_post(const app_ui_msg_t *msg, TickType_t timeout);
BaseType_t app_speech_post_gbk(const uint8_t *gbk, uint16_t len, TickType_t timeout);
BaseType_t app_speech_post_phrase(app_speech_phrase_t phrase, TickType_t timeout);
BaseType_t app_ble_post_text(const char *text, TickType_t timeout);
void app_ble_log_line(const char *text);
uint8_t app_ble_log_get_text(char *dst, uint16_t dst_len);
void app_speech_set_volume(uint8_t volume);
uint8_t app_speech_get_volume(void);
void app_sensor_set_fps(uint8_t fps);
uint8_t app_sensor_get_fps(void);
void app_lcd_set_brightness(uint8_t percent);
uint8_t app_lcd_get_brightness(void);
void app_bluetooth_set_enabled(uint8_t enabled);
uint8_t app_bluetooth_is_enabled(void);
void app_bluetooth_set_connected(uint8_t connected);
void app_bluetooth_note_uart_rx(const char *text);
uint8_t app_bluetooth_is_connected(void);
void app_detection_set_enabled(uint8_t enabled);
uint8_t app_detection_is_enabled(void);
void app_vitals_detection_set_enabled(uint8_t enabled);
uint8_t app_vitals_detection_is_enabled(void);
void app_alarm_set_active(uint8_t active);
void app_alarm_set_source(uint8_t source, uint8_t active);
uint8_t app_alarm_is_active(void);

#endif
