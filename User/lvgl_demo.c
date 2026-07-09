/**
 ****************************************************************************************************
 * @file        lvgl_demo.c
 * @brief       FreeRTOS task entry and LVGL scheduler task.
 ****************************************************************************************************
 */

#include "lvgl_demo.h"

#include <stdio.h>
#include <string.h>

#include "./BSP/LED/led.h"
#include "./SYSTEM/delay/delay.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "app_runtime.h"
#include "app_verify.h"
#include "ad8232.h"
#include "atk_ble04.h"
#include "max30102.h"
#include "syn6288.h"
#include "tactile_sensor.h"
#include "ui_manager.h"
#include "App/ml/xgb_features.h"
#include "App/ml/xgb_infer.h"
#include "lvgl.h"
#include "lv_port_disp_template.h"
#include "lv_port_indev_template.h"

#define START_TASK_PRIO              1
#define START_STK_SIZE               256

#define LVGL_TASK_PRIO               5
#define LVGL_STK_SIZE                8192

#define LED_TASK_PRIO                1
#define LED_STK_SIZE                 256

#define LOGGER_TASK_PRIO             1
#define LOGGER_STK_SIZE              1024

#define MONITOR_TASK_PRIO            1
#define MONITOR_STK_SIZE             1024

#define SENSOR_TASK_PRIO             4
#define SENSOR_STK_SIZE              1536

#define PREPROC_TASK_PRIO            3
#define PREPROC_STK_SIZE             2048

#define INFER_TASK_PRIO              2
#define INFER_STK_SIZE               4096

#define SPEECH_TASK_PRIO             7
#define SPEECH_STK_SIZE              1536

#define BLE_TASK_PRIO                6
#define BLE_STK_SIZE                 1536

#define VITALS_TASK_PRIO             6
#define VITALS_STK_SIZE              2048

#define APP_XGB_BOOT_SELF_TEST       1U

/* 传感器 IIC 阵列约按 15fps 读取，任务周期按一帧约 67ms 设置。 */
#if TACTILE_SENSOR_USE_UART_MODULE
#define SENSOR_PERIOD_MS             10U
#else
#define SENSOR_PERIOD_MS             TACTILE_SENSOR_FRAME_PERIOD_MS
#endif
#define SENSOR_ACTIVE_THRESHOLD      8U
#define SENSOR_OFFLINE_TIMEOUT_MS    1000U
#define SPEECH_HEALTH_PERIOD_MS      5000U
#define SPEECH_HEALTH_TIMEOUT_MS     120U
#define SPEECH_HEALTH_OFFLINE        0U
#define SPEECH_HEALTH_ONLINE         1U
#define SPEECH_HEALTH_SKIPPED        2U
#define SPEECH_BOOT_DIRECT_TIMEOUT_MS 1000U
#define SPEECH_BOOT_READY_DELAY_MS   800U
#define SPEECH_IDLE_WAIT_MS          2200U
#define SPEECH_IDLE_POLL_MS          120U
#define SPEECH_MIN_TX_GAP_MS         950U
#define BLE_TASK_PERIOD_MS           10U
#define BLE_PC_RX_UI_TEXT_LEN        48U
#define BLE_PROB_IDLE_RAW            0.220f
#define BLE_PROB_HIGH_RAW            0.370f
#define BLE_PROB_IDLE_DISPLAY        12.0f
#define BLE_PROB_GATE_DISPLAY        62.0f
#define BLE_DIAG_PERIOD_MS           250U
#define BLE_DIAG_STALE_MS            1000U
#define BLE_SYS_PERIOD_MS            500U
#define BLE_VITALS_PERIOD_MS         40U
#define BLE_VITALS_METRIC_PERIOD_MS  200U
#define BLE_VITALS_STALE_MS          500U
#define BLE_VITALS_BATCH_SAMPLES     4U
#define BLE_WAVE_RING_SIZE           64U
#define BLE_DIAG_MARK_THRESHOLD      77U
#define BLE_DIAG_MARK_MIN_AREA       3U
#define VITALS_TASK_PERIOD_MS        10U
#define VITALS_UI_PERIOD_MS          10U
#define VITALS_MAX30102_PERIOD_MS    10U
#define VITALS_ALARM_HOLD_MS         5000U
#define VITALS_HR_LOW_BPM            50U
#define VITALS_HR_HIGH_BPM           120U
#define VITALS_SPO2_LOW_PERCENT      90U
#define VITALS_HR_OUTPUT_MIN_BPM     40U
#define VITALS_HR_OUTPUT_MAX_BPM     180U
#define VITALS_HR_FUSE_DIFF_BPM      12U
#define VITALS_HR_ECG_QUALITY_MIN    45U
#define VITALS_HR_PPG_QUALITY_MIN    18U
#define VITALS_SPO2_QUALITY_MIN      25U
#define VITALS_RESP_PPG_QUALITY_MIN  20U
#define VITALS_RESP_ECG_QUALITY_MIN  45U
#define VITALS_RESP_CHUNK_HZ         4U
#define VITALS_RESP_CHUNK_SAMPLES    ((1000U / VITALS_TASK_PERIOD_MS) / VITALS_RESP_CHUNK_HZ)
#define VITALS_RESP_CHUNKS_PER_MIN   (VITALS_RESP_CHUNK_HZ * 60U)
#define VITALS_RESP_MIN_BPM          6U
#define VITALS_RESP_MAX_BPM          36U
#define VITALS_RESP_MIN_INTERVAL     ((VITALS_RESP_CHUNKS_PER_MIN + VITALS_RESP_MAX_BPM - 1U) / VITALS_RESP_MAX_BPM)
#define VITALS_RESP_MAX_INTERVAL     ((VITALS_RESP_CHUNKS_PER_MIN + (VITALS_RESP_MIN_BPM / 2U)) / VITALS_RESP_MIN_BPM)
#define VITALS_RESP_INTERVAL_COUNT   4U
#define VITALS_PPG_HR_QUALITY_MIN    18U
#define VITALS_PPG_HR_INTERVAL_COUNT 5U
#define VITALS_PPG_HR_VALID_INTERVALS 2U
#define VITALS_PPG_HR_JUMP_LIMIT_PERCENT 45U
#define VITALS_PPG_HR_MIN_AMPLITUDE  18
#define VITALS_PPG_HR_REFRACTORY     ((MAX30102_SAMPLE_RATE_HZ * 28U) / 100U)
#define VITALS_PPG_HR_LOST_SAMPLES   (MAX30102_SAMPLE_RATE_HZ * 3U)
#define VITALS_PPG_HR_MIN_INTERVAL   ((60U * MAX30102_SAMPLE_RATE_HZ + VITALS_HR_OUTPUT_MAX_BPM - 1U) / VITALS_HR_OUTPUT_MAX_BPM)
#define VITALS_PPG_HR_MAX_INTERVAL   ((60U * MAX30102_SAMPLE_RATE_HZ + (VITALS_HR_OUTPUT_MIN_BPM / 2U)) / VITALS_HR_OUTPUT_MIN_BPM)
#define VITALS_PPG_HR_POLARITY_NONE  0U
#define VITALS_PPG_HR_POLARITY_POS   1U
#define VITALS_PPG_HR_POLARITY_NEG   2U

#define VITALS_HR_SOURCE_NONE        0U
#define VITALS_HR_SOURCE_ECG         1U
#define VITALS_HR_SOURCE_PPG         2U
#define VITALS_HR_SOURCE_FUSED       3U

#define VITALS_RESP_SOURCE_NONE      0U
#define VITALS_RESP_SOURCE_ECG       1U
#define VITALS_RESP_SOURCE_PPG       2U

#define BLE_VITALS_STATUS_AD_OK      0x01U
#define BLE_VITALS_STATUS_MAX_OK     0x02U
#define BLE_VITALS_STATUS_FINGER     0x04U
#define BLE_VITALS_STATUS_LEAD_OFF   0x08U
#define BLE_VITALS_STATUS_ALARM      0x10U

TaskHandle_t StartTask_Handler;
TaskHandle_t LVGLTask_Handler;
TaskHandle_t LEDTask_Handler;
TaskHandle_t LoggerTask_Handler;
TaskHandle_t MonitorTask_Handler;
TaskHandle_t SensorTask_Handler;
TaskHandle_t PreprocessTask_Handler;
TaskHandle_t InferenceTask_Handler;
TaskHandle_t SpeechTask_Handler;
TaskHandle_t BleTask_Handler;
TaskHandle_t VitalsTask_Handler;

typedef struct
{
    uint8_t valid;
    uint8_t bpm;
    uint8_t source;
    uint8_t ecg_valid;
    uint8_t ecg_bpm;
    uint8_t ppg_valid;
    uint8_t ppg_bpm;
} app_vitals_hr_result_t;

typedef struct
{
    uint8_t valid;
    uint8_t bpm;
    uint8_t source;
} app_vitals_resp_result_t;

typedef struct
{
    uint8_t source;
    uint8_t valid;
    uint8_t warmup_chunks;
    uint8_t interval_count;
    uint8_t bpm;
    uint16_t sample_count;
    uint32_t chunk_index;
    uint32_t last_peak_chunk;
    uint16_t intervals[VITALS_RESP_INTERVAL_COUNT];
    int32_t sample_abs_sum;
    int32_t env_dc;
    int32_t env_smooth;
    int32_t env_amp;
    int32_t prev_smooth;
    int32_t prev_slope;
} app_vitals_resp_estimator_t;

typedef struct
{
    uint8_t valid;
    uint8_t bpm;
    uint8_t interval_count;
    uint8_t interval_pos;
    uint8_t valid_peak_count;
    uint8_t refractory;
    uint8_t polarity;
    uint16_t intervals[VITALS_PPG_HR_INTERVAL_COUNT];
    uint16_t smoothed_interval;
    uint32_t sample_index;
    uint32_t last_peak_index;
    int32_t dc;
    int32_t smooth;
    int32_t prev_smooth;
    int32_t prev_slope;
    int32_t amp;
} app_vitals_ppg_hr_estimator_t;

typedef struct
{
    uint16_t ecg_raw;
    uint16_t ecg_filtered;
    uint8_t ecg_quality;
    uint8_t ecg_lead_off;
    uint8_t ad8232_ok;
    uint8_t max30102_ok;
    uint8_t present;
    uint8_t ppg_quality;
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
    uint8_t resp_rate_source;
    uint8_t alarm_active;
    int32_t ppg_value;
    uint32_t red_raw;
    uint32_t ir_raw;
    uint32_t ir_dc;
    uint32_t ir_ac;
    uint8_t perf_index_valid;
    uint16_t perf_index_x100;
} app_ble_vitals_snapshot_t;

typedef struct
{
    uint32_t seq;
    uint16_t ecg_raw;
    uint16_t ecg_filtered;
    int32_t ppg_value;
    uint8_t ppg_quality;
    uint8_t status;
} app_ble_wave_sample_t;

typedef struct
{
    xgb_result_t result;
    uint8_t data[APP_SENSOR_POINT_COUNT];
    uint8_t max_value;
    uint16_t active_points;
    uint8_t marker_row;
    uint8_t marker_col;
} app_ble_diag_snapshot_t;

static app_ble_diag_snapshot_t g_ble_diag_latest;
static uint32_t g_ble_diag_seq;
static uint32_t g_ble_diag_update_id;
static TickType_t g_ble_diag_tick;
static app_ble_vitals_snapshot_t g_ble_vitals_latest;
static app_ble_wave_sample_t g_ble_wave_ring[BLE_WAVE_RING_SIZE];
static uint32_t g_ble_vitals_update_id;
static TickType_t g_ble_vitals_tick;

void start_task(void *pvParameters);
void lvgl_task(void *pvParameters);
void led_task(void *pvParameters);
void logger_task(void *pvParameters);
void monitor_task(void *pvParameters);
void sensor_task(void *pvParameters);
void preprocess_task(void *pvParameters);
void inference_task(void *pvParameters);
void speech_task(void *pvParameters);
void ble_task(void *pvParameters);
void vitals_task(void *pvParameters);

static void lvgl_process_ui_messages(void);
static void post_simple_ui_msg(app_ui_msg_type_t type, const char *text, uint32_t value0, uint32_t value1);
static void post_sensor_ui_msg(const app_sensor_frame_t *frame, uint8_t max_value, uint16_t active_points, const char *text);
static void post_xgb_ui_msg(const xgb_result_t *result, const char *text);
static void post_ble_rx_ui_msg(const char *text);
static void post_vitals_ui_msg(const ad8232_signal_t *ad_signal, uint8_t ad8232_ok, uint8_t max30102_ok,
                               const max30102_result_t *result, const app_vitals_hr_result_t *hr_result,
                               const app_vitals_resp_result_t *resp_result, uint8_t alarm_active);
static app_vitals_hr_result_t app_vitals_fuse_heart_rate(const ad8232_signal_t *ad_signal, uint8_t ad8232_ok,
                                                         const max30102_result_t *result, uint8_t max30102_ok);
static app_vitals_resp_result_t app_vitals_update_resp_rate(app_vitals_resp_estimator_t *estimator,
                                                            const ad8232_signal_t *ad_signal, uint8_t ad8232_ok,
                                                            const max30102_result_t *result, uint8_t max30102_ok);
static void app_vitals_resp_reset(app_vitals_resp_estimator_t *estimator);
static void app_vitals_resp_add_interval(app_vitals_resp_estimator_t *estimator, uint16_t interval_chunks);
static void app_vitals_ppg_hr_reset(app_vitals_ppg_hr_estimator_t *estimator);
static uint8_t app_vitals_ppg_hr_update(app_vitals_ppg_hr_estimator_t *estimator,
                                        const max30102_result_t *result, uint8_t max30102_ok);
static void app_vitals_ppg_hr_add_interval(app_vitals_ppg_hr_estimator_t *estimator, uint16_t interval_samples);
static uint16_t app_vitals_ppg_hr_median_interval(const app_vitals_ppg_hr_estimator_t *estimator);
static uint16_t app_vitals_abs16_diff(uint16_t a, uint16_t b);
static uint8_t app_vitals_bpm_in_range(uint8_t bpm);
static uint8_t app_vitals_spo2_valid(uint8_t max30102_ok, const max30102_result_t *result);
static uint8_t app_vitals_perf_index_x100(uint8_t max30102_ok, const max30102_result_t *result, uint16_t *pi_x100);
static void ble_store_xgb_result(uint32_t seq, const xgb_result_t *result, const app_feature_frame_t *feature);
static uint8_t ble_copy_xgb_result(uint32_t *seq, app_ble_diag_snapshot_t *snapshot,
                                   uint32_t *update_id, TickType_t *update_tick);
static void ble_send_xgb_result_now(uint32_t seq, const app_ble_diag_snapshot_t *snapshot);
static void ble_send_latest_xgb_if_due(TickType_t now, TickType_t *last_send_tick,
                                       uint32_t *last_sent_update_id, uint8_t sta);
static void ble_send_system_status_if_due(TickType_t now, TickType_t *last_send_tick,
                                          uint32_t *last_status_mask);
static void ble_send_mode_state_if_changed(uint8_t *last_diag_enabled, uint8_t *last_vitals_enabled,
                                           uint32_t *last_diag_update_id,
                                           uint32_t *last_vitals_update_id);
static void ble_publish_link_state_if_changed(uint8_t sta, uint8_t *last_sta,
                                              uint32_t *last_diag_update_id,
                                              uint32_t *last_vitals_update_id);
static void ble_store_vitals_result(const ad8232_signal_t *ad_signal, uint8_t ad8232_ok, uint8_t max30102_ok,
                                    const max30102_result_t *result, const app_vitals_hr_result_t *hr_result,
                                    const app_vitals_resp_result_t *resp_result, uint8_t alarm_active);
static uint8_t ble_copy_vitals_result(app_ble_vitals_snapshot_t *snapshot,
                                      uint32_t *update_id, TickType_t *update_tick);
static uint8_t ble_copy_wave_batch(uint32_t last_sent_seq, app_ble_wave_sample_t *samples,
                                   uint8_t max_count, uint8_t *count, TickType_t *latest_tick);
static void ble_send_vitals_wave_batch_now(const app_ble_wave_sample_t *samples, uint8_t count);
static void ble_send_vitals_metric_now(uint32_t seq, const app_ble_vitals_snapshot_t *snapshot);
static void ble_send_latest_vitals_if_due(TickType_t now, TickType_t *last_send_tick,
                                          uint32_t *last_sent_update_id);
static uint8_t ble_vitals_status_bits(const app_ble_vitals_snapshot_t *snapshot);
static void ble_find_pressure_marker(const uint8_t *data, uint8_t *marker_row, uint8_t *marker_col);
static uint32_t ble_map_probability_percent(float raw_p_det);
static void ble_log_with_prefix(const char *prefix, const char *text);
static void app_xgb_run_boot_self_test(void);
static uint8_t speech_query_module_status(uint8_t *status);
static uint8_t speech_send_boot_phrase_direct(void);
static uint8_t speech_wait_module_ready(uint32_t wait_ms, uint8_t *status);

void lvgl_demo(void)
{
    BaseType_t runtime_ok;

    lv_init();
    lv_port_disp_init();
    lv_port_indev_init();
    tactile_sensor_init();
    syn6288_init(SYN6288_DEFAULT_BAUDRATE);
    atk_ble04_init(ATK_BLE04_DEFAULT_BAUDRATE);
    /*
     * Do not force-config ATK-BLE04 on every boot.  The baud sweep sends AT
     * commands at multiple baudrates and blocks for several seconds before
     * the LVGL boot screen appears.  Keep it as a manual recovery API only.
     */

    runtime_ok = app_runtime_init();
    if (runtime_ok != pdPASS)
    {
        while (1)
        {
            LED0_TOGGLE();
            delay_ms(100);
        }
    }

    app_xgb_run_boot_self_test();

    xTaskCreate((TaskFunction_t )start_task,
                (const char*    )"start_task",
                (uint16_t       )START_STK_SIZE,
                (void*          )NULL,
                (UBaseType_t    )START_TASK_PRIO,
                (TaskHandle_t*  )&StartTask_Handler);

    vTaskStartScheduler();

    while (1)
    {
        LED0_TOGGLE();
        delay_ms(100);
    }
}

void start_task(void *pvParameters)
{
    BaseType_t ret;

    (void)pvParameters;

    taskENTER_CRITICAL();

    ret = xTaskCreate((TaskFunction_t )led_task, "led_task", LED_STK_SIZE, NULL, LED_TASK_PRIO, &LEDTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_LED, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )logger_task, "logger_task", LOGGER_STK_SIZE, NULL, LOGGER_TASK_PRIO, &LoggerTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_LOGGER, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )monitor_task, "monitor_task", MONITOR_STK_SIZE, NULL, MONITOR_TASK_PRIO, &MonitorTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_MONITOR, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )sensor_task, "sensor_task", SENSOR_STK_SIZE, NULL, SENSOR_TASK_PRIO, &SensorTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_SENSOR, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )preprocess_task, "preproc_task", PREPROC_STK_SIZE, NULL, PREPROC_TASK_PRIO, &PreprocessTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_PREPROC, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )inference_task, "infer_task", INFER_STK_SIZE, NULL, INFER_TASK_PRIO, &InferenceTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_INFER, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )speech_task, "speech_task", SPEECH_STK_SIZE, NULL, SPEECH_TASK_PRIO, &SpeechTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_SPEECH, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )ble_task, "ble_task", BLE_STK_SIZE, NULL, BLE_TASK_PRIO, &BleTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_BLE, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )vitals_task, "vitals_task", VITALS_STK_SIZE, NULL, VITALS_TASK_PRIO, &VitalsTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_VITALS, ret == pdPASS);

    ret = xTaskCreate((TaskFunction_t )lvgl_task, "lvgl_task", LVGL_STK_SIZE, NULL, LVGL_TASK_PRIO, &LVGLTask_Handler);
    app_verify_note_task_create(APP_VERIFY_TASK_LVGL, ret == pdPASS);

    taskEXIT_CRITICAL();
    vTaskDelete(StartTask_Handler);
}

void lvgl_task(void *pvParameters)
{
    (void)pvParameters;

    ui_manager_init();

    while (1)
    {
        lvgl_process_ui_messages();
        ui_manager_tick();
        lv_timer_handler();
        app_verify_note_lvgl_handler();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void led_task(void *pvParameters)
{
    (void)pvParameters;

    while (1)
    {
        LED0_TOGGLE();
        app_verify_note_led_heartbeat();
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void logger_task(void *pvParameters)
{
    (void)pvParameters;

    while (1)
    {
        app_verify_note_logger_heartbeat();
        app_verify_print_runtime_summary();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void monitor_task(void *pvParameters)
{
    (void)pvParameters;

    while (1)
    {
        app_verify_note_monitor_heartbeat((uint32_t)xPortGetFreeHeapSize(),
                                          (uint32_t)xPortGetMinimumEverFreeHeapSize(),
                                          LVGLTask_Handler ? (uint32_t)uxTaskGetStackHighWaterMark(LVGLTask_Handler) : 0U,
                                          LoggerTask_Handler ? (uint32_t)uxTaskGetStackHighWaterMark(LoggerTask_Handler) : 0U,
                                          MonitorTask_Handler ? (uint32_t)uxTaskGetStackHighWaterMark(MonitorTask_Handler) : 0U,
                                          SensorTask_Handler ? (uint32_t)uxTaskGetStackHighWaterMark(SensorTask_Handler) : 0U,
                                          SpeechTask_Handler ? (uint32_t)uxTaskGetStackHighWaterMark(SpeechTask_Handler) : 0U);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void sensor_task(void *pvParameters)
{
    app_sensor_frame_t frame;
    TickType_t last_wake;
    TickType_t last_ok_tick;
    TickType_t last_publish_tick;
    uint32_t seq = 0U;
    uint8_t ok;
    uint8_t online;
    uint8_t sensor_fps;
    TickType_t publish_interval_ticks;

    (void)pvParameters;

    memset(&frame, 0, sizeof(frame));
    last_wake = xTaskGetTickCount();
    last_ok_tick = 0U;
    last_publish_tick = 0U;

    while (1)
    {
        frame.seq = ++seq;
        frame.tick_ms = (uint32_t)xTaskGetTickCount();
        frame.ok = 0U;

#if TACTILE_SENSOR_USE_UART_MODULE
        ok = tactile_sensor_read_frame(frame.data, APP_SENSOR_POINT_COUNT);
        frame.ok = ok;
#else
        if (xSemaphoreTake(app_sensor_io_mutex(), pdMS_TO_TICKS(10)) == pdTRUE)
        {
            ok = tactile_sensor_read_frame(frame.data, APP_SENSOR_POINT_COUNT);
            xSemaphoreGive(app_sensor_io_mutex());
            frame.ok = ok;
        }
#endif

        if (frame.ok != 0U)
        {
            last_ok_tick = xTaskGetTickCount();
            sensor_fps = app_sensor_get_fps();
            if (sensor_fps == 0U)
            {
                sensor_fps = 1U;
            }
            publish_interval_ticks = pdMS_TO_TICKS(1000U / sensor_fps);
            if (publish_interval_ticks == 0U)
            {
                publish_interval_ticks = 1U;
            }
            if ((last_publish_tick == 0U) ||
                ((xTaskGetTickCount() - last_publish_tick) >= publish_interval_ticks))
            {
                last_publish_tick = xTaskGetTickCount();
                xQueueOverwrite(app_raw_frame_queue(), &frame);
            }
        }
        else
        {
            online = ((last_ok_tick != 0U) &&
                      ((xTaskGetTickCount() - last_ok_tick) < pdMS_TO_TICKS(SENSOR_OFFLINE_TIMEOUT_MS))) ? 1U : 0U;
            if ((online == 0U) &&
                (frame.tick_ms >= SENSOR_OFFLINE_TIMEOUT_MS))
            {
                app_verify_note_sensor_frame(0U, 0U, 0U, 0U);
                post_sensor_ui_msg(&frame, 0U, 0U, "sensor read fail");
            }
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
    }
}

void preprocess_task(void *pvParameters)
{
    app_sensor_frame_t frame;
    app_feature_frame_t feature;
    uint32_t i;
    uint16_t sum;
    uint16_t active;
    uint8_t max_value;
    uint8_t min_value;

    (void)pvParameters;

    while (1)
    {
        if (xQueueReceive(app_raw_frame_queue(), &frame, portMAX_DELAY) != pdPASS)
        {
            continue;
        }

        memset(&feature, 0, sizeof(feature));
        feature.seq = frame.seq;
        feature.ok = frame.ok;
        memcpy(feature.data, frame.data, APP_SENSOR_POINT_COUNT);

        if (frame.ok)
        {
            sum = 0U;
            active = 0U;
            max_value = 0U;
            min_value = 0xFFU;

            for (i = 0U; i < APP_SENSOR_POINT_COUNT; i++)
            {
                uint8_t value = frame.data[i];
                sum = (uint16_t)(sum + value);
                if (value > max_value) max_value = value;
                if (value < min_value) min_value = value;
                if (value >= SENSOR_ACTIVE_THRESHOLD) active++;
            }

            feature.max_value = max_value;
            feature.min_value = min_value;
            feature.sum_value = sum;
            feature.active_points = active;

            app_verify_note_sensor_frame(1U, max_value, sum, active);
            app_verify_note_preprocess();
            xQueueOverwrite(app_feature_queue(), &feature);
            post_sensor_ui_msg(&frame, max_value, active, "sensor frame ok");
        }
    }
}

void inference_task(void *pvParameters)
{
    app_feature_frame_t feature;
    uint8_t window[XGB_FEATURE_WINDOW_LEN][XGB_MODEL_POINT_COUNT];
    uint8_t window_count;
    float ml_features[XGB_FEATURE_COUNT];
    xgb_result_t result;
    uint8_t confidence;

    (void)pvParameters;
    memset(window, 0, sizeof(window));
    window_count = 0U;

    while (1)
    {
        if (xQueueReceive(app_feature_queue(), &feature, portMAX_DELAY) != pdPASS)
        {
            continue;
        }

        if (feature.ok)
        {
            if (window_count < XGB_FEATURE_WINDOW_LEN)
            {
                memcpy(window[window_count], feature.data, APP_SENSOR_POINT_COUNT);
                window_count++;
            }
            else
            {
                memmove(window[0], window[1],
                        (XGB_FEATURE_WINDOW_LEN - 1U) * XGB_MODEL_POINT_COUNT);
                memcpy(window[XGB_FEATURE_WINDOW_LEN - 1U], feature.data, APP_SENSOR_POINT_COUNT);
            }

            if (window_count >= XGB_FEATURE_WINDOW_LEN)
            {
                xgb_features_extract_window_gui_u8(window, ml_features);
                xgb_infer_run(ml_features, &result);
                confidence = (uint8_t)((result.p_det * 100.0f) + 0.5f);
                if (confidence > 100U)
                {
                    confidence = 100U;
                }

                app_verify_note_inference(result.gate_open, confidence);
                app_alarm_set_active((app_detection_is_enabled() != 0U) && (result.gate_open != 0U));
                post_xgb_ui_msg(&result, result.gate_open ? "xgb gate open" : "xgb gate idle");
                if (app_detection_is_enabled() != 0U)
                {
                    ble_store_xgb_result(feature.seq, &result, &feature);
                }
            }
            else
            {
                app_alarm_set_active(0U);
            }
        }
        else
        {
            window_count = 0U;
            app_alarm_set_active(0U);
        }
    }
}

void ble_task(void *pvParameters)
{
    TickType_t last_wake;
    uint8_t last_sta;
    uint8_t sta;
    uint8_t enabled;
    uint8_t last_enabled;
    uint8_t rx_byte;
    char rx_line[64];
    uint16_t rx_len;
    app_ble_msg_t ble_msg;
    char tx_buf[256];
    int tx_len;
    TickType_t last_diag_tick;
    TickType_t last_sys_tick;
    uint32_t last_diag_update_id;
    uint32_t last_sys_status_mask;
    TickType_t last_vitals_tick;
    uint32_t last_vitals_update_id;
    uint8_t last_diag_enabled;
    uint8_t last_vitals_enabled;
    uint8_t prev_sta;

    (void)pvParameters;

    rx_len = 0U;
    last_sta = 0xFFU;
    last_enabled = 0xFFU;
    last_diag_tick = 0U;
    last_sys_tick = 0U;
    last_diag_update_id = 0U;
    last_sys_status_mask = 0xFFFFFFFFUL;
    last_vitals_tick = 0U;
    last_vitals_update_id = 0U;
    last_diag_enabled = 0xFFU;
    last_vitals_enabled = 0xFFU;
    memset(rx_line, 0, sizeof(rx_line));
    last_wake = xTaskGetTickCount();

    while (1)
    {
        enabled = app_bluetooth_is_enabled();
        sta = app_bluetooth_is_connected();

        if (last_enabled != enabled)
        {
            tx_len = snprintf(tx_buf, sizeof(tx_buf),
                              "{\"type\":\"ble\",\"enabled\":%u,\"stream\":1}\r\n",
                              (enabled != 0U) ? 1U : 0U);
            if ((tx_len > 0) && (tx_len < (int)sizeof(tx_buf)))
            {
                (void)atk_ble04_send((const uint8_t *)tx_buf, (uint16_t)tx_len, 100U);
                ble_log_with_prefix("TX ", tx_buf);
            }
            last_enabled = enabled;
        }

        prev_sta = last_sta;
        ble_publish_link_state_if_changed(sta, &last_sta,
                                          &last_diag_update_id,
                                          &last_vitals_update_id);
        if (prev_sta != last_sta)
        {
            last_diag_enabled = 0xFFU;
            last_vitals_enabled = 0xFFU;
        }

        while (atk_ble04_read_byte(&rx_byte) != 0U)
        {
            if ((rx_byte == '\r') || (rx_byte == '\n'))
            {
                if (rx_len != 0U)
                {
                    rx_line[rx_len] = '\0';
                    app_bluetooth_note_uart_rx(rx_line);
                    tx_len = snprintf(tx_buf, sizeof(tx_buf),
                                      "{\"src\":\"stm32h743\",\"type\":\"pc_rx\",\"text\":\"%s\"}\r\n",
                                      rx_line);
                    if ((tx_len > 0) && (tx_len < (int)sizeof(tx_buf)))
                    {
                        (void)atk_ble04_send((const uint8_t *)tx_buf, (uint16_t)tx_len, 100U);
                        ble_log_with_prefix("TX ", tx_buf);
                    }
                    ble_log_with_prefix("RX ", rx_line);
                    post_ble_rx_ui_msg(rx_line);
                    rx_len = 0U;
                    memset(rx_line, 0, sizeof(rx_line));
                }
            }
            else if ((rx_byte >= 0x20U) && (rx_byte <= 0x7EU) && (rx_len < (sizeof(rx_line) - 1U)))
            {
                if ((rx_byte == '\"') || (rx_byte == '\\'))
                {
                    rx_byte = ' ';
                }
                rx_line[rx_len] = (char)rx_byte;
                rx_len++;
            }
        }

        sta = app_bluetooth_is_connected();
        prev_sta = last_sta;
        ble_publish_link_state_if_changed(sta, &last_sta,
                                          &last_diag_update_id,
                                          &last_vitals_update_id);
        if (prev_sta != last_sta)
        {
            last_diag_enabled = 0xFFU;
            last_vitals_enabled = 0xFFU;
        }

        while (xQueueReceive(app_ble_tx_queue(), &ble_msg, 0U) == pdPASS)
        {
            if (atk_ble04_send_string(ble_msg.text, 100U) == HAL_OK)
            {
                ble_log_with_prefix("TX ", ble_msg.text);
            }
            else
            {
                app_ble_log_line("DROP BLE TX: BLE UART send fail");
            }
        }

        ble_send_mode_state_if_changed(&last_diag_enabled, &last_vitals_enabled,
                                       &last_diag_update_id,
                                       &last_vitals_update_id);
        ble_send_latest_xgb_if_due(xTaskGetTickCount(), &last_diag_tick,
                                   &last_diag_update_id, sta);
        ble_send_system_status_if_due(xTaskGetTickCount(), &last_sys_tick,
                                      &last_sys_status_mask);
        ble_send_latest_vitals_if_due(xTaskGetTickCount(), &last_vitals_tick,
                                      &last_vitals_update_id);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(BLE_TASK_PERIOD_MS));
    }
}

static void ble_publish_link_state_if_changed(uint8_t sta, uint8_t *last_sta,
                                              uint32_t *last_diag_update_id,
                                              uint32_t *last_vitals_update_id)
{
    char tx_buf[96];
    int tx_len;

    if ((last_sta == NULL) || (last_diag_update_id == NULL) || (last_vitals_update_id == NULL))
    {
        return;
    }

    if (sta == *last_sta)
    {
        return;
    }

    tx_len = snprintf(tx_buf, sizeof(tx_buf),
                      "{\"type\":\"link\",\"sta\":%u,\"connected\":%u}\r\n",
                      sta,
                      sta);
    if ((tx_len > 0) && (tx_len < (int)sizeof(tx_buf)))
    {
        (void)atk_ble04_send((const uint8_t *)tx_buf, (uint16_t)tx_len, 100U);
        ble_log_with_prefix("TX ", tx_buf);
    }

    if (sta != 0U)
    {
        (void)app_speech_post_phrase(APP_SPEECH_PHRASE_BLUETOOTH_CONNECTED, 0U);
    }
    else
    {
        *last_diag_update_id = 0U;
        *last_vitals_update_id = 0U;
    }

    *last_sta = sta;
}

static void ble_send_mode_state_if_changed(uint8_t *last_diag_enabled, uint8_t *last_vitals_enabled,
                                           uint32_t *last_diag_update_id,
                                           uint32_t *last_vitals_update_id)
{
    char tx_buf[96];
    int tx_len;
    uint8_t diag_enabled;
    uint8_t vitals_enabled;

    if ((last_diag_enabled == NULL) || (last_vitals_enabled == NULL) ||
        (last_diag_update_id == NULL) || (last_vitals_update_id == NULL))
    {
        return;
    }

    diag_enabled = app_detection_is_enabled();
    if (*last_diag_enabled != diag_enabled)
    {
        tx_len = snprintf(tx_buf, sizeof(tx_buf),
                          "{\"t\":\"dc\",\"en\":%u}\n",
                          (diag_enabled != 0U) ? 1U : 0U);
        if ((tx_len > 0) && (tx_len < (int)sizeof(tx_buf)))
        {
            (void)atk_ble04_send((const uint8_t *)tx_buf, (uint16_t)tx_len, 80U);
            ble_log_with_prefix("TX ", tx_buf);
        }
        taskENTER_CRITICAL();
        memset(&g_ble_diag_latest, 0, sizeof(g_ble_diag_latest));
        g_ble_diag_seq = 0U;
        g_ble_diag_update_id = 0U;
        g_ble_diag_tick = 0U;
        taskEXIT_CRITICAL();
        *last_diag_update_id = 0U;
        *last_diag_enabled = diag_enabled;
    }

    vitals_enabled = app_vitals_detection_is_enabled();
    if (*last_vitals_enabled != vitals_enabled)
    {
        tx_len = snprintf(tx_buf, sizeof(tx_buf),
                          "{\"t\":\"vc\",\"en\":%u}\n",
                          (vitals_enabled != 0U) ? 1U : 0U);
        if ((tx_len > 0) && (tx_len < (int)sizeof(tx_buf)))
        {
            (void)atk_ble04_send((const uint8_t *)tx_buf, (uint16_t)tx_len, 80U);
            ble_log_with_prefix("TX ", tx_buf);
        }
        taskENTER_CRITICAL();
        memset(&g_ble_vitals_latest, 0, sizeof(g_ble_vitals_latest));
        memset(g_ble_wave_ring, 0, sizeof(g_ble_wave_ring));
        g_ble_vitals_update_id = 0U;
        g_ble_vitals_tick = 0U;
        taskEXIT_CRITICAL();
        *last_vitals_update_id = 0U;
        *last_vitals_enabled = vitals_enabled;
    }
}

void vitals_task(void *pvParameters)
{
    TickType_t last_wake;
    TickType_t now;
    TickType_t last_ui_tick;
    TickType_t last_max_tick;
    TickType_t last_max_retry_tick;
    TickType_t abnormal_since_tick;
    uint16_t ecg_raw;
    uint32_t red_raw;
    uint32_t ir_raw;
    uint8_t ad_ok;
    uint8_t max_ok;
    uint8_t max_read_status;
    uint8_t max_samples_processed;
    uint8_t abnormal_now;
    uint8_t alarm_active;
    uint8_t vitals_enabled;
    uint8_t last_vitals_enabled;
    ad8232_signal_t ad_signal;
    max30102_result_t max_result;
    app_vitals_hr_result_t hr_result;
    app_vitals_resp_estimator_t resp_estimator;
    app_vitals_ppg_hr_estimator_t ppg_hr_estimator;
    app_vitals_resp_result_t resp_result;
    uint8_t ppg_hr_fallback;

    (void)pvParameters;

    memset(&max_result, 0, sizeof(max_result));
    memset(&ad_signal, 0, sizeof(ad_signal));
    memset(&hr_result, 0, sizeof(hr_result));
    memset(&resp_estimator, 0, sizeof(resp_estimator));
    memset(&ppg_hr_estimator, 0, sizeof(ppg_hr_estimator));
    memset(&resp_result, 0, sizeof(resp_result));
    ad_ok = ad8232_init();
    max_ok = 0U;
    if (xSemaphoreTake(app_iic_mutex(), pdMS_TO_TICKS(50)) == pdTRUE)
    {
        max_ok = max30102_init();
        xSemaphoreGive(app_iic_mutex());
    }

    ecg_raw = AD8232_ADC_MAX_VALUE / 2U;
    alarm_active = 0U;
    abnormal_since_tick = 0U;
    last_ui_tick = 0U;
    last_max_tick = 0U;
    last_max_retry_tick = 0U;
    last_vitals_enabled = 0U;
    last_wake = xTaskGetTickCount();

    while (1)
    {
        now = xTaskGetTickCount();
        vitals_enabled = app_vitals_detection_is_enabled();
        if (vitals_enabled == 0U)
        {
            if (last_vitals_enabled != 0U)
            {
                memset(&max_result, 0, sizeof(max_result));
                memset(&ad_signal, 0, sizeof(ad_signal));
                memset(&hr_result, 0, sizeof(hr_result));
                memset(&resp_result, 0, sizeof(resp_result));
                app_vitals_resp_reset(&resp_estimator);
                app_vitals_ppg_hr_reset(&ppg_hr_estimator);
                ecg_raw = AD8232_ADC_MAX_VALUE / 2U;
                alarm_active = 0U;
                abnormal_since_tick = 0U;
                last_ui_tick = 0U;
                last_max_tick = 0U;
                app_alarm_set_source(APP_ALARM_SOURCE_VITALS, 0U);
            }
            last_vitals_enabled = 0U;
            vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(VITALS_TASK_PERIOD_MS));
            continue;
        }

        if (last_vitals_enabled == 0U)
        {
            memset(&max_result, 0, sizeof(max_result));
            memset(&ad_signal, 0, sizeof(ad_signal));
            memset(&hr_result, 0, sizeof(hr_result));
            memset(&resp_result, 0, sizeof(resp_result));
            app_vitals_resp_reset(&resp_estimator);
            app_vitals_ppg_hr_reset(&ppg_hr_estimator);
            ecg_raw = AD8232_ADC_MAX_VALUE / 2U;
            alarm_active = 0U;
            abnormal_since_tick = 0U;
            last_ui_tick = 0U;
            last_max_tick = 0U;
            last_max_retry_tick = 0U;
            app_alarm_set_source(APP_ALARM_SOURCE_VITALS, 0U);
            last_vitals_enabled = 1U;
        }

        if (ad_ok == 0U)
        {
            ad_ok = ad8232_init();
        }
        ecg_raw = ad8232_read_raw();
        ad8232_process_sample(ecg_raw, &ad_signal);

        if (((now - last_max_tick) >= pdMS_TO_TICKS(VITALS_MAX30102_PERIOD_MS)) ||
            (last_max_tick == 0U))
        {
            last_max_tick = now;
            if (max_ok == 0U)
            {
                if (((now - last_max_retry_tick) >= pdMS_TO_TICKS(1000U)) ||
                    (last_max_retry_tick == 0U))
                {
                    last_max_retry_tick = now;
                    if (xSemaphoreTake(app_iic_mutex(), pdMS_TO_TICKS(20)) == pdTRUE)
                    {
                        max_ok = max30102_init();
                        xSemaphoreGive(app_iic_mutex());
                    }
                }
            }
            else if (xSemaphoreTake(app_iic_mutex(), pdMS_TO_TICKS(10)) == pdTRUE)
            {
                max_samples_processed = 0U;
                do
                {
                    max_read_status = max30102_read_sample(&red_raw, &ir_raw);
                    if (max_read_status == MAX30102_READ_OK)
                    {
                        max30102_process_sample(red_raw, ir_raw, &max_result);
                        ppg_hr_fallback = app_vitals_ppg_hr_update(&ppg_hr_estimator, &max_result, max_ok);
                        if ((ppg_hr_fallback != 0U) &&
                            ((max_result.heart_rate_valid == 0U) ||
                             (app_vitals_abs16_diff((uint16_t)max_result.heart_rate_bpm,
                                                    (uint16_t)ppg_hr_fallback) > 25U)))
                        {
                            max_result.heart_rate_valid = 1U;
                            max_result.heart_rate_bpm = ppg_hr_fallback;
                        }
                        max_samples_processed++;
                    }
                } while ((max_read_status == MAX30102_READ_OK) &&
                         (max_samples_processed < 4U));

                if (max_read_status == MAX30102_READ_ERROR)
                {
                    max_ok = 0U;
                    memset(&max_result, 0, sizeof(max_result));
                    app_vitals_ppg_hr_reset(&ppg_hr_estimator);
                }
                xSemaphoreGive(app_iic_mutex());
            }
        }

        abnormal_now = 0U;
        hr_result = app_vitals_fuse_heart_rate(&ad_signal, ad_ok, &max_result, max_ok);
        resp_result = app_vitals_update_resp_rate(&resp_estimator, &ad_signal, ad_ok, &max_result, max_ok);
        if ((hr_result.valid != 0U) &&
            ((hr_result.bpm < VITALS_HR_LOW_BPM) ||
             (hr_result.bpm > VITALS_HR_HIGH_BPM)))
        {
            abnormal_now = 1U;
        }
        if ((app_vitals_spo2_valid(max_ok, &max_result) != 0U) &&
            (max_result.spo2_percent < VITALS_SPO2_LOW_PERCENT))
        {
            abnormal_now = 1U;
        }

        if (abnormal_now != 0U)
        {
            if (abnormal_since_tick == 0U)
            {
                abnormal_since_tick = now;
            }
            alarm_active = ((now - abnormal_since_tick) >= pdMS_TO_TICKS(VITALS_ALARM_HOLD_MS)) ? 1U : 0U;
        }
        else
        {
            abnormal_since_tick = 0U;
            alarm_active = 0U;
        }
        app_alarm_set_source(APP_ALARM_SOURCE_VITALS, alarm_active);

        ble_store_vitals_result(&ad_signal, ad_ok, max_ok, &max_result, &hr_result, &resp_result, alarm_active);

        if (((now - last_ui_tick) >= pdMS_TO_TICKS(VITALS_UI_PERIOD_MS)) ||
            (last_ui_tick == 0U))
        {
            last_ui_tick = now;
            post_vitals_ui_msg(&ad_signal, ad_ok, max_ok, &max_result, &hr_result, &resp_result, alarm_active);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(VITALS_TASK_PERIOD_MS));
    }
}

void speech_task(void *pvParameters)
{
    app_speech_cmd_t cmd;
    HAL_StatusTypeDef hal_ret;
    uint8_t ok;
    uint8_t module_status;
    uint8_t status_link_ok = 0U;
    TickType_t last_health_tick = 0U;
    TickType_t last_tx_tick = 0U;

    (void)pvParameters;

    syn6288_init(SYN6288_DEFAULT_BAUDRATE);
    vTaskDelay(pdMS_TO_TICKS(SPEECH_BOOT_READY_DELAY_MS));
    if (xSemaphoreTake(app_voice_uart_mutex(), pdMS_TO_TICKS(200)) == pdTRUE)
    {
        (void)syn6288_resume(100U);
        (void)syn6288_stop(100U);
        xSemaphoreGive(app_voice_uart_mutex());
        vTaskDelay(pdMS_TO_TICKS(80U));
    }
    module_status = 0U;
    if (speech_query_module_status(&module_status) == SPEECH_HEALTH_ONLINE)
    {
        status_link_ok = 1U;
        app_verify_note_speech_module(1U, module_status);
    }
    else
    {
        app_verify_note_speech_module(0U, 0U);
    }
    app_verify_note_speech_result(speech_send_boot_phrase_direct());
    last_tx_tick = xTaskGetTickCount();

    while (1)
    {
        if (xQueueReceive(app_speech_queue(), &cmd, pdMS_TO_TICKS(100)) != pdPASS)
        {
            if ((xTaskGetTickCount() - last_health_tick) >= pdMS_TO_TICKS(SPEECH_HEALTH_PERIOD_MS))
            {
                uint8_t health_result;

                last_health_tick = xTaskGetTickCount();
                module_status = 0U;
                health_result = speech_query_module_status(&module_status);
                if (health_result == SPEECH_HEALTH_ONLINE)
                {
                    status_link_ok = 1U;
                    app_verify_note_speech_module(1U, module_status);
                }
                else if (health_result == SPEECH_HEALTH_OFFLINE)
                {
                    status_link_ok = 0U;
                    app_verify_note_speech_module(0U, 0U);
                }
            }
            continue;
        }

        ok = 0U;
        if (status_link_ok != 0U)
        {
            if (speech_wait_module_ready(SPEECH_IDLE_WAIT_MS, &module_status) == 0U)
            {
                if (xSemaphoreTake(app_voice_uart_mutex(), pdMS_TO_TICKS(200)) == pdTRUE)
                {
                    (void)syn6288_stop(100U);
                    xSemaphoreGive(app_voice_uart_mutex());
                    vTaskDelay(pdMS_TO_TICKS(80U));
                }
            }
        }
        else if (last_tx_tick != 0U)
        {
            TickType_t elapsed = xTaskGetTickCount() - last_tx_tick;
            TickType_t min_gap = pdMS_TO_TICKS(SPEECH_MIN_TX_GAP_MS);

            if (elapsed < min_gap)
            {
                vTaskDelay(min_gap - elapsed);
            }
        }

        if (xSemaphoreTake(app_voice_uart_mutex(), pdMS_TO_TICKS(500)) == pdTRUE)
        {
            (void)syn6288_resume(100U);
            vTaskDelay(pdMS_TO_TICKS(20U));
            hal_ret = syn6288_speak_gbk(cmd.gbk, cmd.len, 1000U);
            xSemaphoreGive(app_voice_uart_mutex());
            if (hal_ret == HAL_OK)
            {
                ok = 1U;
                last_tx_tick = xTaskGetTickCount();
            }
        }

        if (ok == 0U)
        {
            app_verify_note_speech_module(0U, 0U);
        }
        else
        {
            if (status_link_ok != 0U)
            {
                app_verify_note_speech_module(1U, module_status);
            }
        }
        app_verify_note_speech_result(ok);
        post_simple_ui_msg(APP_UI_MSG_SPEECH, ok ? "SYN6288 TX OK" : "SYN6288 TX FAIL", ok, 0U);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

static uint8_t speech_send_boot_phrase_direct(void)
{
    static const uint8_t boot_gbk[] = {
        '[', 'D', ']', '[', 'V', '1', '6', ']', '[', 'M', '0', ']', '[', 'T', '4', ']',
        0xBF, 0xAA, 0xBB, 0xFA
    };

    return (syn6288_speak_gbk(boot_gbk,
                              (uint16_t)sizeof(boot_gbk),
                              SPEECH_BOOT_DIRECT_TIMEOUT_MS) == HAL_OK) ? 1U : 0U;
}

static uint8_t speech_query_module_status(uint8_t *status)
{
    HAL_StatusTypeDef hal_ret;

    if (status == NULL)
    {
        return 0U;
    }

    if (xSemaphoreTake(app_voice_uart_mutex(), pdMS_TO_TICKS(30)) != pdTRUE)
    {
        return SPEECH_HEALTH_SKIPPED;
    }

    hal_ret = syn6288_query_status(status, SPEECH_HEALTH_TIMEOUT_MS);
    xSemaphoreGive(app_voice_uart_mutex());

    return (hal_ret == HAL_OK) ? SPEECH_HEALTH_ONLINE : SPEECH_HEALTH_OFFLINE;
}

static uint8_t speech_wait_module_ready(uint32_t wait_ms, uint8_t *status)
{
    TickType_t start_tick;
    TickType_t wait_ticks;

    start_tick = xTaskGetTickCount();
    wait_ticks = pdMS_TO_TICKS(wait_ms);
    if (status != NULL)
    {
        *status = 0U;
    }

    while ((xTaskGetTickCount() - start_tick) <= wait_ticks)
    {
        uint8_t module_status = 0U;
        uint8_t health_result;

        health_result = speech_query_module_status(&module_status);
        if (health_result == SPEECH_HEALTH_ONLINE)
        {
            if (status != NULL)
            {
                *status = module_status;
            }
            if (module_status != SYN6288_STATUS_BUSY)
            {
                return 1U;
            }
        }
        else if (health_result == SPEECH_HEALTH_SKIPPED)
        {
            return 1U;
        }

        vTaskDelay(pdMS_TO_TICKS(SPEECH_IDLE_POLL_MS));
    }

    return 0U;
}

static void lvgl_process_ui_messages(void)
{
    app_ui_msg_t msg;
    uint32_t i;

    for (i = 0U; i < 8U; i++)
    {
        if (xQueueReceive(app_ui_queue(), &msg, 0U) != pdPASS)
        {
            break;
        }

        ui_manager_process_message(&msg);
    }
}

static void post_simple_ui_msg(app_ui_msg_type_t type, const char *text, uint32_t value0, uint32_t value1)
{
    app_ui_msg_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.type = type;
    msg.tick_ms = (uint32_t)xTaskGetTickCount();
    msg.value0 = value0;
    msg.value1 = value1;

    if (text != NULL)
    {
        strncpy(msg.text, text, APP_UI_MSG_TEXT_LEN - 1U);
        msg.text[APP_UI_MSG_TEXT_LEN - 1U] = '\0';
    }

    (void)app_ui_post(&msg, 0U);
}

static void post_sensor_ui_msg(const app_sensor_frame_t *frame, uint8_t max_value, uint16_t active_points, const char *text)
{
    app_ui_msg_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.type = APP_UI_MSG_SENSOR;
    msg.tick_ms = (uint32_t)xTaskGetTickCount();
    msg.value0 = (uint32_t)max_value;
    msg.value1 = (uint32_t)active_points;

    if (frame != NULL)
    {
        msg.sensor_ok = frame->ok;
        if (frame->ok)
        {
            memcpy(msg.sensor_data, frame->data, APP_SENSOR_POINT_COUNT);
            msg.sensor_len = APP_SENSOR_POINT_COUNT;
        }
    }

    if (text != NULL)
    {
        strncpy(msg.text, text, APP_UI_MSG_TEXT_LEN - 1U);
        msg.text[APP_UI_MSG_TEXT_LEN - 1U] = '\0';
    }

    (void)app_ui_post(&msg, 0U);
}

static void post_xgb_ui_msg(const xgb_result_t *result, const char *text)
{
    app_ui_msg_t msg;

    if (result == NULL)
    {
        return;
    }

    memset(&msg, 0, sizeof(msg));
    msg.type = APP_UI_MSG_INFERENCE;
    msg.tick_ms = (uint32_t)xTaskGetTickCount();
    msg.value0 = result->gate_open;
    msg.value1 = (uint32_t)((result->p_det * 100.0f) + 0.5f);
    msg.ml_valid = 1U;
    msg.ml_gate_open = result->gate_open;
    msg.ml_size_class = result->size_class;
    msg.ml_depth_class = result->depth_class;
    msg.ml_p_det = result->p_det;
    msg.ml_size_cm = result->size_reg_cm;

    if (text != NULL)
    {
        strncpy(msg.text, text, APP_UI_MSG_TEXT_LEN - 1U);
        msg.text[APP_UI_MSG_TEXT_LEN - 1U] = '\0';
    }

    (void)app_ui_post(&msg, 0U);
}

static void post_ble_rx_ui_msg(const char *text)
{
    app_ui_msg_t msg;

    if (text == NULL)
    {
        return;
    }

    memset(&msg, 0, sizeof(msg));
    msg.type = APP_UI_MSG_BLE_RX;
    msg.tick_ms = (uint32_t)xTaskGetTickCount();
    strncpy(msg.text, text, BLE_PC_RX_UI_TEXT_LEN - 1U);
    msg.text[BLE_PC_RX_UI_TEXT_LEN - 1U] = '\0';

    (void)app_ui_post(&msg, 0U);
}

static uint8_t app_vitals_bpm_in_range(uint8_t bpm)
{
    return ((bpm >= VITALS_HR_OUTPUT_MIN_BPM) &&
            (bpm <= VITALS_HR_OUTPUT_MAX_BPM)) ? 1U : 0U;
}

static uint8_t app_vitals_spo2_valid(uint8_t max30102_ok, const max30102_result_t *result)
{
    if ((max30102_ok == 0U) || (result == NULL))
    {
        return 0U;
    }
    if ((result->present == 0U) ||
        (result->spo2_valid == 0U) ||
        (result->signal_quality < VITALS_SPO2_QUALITY_MIN))
    {
        return 0U;
    }

    return 1U;
}

static uint8_t app_vitals_perf_index_x100(uint8_t max30102_ok, const max30102_result_t *result, uint16_t *pi_x100)
{
    uint32_t value_x100;

    if (pi_x100 != NULL)
    {
        *pi_x100 = 0U;
    }

    if ((max30102_ok == 0U) || (result == NULL) || (pi_x100 == NULL))
    {
        return 0U;
    }
    if ((result->present == 0U) ||
        (result->signal_quality < VITALS_HR_PPG_QUALITY_MIN) ||
        (result->ir_dc == 0U) ||
        (result->ir_ac == 0U))
    {
        return 0U;
    }

    value_x100 = (uint32_t)((((uint64_t)result->ir_ac * 10000ULL) + (result->ir_dc / 2U)) /
                            (uint64_t)result->ir_dc);
    if ((value_x100 == 0U) || (value_x100 > 2500U))
    {
        return 0U;
    }

    *pi_x100 = (uint16_t)value_x100;
    return 1U;
}

static uint16_t app_vitals_abs16_diff(uint16_t a, uint16_t b)
{
    return (a >= b) ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

static void app_vitals_ppg_hr_reset(app_vitals_ppg_hr_estimator_t *estimator)
{
    if (estimator != NULL)
    {
        memset(estimator, 0, sizeof(*estimator));
    }
}

static uint16_t app_vitals_ppg_hr_median_interval(const app_vitals_ppg_hr_estimator_t *estimator)
{
    uint16_t values[VITALS_PPG_HR_INTERVAL_COUNT];
    uint8_t i;
    uint8_t j;
    uint16_t tmp;

    if ((estimator == NULL) || (estimator->interval_count == 0U))
    {
        return 0U;
    }

    for (i = 0U; i < estimator->interval_count; i++)
    {
        values[i] = estimator->intervals[i];
    }
    for (i = 1U; i < estimator->interval_count; i++)
    {
        tmp = values[i];
        j = i;
        while ((j > 0U) && (values[j - 1U] > tmp))
        {
            values[j] = values[j - 1U];
            j--;
        }
        values[j] = tmp;
    }

    return values[estimator->interval_count / 2U];
}

static void app_vitals_ppg_hr_add_interval(app_vitals_ppg_hr_estimator_t *estimator, uint16_t interval_samples)
{
    uint16_t median;
    uint16_t bpm;
    uint16_t diff;
    uint32_t limit;

    if (estimator == NULL)
    {
        return;
    }
    if ((interval_samples < VITALS_PPG_HR_MIN_INTERVAL) ||
        (interval_samples > VITALS_PPG_HR_MAX_INTERVAL))
    {
        return;
    }

    if ((estimator->smoothed_interval != 0U) && (estimator->interval_count >= 2U))
    {
        diff = app_vitals_abs16_diff(interval_samples, estimator->smoothed_interval);
        limit = ((uint32_t)estimator->smoothed_interval * VITALS_PPG_HR_JUMP_LIMIT_PERCENT) / 100U;
        if (limit < 3U)
        {
            limit = 3U;
        }
        if ((uint32_t)diff > limit)
        {
            if (interval_samples > estimator->smoothed_interval)
            {
                app_vitals_ppg_hr_reset(estimator);
            }
            return;
        }
    }

    estimator->intervals[estimator->interval_pos] = interval_samples;
    estimator->interval_pos++;
    if (estimator->interval_pos >= VITALS_PPG_HR_INTERVAL_COUNT)
    {
        estimator->interval_pos = 0U;
    }
    if (estimator->interval_count < VITALS_PPG_HR_INTERVAL_COUNT)
    {
        estimator->interval_count++;
    }

    median = app_vitals_ppg_hr_median_interval(estimator);
    if (median == 0U)
    {
        return;
    }
    if (estimator->smoothed_interval == 0U)
    {
        estimator->smoothed_interval = median;
    }
    else
    {
        estimator->smoothed_interval = (uint16_t)(((uint32_t)estimator->smoothed_interval * 3U +
                                                   (uint32_t)median + 2U) / 4U);
    }

    if (estimator->valid_peak_count < VITALS_PPG_HR_VALID_INTERVALS)
    {
        estimator->valid_peak_count++;
    }

    bpm = (uint16_t)((60U * MAX30102_SAMPLE_RATE_HZ +
                      (estimator->smoothed_interval / 2U)) /
                     estimator->smoothed_interval);
    if ((estimator->valid_peak_count >= VITALS_PPG_HR_VALID_INTERVALS) &&
        (bpm >= VITALS_HR_OUTPUT_MIN_BPM) &&
        (bpm <= VITALS_HR_OUTPUT_MAX_BPM))
    {
        estimator->bpm = (uint8_t)bpm;
        estimator->valid = 1U;
    }
}

static uint8_t app_vitals_ppg_hr_update(app_vitals_ppg_hr_estimator_t *estimator,
                                        const max30102_result_t *result, uint8_t max30102_ok)
{
    int32_t raw;
    int32_t detrended;
    int32_t slope;
    int32_t abs_smooth;
    int32_t threshold;
    uint8_t positive_peak;
    uint8_t negative_peak;
    uint8_t peak_candidate;
    uint16_t interval;

    if (estimator == NULL)
    {
        return 0U;
    }
    if ((max30102_ok == 0U) ||
        (result == NULL) ||
        (result->present == 0U) ||
        (result->signal_quality < VITALS_PPG_HR_QUALITY_MIN))
    {
        app_vitals_ppg_hr_reset(estimator);
        return 0U;
    }

    raw = result->ppg_value;
    estimator->sample_index++;
    if (estimator->sample_index == 1U)
    {
        estimator->dc = raw;
        estimator->smooth = 0;
        estimator->prev_smooth = 0;
        estimator->prev_slope = 0;
        estimator->amp = 0;
        return 0U;
    }

    estimator->dc = ((estimator->dc * 31) + raw) / 32;
    detrended = raw - estimator->dc;
    estimator->smooth = ((estimator->smooth * 3) + detrended) / 4;
    abs_smooth = (estimator->smooth >= 0) ? estimator->smooth : -estimator->smooth;
    estimator->amp = ((estimator->amp * 15) + abs_smooth) / 16;
    threshold = estimator->amp / 3;
    if (threshold < VITALS_PPG_HR_MIN_AMPLITUDE)
    {
        threshold = VITALS_PPG_HR_MIN_AMPLITUDE;
    }

    if (estimator->refractory > 0U)
    {
        estimator->refractory--;
    }

    slope = estimator->smooth - estimator->prev_smooth;
    positive_peak = ((estimator->prev_slope > 0) &&
                     (slope <= 0) &&
                     (estimator->prev_smooth > threshold)) ? 1U : 0U;
    negative_peak = ((estimator->prev_slope < 0) &&
                     (slope >= 0) &&
                     (estimator->prev_smooth < -threshold)) ? 1U : 0U;
    peak_candidate = 0U;

    if ((estimator->refractory == 0U) && ((positive_peak != 0U) || (negative_peak != 0U)))
    {
        if (estimator->polarity == VITALS_PPG_HR_POLARITY_NONE)
        {
            estimator->polarity = (negative_peak != 0U) ? VITALS_PPG_HR_POLARITY_NEG :
                                  VITALS_PPG_HR_POLARITY_POS;
        }

        if (((estimator->polarity == VITALS_PPG_HR_POLARITY_POS) && (positive_peak != 0U)) ||
            ((estimator->polarity == VITALS_PPG_HR_POLARITY_NEG) && (negative_peak != 0U)))
        {
            peak_candidate = 1U;
        }
    }

    if (peak_candidate != 0U)
    {
        if (estimator->last_peak_index == 0U)
        {
            estimator->last_peak_index = estimator->sample_index;
            estimator->refractory = VITALS_PPG_HR_REFRACTORY;
        }
        else
        {
            interval = (uint16_t)(estimator->sample_index - estimator->last_peak_index);
            estimator->last_peak_index = estimator->sample_index;
            estimator->refractory = VITALS_PPG_HR_REFRACTORY;
            app_vitals_ppg_hr_add_interval(estimator, interval);
        }
    }
    else if ((estimator->last_peak_index != 0U) &&
             ((estimator->sample_index - estimator->last_peak_index) > VITALS_PPG_HR_LOST_SAMPLES))
    {
        app_vitals_ppg_hr_reset(estimator);
    }

    estimator->prev_slope = slope;
    estimator->prev_smooth = estimator->smooth;

    return (estimator->valid != 0U) ? estimator->bpm : 0U;
}

static void app_vitals_resp_reset(app_vitals_resp_estimator_t *estimator)
{
    if (estimator != NULL)
    {
        memset(estimator, 0, sizeof(*estimator));
    }
}

static void app_vitals_resp_add_interval(app_vitals_resp_estimator_t *estimator, uint16_t interval_chunks)
{
    uint8_t i;
    uint8_t count;
    uint32_t sum;
    uint32_t bpm;

    if (estimator == NULL)
    {
        return;
    }
    if ((interval_chunks < VITALS_RESP_MIN_INTERVAL) ||
        (interval_chunks > VITALS_RESP_MAX_INTERVAL))
    {
        return;
    }

    if (estimator->interval_count < VITALS_RESP_INTERVAL_COUNT)
    {
        estimator->intervals[estimator->interval_count++] = interval_chunks;
    }
    else
    {
        for (i = 1U; i < VITALS_RESP_INTERVAL_COUNT; i++)
        {
            estimator->intervals[i - 1U] = estimator->intervals[i];
        }
        estimator->intervals[VITALS_RESP_INTERVAL_COUNT - 1U] = interval_chunks;
    }

    count = estimator->interval_count;
    sum = 0U;
    for (i = 0U; i < count; i++)
    {
        sum += estimator->intervals[i];
    }
    if (sum == 0U)
    {
        return;
    }

    bpm = (((uint32_t)VITALS_RESP_CHUNKS_PER_MIN * (uint32_t)count) + (sum / 2U)) / sum;
    if ((bpm < VITALS_RESP_MIN_BPM) || (bpm > VITALS_RESP_MAX_BPM))
    {
        return;
    }

    if ((estimator->valid != 0U) && (estimator->bpm != 0U))
    {
        bpm = (((uint32_t)estimator->bpm * 3U) + bpm + 2U) / 4U;
    }

    estimator->bpm = (uint8_t)bpm;
    estimator->valid = (count >= 2U) ? 1U : 0U;
}

static app_vitals_resp_result_t app_vitals_update_resp_rate(app_vitals_resp_estimator_t *estimator,
                                                            const ad8232_signal_t *ad_signal, uint8_t ad8232_ok,
                                                            const max30102_result_t *result, uint8_t max30102_ok)
{
    app_vitals_resp_result_t resp;
    uint8_t source;
    int32_t sample;
    int32_t abs_sample;

    memset(&resp, 0, sizeof(resp));
    if (estimator == NULL)
    {
        return resp;
    }

    source = VITALS_RESP_SOURCE_NONE;
    sample = 0;
    if ((max30102_ok != 0U) &&
        (result != NULL) &&
        (result->present != 0U) &&
        (result->signal_quality >= VITALS_RESP_PPG_QUALITY_MIN))
    {
        source = VITALS_RESP_SOURCE_PPG;
        sample = result->ppg_value;
    }
    else if ((ad8232_ok != 0U) &&
             (ad_signal != NULL) &&
             (ad_signal->lead_off == 0U) &&
             (ad_signal->quality >= VITALS_RESP_ECG_QUALITY_MIN))
    {
        source = VITALS_RESP_SOURCE_ECG;
        sample = (int32_t)ad_signal->filtered - (int32_t)(AD8232_ADC_MAX_VALUE / 2U);
    }

    if (source == VITALS_RESP_SOURCE_NONE)
    {
        app_vitals_resp_reset(estimator);
        return resp;
    }
    if (estimator->source != source)
    {
        app_vitals_resp_reset(estimator);
        estimator->source = source;
    }

    abs_sample = (sample >= 0) ? sample : -sample;
    estimator->sample_abs_sum += abs_sample;
    estimator->sample_count++;

    if (estimator->sample_count >= VITALS_RESP_CHUNK_SAMPLES)
    {
        int32_t env;
        int32_t detrended;
        int32_t abs_env;
        int32_t threshold;
        int32_t slope;

        env = estimator->sample_abs_sum / (int32_t)estimator->sample_count;
        estimator->sample_abs_sum = 0;
        estimator->sample_count = 0U;

        if (estimator->warmup_chunks < 255U)
        {
            estimator->warmup_chunks++;
        }

        if (estimator->chunk_index == 0U)
        {
            estimator->env_dc = env;
            estimator->env_smooth = 0;
            estimator->prev_smooth = 0;
            estimator->prev_slope = 0;
            estimator->env_amp = 0;
        }
        else
        {
            estimator->env_dc = ((estimator->env_dc * 31) + env) / 32;
            detrended = env - estimator->env_dc;
            estimator->env_smooth = ((estimator->env_smooth * 3) + detrended) / 4;
            abs_env = (estimator->env_smooth >= 0) ? estimator->env_smooth : -estimator->env_smooth;
            estimator->env_amp = ((estimator->env_amp * 15) + abs_env) / 16;
            threshold = estimator->env_amp / 3;
            if (threshold < 4)
            {
                threshold = 4;
            }

            slope = estimator->env_smooth - estimator->prev_smooth;
            if ((estimator->warmup_chunks >= 8U) &&
                (estimator->prev_slope > 0) &&
                (slope <= 0) &&
                (estimator->prev_smooth > threshold))
            {
                if (estimator->last_peak_chunk != 0U)
                {
                    uint32_t interval;

                    interval = estimator->chunk_index - estimator->last_peak_chunk;
                    if (interval <= 0xFFFFU)
                    {
                        app_vitals_resp_add_interval(estimator, (uint16_t)interval);
                    }
                }
                estimator->last_peak_chunk = estimator->chunk_index;
            }
            estimator->prev_slope = slope;
            estimator->prev_smooth = estimator->env_smooth;
        }

        estimator->chunk_index++;
    }

    if (estimator->valid != 0U)
    {
        resp.valid = 1U;
        resp.bpm = estimator->bpm;
        resp.source = estimator->source;
    }

    return resp;
}

static app_vitals_hr_result_t app_vitals_fuse_heart_rate(const ad8232_signal_t *ad_signal, uint8_t ad8232_ok,
                                                         const max30102_result_t *result, uint8_t max30102_ok)
{
    static uint8_t s_last_valid;
    static uint8_t s_last_bpm;
    app_vitals_hr_result_t fused;
    uint8_t ecg_quality;
    uint8_t ppg_quality;
    uint8_t ecg_score;
    uint8_t ppg_score;
    uint8_t candidate_bpm;
    uint8_t candidate_source;
    uint16_t weighted;
    uint16_t weight_sum;
    uint16_t diff;

    memset(&fused, 0, sizeof(fused));
    ecg_quality = 0U;
    ppg_quality = 0U;
    candidate_bpm = 0U;
    candidate_source = VITALS_HR_SOURCE_NONE;

    if ((ad8232_ok != 0U) &&
        (ad_signal != NULL) &&
        (ad_signal->lead_off == 0U) &&
        (ad_signal->heart_rate_valid != 0U) &&
        (ad_signal->quality >= VITALS_HR_ECG_QUALITY_MIN) &&
        (app_vitals_bpm_in_range(ad_signal->heart_rate_bpm) != 0U))
    {
        fused.ecg_valid = 1U;
        fused.ecg_bpm = ad_signal->heart_rate_bpm;
        ecg_quality = ad_signal->quality;
    }

    if ((max30102_ok != 0U) &&
        (result != NULL) &&
        (result->present != 0U) &&
        (result->heart_rate_valid != 0U) &&
        (result->signal_quality >= VITALS_HR_PPG_QUALITY_MIN) &&
        (app_vitals_bpm_in_range(result->heart_rate_bpm) != 0U))
    {
        fused.ppg_valid = 1U;
        fused.ppg_bpm = result->heart_rate_bpm;
        ppg_quality = result->signal_quality;
    }

    if ((fused.ecg_valid != 0U) && (fused.ppg_valid != 0U))
    {
        diff = (fused.ecg_bpm >= fused.ppg_bpm) ?
               (uint16_t)(fused.ecg_bpm - fused.ppg_bpm) :
               (uint16_t)(fused.ppg_bpm - fused.ecg_bpm);
        if (diff <= VITALS_HR_FUSE_DIFF_BPM)
        {
            ecg_score = (ecg_quality > 90U) ? 100U : (uint8_t)(ecg_quality + 10U);
            ppg_score = ppg_quality;
            weight_sum = (uint16_t)ecg_score + (uint16_t)ppg_score;
            weighted = ((uint16_t)fused.ecg_bpm * (uint16_t)ecg_score) +
                       ((uint16_t)fused.ppg_bpm * (uint16_t)ppg_score);
            candidate_bpm = (uint8_t)((weighted + (weight_sum / 2U)) / weight_sum);
            candidate_source = VITALS_HR_SOURCE_FUSED;
        }
        else if ((uint16_t)ecg_quality + 10U >= (uint16_t)ppg_quality)
        {
            candidate_bpm = fused.ecg_bpm;
            candidate_source = VITALS_HR_SOURCE_ECG;
        }
        else
        {
            candidate_bpm = fused.ppg_bpm;
            candidate_source = VITALS_HR_SOURCE_PPG;
        }
    }
    else if (fused.ecg_valid != 0U)
    {
        candidate_bpm = fused.ecg_bpm;
        candidate_source = VITALS_HR_SOURCE_ECG;
    }
    else if (fused.ppg_valid != 0U)
    {
        candidate_bpm = fused.ppg_bpm;
        candidate_source = VITALS_HR_SOURCE_PPG;
    }

    if (candidate_source == VITALS_HR_SOURCE_NONE)
    {
        s_last_valid = 0U;
        s_last_bpm = 0U;
        return fused;
    }

    if ((s_last_valid != 0U) && (app_vitals_bpm_in_range(s_last_bpm) != 0U))
    {
        diff = (candidate_bpm >= s_last_bpm) ?
               (uint16_t)(candidate_bpm - s_last_bpm) :
               (uint16_t)(s_last_bpm - candidate_bpm);
        if (diff <= 25U)
        {
            candidate_bpm = (uint8_t)(((uint16_t)s_last_bpm * 3U +
                                       (uint16_t)candidate_bpm + 2U) / 4U);
        }
    }

    fused.valid = 1U;
    fused.bpm = candidate_bpm;
    fused.source = candidate_source;
    s_last_valid = 1U;
    s_last_bpm = candidate_bpm;

    return fused;
}

static void post_vitals_ui_msg(const ad8232_signal_t *ad_signal, uint8_t ad8232_ok, uint8_t max30102_ok,
                               const max30102_result_t *result, const app_vitals_hr_result_t *hr_result,
                               const app_vitals_resp_result_t *resp_result, uint8_t alarm_active)
{
    app_ui_msg_t msg;
    uint8_t spo2_valid;
    uint16_t pi_x100;

    memset(&msg, 0, sizeof(msg));
    msg.type = APP_UI_MSG_VITALS;
    msg.tick_ms = (uint32_t)xTaskGetTickCount();
    if (ad_signal != NULL)
    {
        msg.ecg_value = ad_signal->raw;
        msg.ecg_filtered = ad_signal->filtered;
        msg.ecg_quality = ad_signal->quality;
        msg.ecg_lead_off = ad_signal->lead_off;
    }
    else
    {
        msg.ecg_value = AD8232_ADC_MAX_VALUE / 2U;
        msg.ecg_filtered = AD8232_ADC_MAX_VALUE / 2U;
        msg.ecg_quality = 0U;
        msg.ecg_lead_off = 1U;
    }
    msg.ad8232_ok = ad8232_ok;
    msg.max30102_ok = max30102_ok;
    msg.vitals_alarm = alarm_active;

    if (hr_result != NULL)
    {
        msg.heart_rate_valid = hr_result->valid;
        msg.heart_rate_bpm = hr_result->bpm;
        msg.heart_rate_source = hr_result->source;
        msg.ecg_heart_rate_valid = hr_result->ecg_valid;
        msg.ecg_heart_rate_bpm = hr_result->ecg_bpm;
        msg.ppg_heart_rate_valid = hr_result->ppg_valid;
        msg.ppg_heart_rate_bpm = hr_result->ppg_bpm;
    }
    if (resp_result != NULL)
    {
        msg.resp_rate_valid = resp_result->valid;
        msg.resp_rate_bpm = resp_result->bpm;
    }

    if (result != NULL)
    {
        spo2_valid = app_vitals_spo2_valid(max30102_ok, result);
        msg.spo2_valid = spo2_valid;
        msg.spo2_percent = (spo2_valid != 0U) ? result->spo2_percent : 0U;
        msg.ppg_value = result->ppg_value;
        msg.value0 = result->present;
        if (app_vitals_perf_index_x100(max30102_ok, result, &pi_x100) != 0U)
        {
            msg.perf_index_valid = 1U;
            msg.perf_index_x100 = pi_x100;
        }
    }

    (void)app_ui_post(&msg, 0U);
}

static void ble_log_with_prefix(const char *prefix, const char *text)
{
    char line[APP_BLE_LOG_LINE_LEN];
    uint16_t i;
    uint16_t used = 0U;
    char ch;

    if (text == NULL)
    {
        return;
    }

    if (prefix != NULL)
    {
        for (i = 0U; (prefix[i] != '\0') && (used < (APP_BLE_LOG_LINE_LEN - 1U)); i++)
        {
            line[used++] = prefix[i];
        }
    }

    for (i = 0U; (text[i] != '\0') && (used < (APP_BLE_LOG_LINE_LEN - 1U)); i++)
    {
        ch = text[i];
        if ((ch == '\r') || (ch == '\n'))
        {
            ch = ' ';
        }
        line[used++] = ch;
    }

    line[used] = '\0';
    app_ble_log_line(line);
}

static void ble_store_xgb_result(uint32_t seq, const xgb_result_t *result, const app_feature_frame_t *feature)
{
    app_ble_diag_snapshot_t snapshot;

    if (result == NULL)
    {
        return;
    }

    memset(&snapshot, 0, sizeof(snapshot));
    snapshot.result = *result;
    snapshot.marker_row = 0xFFU;
    snapshot.marker_col = 0xFFU;
    if (feature != NULL)
    {
        memcpy(snapshot.data, feature->data, APP_SENSOR_POINT_COUNT);
        snapshot.max_value = feature->max_value;
        snapshot.active_points = feature->active_points;
        ble_find_pressure_marker(feature->data, &snapshot.marker_row, &snapshot.marker_col);
    }

    taskENTER_CRITICAL();
    g_ble_diag_latest = snapshot;
    g_ble_diag_seq = seq;
    g_ble_diag_tick = xTaskGetTickCount();
    g_ble_diag_update_id++;
    if (g_ble_diag_update_id == 0U)
    {
        g_ble_diag_update_id = 1U;
    }
    taskEXIT_CRITICAL();
}

static uint8_t ble_copy_xgb_result(uint32_t *seq, app_ble_diag_snapshot_t *snapshot,
                                   uint32_t *update_id, TickType_t *update_tick)
{
    if ((seq == NULL) || (snapshot == NULL) || (update_id == NULL) || (update_tick == NULL))
    {
        return 0U;
    }

    taskENTER_CRITICAL();
    if (g_ble_diag_update_id == 0U)
    {
        taskEXIT_CRITICAL();
        return 0U;
    }

    *seq = g_ble_diag_seq;
    *snapshot = g_ble_diag_latest;
    *update_id = g_ble_diag_update_id;
    *update_tick = g_ble_diag_tick;
    taskEXIT_CRITICAL();

    return 1U;
}

static void ble_send_xgb_result_now(uint32_t seq, const app_ble_diag_snapshot_t *snapshot)
{
    char json[384];
    static const char hex[] = "0123456789ABCDEF";
    uint32_t prob_percent;
    uint32_t raw_x1000;
    uint32_t size_cm_x10;
    uint16_t pos;
    uint16_t i;
    int len;

    if (snapshot == NULL)
    {
        return;
    }

    prob_percent = ble_map_probability_percent(snapshot->result.p_det);
    raw_x1000 = (uint32_t)((snapshot->result.p_det * 1000.0f) + 0.5f);
    if (raw_x1000 > 1000U)
    {
        raw_x1000 = 1000U;
    }
    size_cm_x10 = (uint32_t)((snapshot->result.size_reg_cm * 10.0f) + 0.5f);

    len = snprintf(json, sizeof(json),
                   "{\"t\":\"d\",\"s\":%lu,\"g\":%u,\"pr\":%lu,\"rx\":%lu,"
                   "\"sz\":%lu,\"sc\":%u,\"dc\":%u,\"mr\":%u,\"mc\":%u,\"mx\":%u,\"ap\":%u,\"h\":\"",
                   (unsigned long)seq,
                   snapshot->result.gate_open,
                   (unsigned long)prob_percent,
                   (unsigned long)raw_x1000,
                   (unsigned long)size_cm_x10,
                   snapshot->result.size_class,
                   snapshot->result.depth_class,
                   snapshot->marker_row,
                   snapshot->marker_col,
                   snapshot->max_value,
                   snapshot->active_points);
    if ((len <= 0) || (len >= (int)sizeof(json)))
    {
        return;
    }
    pos = (uint16_t)len;

    for (i = 0U; i < APP_SENSOR_POINT_COUNT; i++)
    {
        if ((pos + 2U) >= sizeof(json))
        {
            return;
        }
        json[pos++] = hex[(snapshot->data[i] >> 4) & 0x0FU];
        json[pos++] = hex[snapshot->data[i] & 0x0FU];
    }
    if ((pos + 4U) >= sizeof(json))
    {
        return;
    }
    json[pos++] = '\"';
    json[pos++] = '}';
    json[pos++] = '\n';
    json[pos] = '\0';

    if (atk_ble04_send_string(json, 120U) != HAL_OK)
    {
        app_ble_log_line("DROP diagnosis: BLE UART send fail");
    }
}

static void ble_send_latest_xgb_if_due(TickType_t now, TickType_t *last_send_tick,
                                       uint32_t *last_sent_update_id, uint8_t sta)
{
    uint32_t seq;
    uint32_t update_id;
    TickType_t update_tick;
    app_ble_diag_snapshot_t snapshot;

    if ((last_send_tick == NULL) || (last_sent_update_id == NULL))
    {
        return;
    }
    (void)sta;

    if (app_detection_is_enabled() == 0U)
    {
        return;
    }

    if ((*last_send_tick != 0U) &&
        ((now - *last_send_tick) < pdMS_TO_TICKS(BLE_DIAG_PERIOD_MS)))
    {
        return;
    }

    if (ble_copy_xgb_result(&seq, &snapshot, &update_id, &update_tick) == 0U)
    {
        return;
    }

    if ((update_id == *last_sent_update_id) ||
        ((now - update_tick) > pdMS_TO_TICKS(BLE_DIAG_STALE_MS)))
    {
        return;
    }

    ble_send_xgb_result_now(seq, &snapshot);
    *last_send_tick = now;
    *last_sent_update_id = update_id;
}

static void ble_send_system_status_if_due(TickType_t now, TickType_t *last_send_tick,
                                          uint32_t *last_status_mask)
{
    const app_verify_status_t *status;
    uint8_t sensor_ok;
    uint8_t audio_ok;
    uint8_t model_ok;
    uint32_t status_mask;
    char json[APP_BLE_MSG_TEXT_LEN];
    int len;
    static uint32_t s_sys_seq;

    if ((last_send_tick == NULL) || (last_status_mask == NULL))
    {
        return;
    }

    status = app_verify_get_status();
    if (status == NULL)
    {
        return;
    }

    sensor_ok = ((status->sensor_last_ok != 0U) || (status->sensor_ack != 0U)) ? 1U : 0U;
    audio_ok = (status->speech_module_ok != 0U) ? 1U : 0U;
    model_ok = (status->model_loaded_ok != 0U) ? 1U : 0U;
    status_mask = ((uint32_t)sensor_ok) |
                  ((uint32_t)audio_ok << 1) |
                  ((uint32_t)model_ok << 2) |
                  ((uint32_t)app_bluetooth_is_enabled() << 3);

    if ((*last_send_tick != 0U) &&
        ((now - *last_send_tick) < pdMS_TO_TICKS(BLE_SYS_PERIOD_MS)) &&
        (status_mask == *last_status_mask))
    {
        return;
    }

    s_sys_seq++;
    len = snprintf(json, sizeof(json),
                   "{\"t\":\"sys\",\"s\":%lu,\"sensor\":%u,\"audio\":%u,\"model\":%u,"
                   "\"sf\":%lu,\"se\":%lu,\"inf\":%lu,\"ss\":%u}\n",
                   (unsigned long)s_sys_seq,
                   sensor_ok,
                   audio_ok,
                   model_ok,
                   (unsigned long)status->sensor_frame_count,
                   (unsigned long)status->sensor_fail_count,
                   (unsigned long)status->inference_count,
                   status->speech_last_status);

    if ((len > 0) && (len < (int)sizeof(json)))
    {
        if (atk_ble04_send_string(json, 80U) != HAL_OK)
        {
            app_ble_log_line("DROP system status: BLE UART send fail");
        }
        else
        {
            *last_send_tick = now;
            *last_status_mask = status_mask;
        }
    }
}

static void ble_store_vitals_result(const ad8232_signal_t *ad_signal, uint8_t ad8232_ok, uint8_t max30102_ok,
                                    const max30102_result_t *result, const app_vitals_hr_result_t *hr_result,
                                    const app_vitals_resp_result_t *resp_result, uint8_t alarm_active)
{
    app_ble_vitals_snapshot_t snapshot;
    uint8_t spo2_valid;
    uint16_t pi_x100;

    memset(&snapshot, 0, sizeof(snapshot));
    if (ad_signal != NULL)
    {
        snapshot.ecg_raw = ad_signal->raw;
        snapshot.ecg_filtered = ad_signal->filtered;
        snapshot.ecg_quality = ad_signal->quality;
        snapshot.ecg_lead_off = ad_signal->lead_off;
        snapshot.ecg_heart_rate_valid = ad_signal->heart_rate_valid;
        snapshot.ecg_heart_rate_bpm = ad_signal->heart_rate_bpm;
    }
    else
    {
        snapshot.ecg_raw = AD8232_ADC_MAX_VALUE / 2U;
        snapshot.ecg_filtered = AD8232_ADC_MAX_VALUE / 2U;
        snapshot.ecg_quality = 0U;
        snapshot.ecg_lead_off = 1U;
    }
    snapshot.ad8232_ok = ad8232_ok;
    snapshot.max30102_ok = max30102_ok;
    snapshot.alarm_active = alarm_active;
    if (hr_result != NULL)
    {
        snapshot.heart_rate_valid = hr_result->valid;
        snapshot.heart_rate_bpm = hr_result->bpm;
        snapshot.heart_rate_source = hr_result->source;
        snapshot.ecg_heart_rate_valid = hr_result->ecg_valid;
        snapshot.ecg_heart_rate_bpm = hr_result->ecg_bpm;
        snapshot.ppg_heart_rate_valid = hr_result->ppg_valid;
        snapshot.ppg_heart_rate_bpm = hr_result->ppg_bpm;
    }
    if (resp_result != NULL)
    {
        snapshot.resp_rate_valid = resp_result->valid;
        snapshot.resp_rate_bpm = resp_result->bpm;
        snapshot.resp_rate_source = resp_result->source;
    }

    if (result != NULL)
    {
        snapshot.present = result->present;
        snapshot.ppg_quality = result->signal_quality;
        snapshot.ppg_heart_rate_valid = result->heart_rate_valid;
        snapshot.ppg_heart_rate_bpm = result->heart_rate_bpm;
        spo2_valid = app_vitals_spo2_valid(max30102_ok, result);
        snapshot.spo2_valid = spo2_valid;
        snapshot.spo2_percent = (spo2_valid != 0U) ? result->spo2_percent : 0U;
        snapshot.ppg_value = result->ppg_value;
        snapshot.red_raw = result->red_raw;
        snapshot.ir_raw = result->ir_raw;
        snapshot.ir_dc = result->ir_dc;
        snapshot.ir_ac = result->ir_ac;
        if (app_vitals_perf_index_x100(max30102_ok, result, &pi_x100) != 0U)
        {
            snapshot.perf_index_valid = 1U;
            snapshot.perf_index_x100 = pi_x100;
        }
    }

    taskENTER_CRITICAL();
    g_ble_vitals_latest = snapshot;
    g_ble_vitals_update_id++;
    if (g_ble_vitals_update_id == 0U)
    {
        g_ble_vitals_update_id = 1U;
    }
    g_ble_vitals_tick = xTaskGetTickCount();
    g_ble_wave_ring[g_ble_vitals_update_id % BLE_WAVE_RING_SIZE].seq = g_ble_vitals_update_id;
    g_ble_wave_ring[g_ble_vitals_update_id % BLE_WAVE_RING_SIZE].ecg_raw = snapshot.ecg_raw;
    g_ble_wave_ring[g_ble_vitals_update_id % BLE_WAVE_RING_SIZE].ecg_filtered = snapshot.ecg_filtered;
    g_ble_wave_ring[g_ble_vitals_update_id % BLE_WAVE_RING_SIZE].ppg_value = snapshot.ppg_value;
    g_ble_wave_ring[g_ble_vitals_update_id % BLE_WAVE_RING_SIZE].ppg_quality = snapshot.ppg_quality;
    g_ble_wave_ring[g_ble_vitals_update_id % BLE_WAVE_RING_SIZE].status = ble_vitals_status_bits(&snapshot);
    taskEXIT_CRITICAL();
}

static uint8_t ble_copy_vitals_result(app_ble_vitals_snapshot_t *snapshot,
                                      uint32_t *update_id, TickType_t *update_tick)
{
    if ((snapshot == NULL) || (update_id == NULL) || (update_tick == NULL))
    {
        return 0U;
    }

    taskENTER_CRITICAL();
    if (g_ble_vitals_update_id == 0U)
    {
        taskEXIT_CRITICAL();
        return 0U;
    }

    *snapshot = g_ble_vitals_latest;
    *update_id = g_ble_vitals_update_id;
    *update_tick = g_ble_vitals_tick;
    taskEXIT_CRITICAL();

    return 1U;
}

static uint8_t ble_copy_wave_batch(uint32_t last_sent_seq, app_ble_wave_sample_t *samples,
                                   uint8_t max_count, uint8_t *count, TickType_t *latest_tick)
{
    uint32_t latest_seq;
    uint32_t start_seq;
    uint32_t available;
    uint8_t n;
    uint8_t i;
    app_ble_wave_sample_t sample;

    if ((samples == NULL) || (count == NULL) || (latest_tick == NULL) || (max_count == 0U))
    {
        return 0U;
    }

    *count = 0U;

    taskENTER_CRITICAL();
    latest_seq = g_ble_vitals_update_id;
    *latest_tick = g_ble_vitals_tick;
    if (latest_seq == 0U)
    {
        taskEXIT_CRITICAL();
        return 0U;
    }

    if ((last_sent_seq == 0U) || (last_sent_seq >= latest_seq) ||
        ((latest_seq - last_sent_seq) > (BLE_WAVE_RING_SIZE - max_count)))
    {
        start_seq = (latest_seq >= (uint32_t)max_count) ? (latest_seq - (uint32_t)max_count + 1U) : 1U;
    }
    else
    {
        start_seq = last_sent_seq + 1U;
    }

    available = latest_seq - start_seq + 1U;
    n = (available > max_count) ? max_count : (uint8_t)available;
    for (i = 0U; i < n; i++)
    {
        sample = g_ble_wave_ring[(start_seq + i) % BLE_WAVE_RING_SIZE];
        if (sample.seq != (start_seq + i))
        {
            taskEXIT_CRITICAL();
            return 0U;
        }
        samples[i] = sample;
    }
    taskEXIT_CRITICAL();

    *count = n;
    return (n != 0U) ? 1U : 0U;
}

static void ble_send_vitals_wave_batch_now(const app_ble_wave_sample_t *samples, uint8_t count)
{
    char json[APP_BLE_MSG_TEXT_LEN];
    uint16_t pos;
    uint8_t i;
    int len;

    if ((samples == NULL) || (count == 0U))
    {
        return;
    }

    len = snprintf(json, sizeof(json),
                   "{\"t\":\"wv\",\"s\":%lu,\"dt\":%u,\"n\":%u,\"e\":[",
                   (unsigned long)samples[0].seq,
                   (unsigned int)VITALS_TASK_PERIOD_MS,
                   count);
    if ((len <= 0) || (len >= (int)sizeof(json)))
    {
        return;
    }
    pos = (uint16_t)len;

    for (i = 0U; i < count; i++)
    {
        len = snprintf(&json[pos], sizeof(json) - pos, "%s%u",
                       (i == 0U) ? "" : ",",
                       samples[i].ecg_filtered);
        if ((len <= 0) || (len >= (int)(sizeof(json) - pos)))
        {
            return;
        }
        pos = (uint16_t)(pos + (uint16_t)len);
    }

    len = snprintf(&json[pos], sizeof(json) - pos, "],\"p\":[");
    if ((len <= 0) || (len >= (int)(sizeof(json) - pos)))
    {
        return;
    }
    pos = (uint16_t)(pos + (uint16_t)len);

    for (i = 0U; i < count; i++)
    {
        len = snprintf(&json[pos], sizeof(json) - pos, "%s%ld",
                       (i == 0U) ? "" : ",",
                       (long)samples[i].ppg_value);
        if ((len <= 0) || (len >= (int)(sizeof(json) - pos)))
        {
            return;
        }
        pos = (uint16_t)(pos + (uint16_t)len);
    }

    len = snprintf(&json[pos], sizeof(json) - pos, "],\"q\":%u,\"st\":%u}\n",
                   samples[count - 1U].ppg_quality,
                   samples[count - 1U].status);
    if ((len <= 0) || (len >= (int)(sizeof(json) - pos)))
    {
        return;
    }

    if (atk_ble04_send_string(json, 120U) != HAL_OK)
    {
        app_ble_log_line("DROP vitals wave batch: BLE UART send fail");
    }
}

static void ble_send_vitals_metric_now(uint32_t seq, const app_ble_vitals_snapshot_t *snapshot)
{
    char json[APP_BLE_MSG_TEXT_LEN];
    int len;
    uint8_t status;

    if (snapshot == NULL)
    {
        return;
    }

    status = ble_vitals_status_bits(snapshot);
    len = snprintf(json, sizeof(json),
                   "{\"t\":\"m\",\"s\":%lu,\"hr\":%u,\"hv\":%u,\"so\":%u,\"sv\":%u,"
                   "\"hs\":%u,\"ehr\":%u,\"ehv\":%u,\"phr\":%u,\"phv\":%u,"
                   "\"rr\":%u,\"rv\":%u,\"rs\":%u,\"eq\":%u,\"pq\":%u,\"st\":%u,"
                   "\"ir\":%lu,\"red\":%lu,\"ia\":%lu,\"id\":%lu,\"pix\":%u,\"piv\":%u}\n",
                   (unsigned long)seq,
                   snapshot->heart_rate_bpm,
                   snapshot->heart_rate_valid,
                   snapshot->spo2_percent,
                   snapshot->spo2_valid,
                   snapshot->heart_rate_source,
                   snapshot->ecg_heart_rate_bpm,
                   snapshot->ecg_heart_rate_valid,
                   snapshot->ppg_heart_rate_bpm,
                   snapshot->ppg_heart_rate_valid,
                   snapshot->resp_rate_bpm,
                   snapshot->resp_rate_valid,
                   snapshot->resp_rate_source,
                   snapshot->ecg_quality,
                   snapshot->ppg_quality,
                   status,
                   (unsigned long)snapshot->ir_raw,
                   (unsigned long)snapshot->red_raw,
                   (unsigned long)snapshot->ir_ac,
                   (unsigned long)snapshot->ir_dc,
                   snapshot->perf_index_x100,
                   snapshot->perf_index_valid);

    if ((len > 0) && (len < (int)sizeof(json)))
    {
        if (atk_ble04_send_string(json, 80U) != HAL_OK)
        {
            app_ble_log_line("DROP vitals metric: BLE UART send fail");
        }
    }
}

static void ble_send_latest_vitals_if_due(TickType_t now, TickType_t *last_send_tick,
                                          uint32_t *last_sent_update_id)
{
    app_ble_vitals_snapshot_t snapshot;
    app_ble_wave_sample_t wave_samples[BLE_VITALS_BATCH_SAMPLES];
    uint32_t update_id;
    TickType_t update_tick;
    TickType_t latest_wave_tick;
    uint8_t wave_count;
    static TickType_t s_last_metric_tick;
    static uint32_t s_last_metric_update_id;

    if ((last_send_tick == NULL) || (last_sent_update_id == NULL))
    {
        return;
    }

    if (app_vitals_detection_is_enabled() == 0U)
    {
        return;
    }

    if (((*last_send_tick == 0U) ||
         ((now - *last_send_tick) >= pdMS_TO_TICKS(BLE_VITALS_PERIOD_MS))) &&
        (ble_copy_wave_batch(*last_sent_update_id, wave_samples, BLE_VITALS_BATCH_SAMPLES,
                             &wave_count, &latest_wave_tick) != 0U) &&
        ((now - latest_wave_tick) <= pdMS_TO_TICKS(BLE_VITALS_STALE_MS)))
    {
        ble_send_vitals_wave_batch_now(wave_samples, wave_count);
        *last_send_tick = now;
        *last_sent_update_id = wave_samples[wave_count - 1U].seq;
    }

    if (ble_copy_vitals_result(&snapshot, &update_id, &update_tick) == 0U)
    {
        return;
    }

    if ((now - update_tick) > pdMS_TO_TICKS(BLE_VITALS_STALE_MS))
    {
        return;
    }

    if ((s_last_metric_tick == 0U) ||
        ((now - s_last_metric_tick) >= pdMS_TO_TICKS(BLE_VITALS_METRIC_PERIOD_MS)) ||
        (snapshot.alarm_active != 0U) ||
        (update_id == 1U))
    {
        if (s_last_metric_update_id != update_id)
        {
            ble_send_vitals_metric_now(update_id, &snapshot);
            s_last_metric_tick = now;
            s_last_metric_update_id = update_id;
        }
    }
}

static uint8_t ble_vitals_status_bits(const app_ble_vitals_snapshot_t *snapshot)
{
    uint8_t status;

    if (snapshot == NULL)
    {
        return 0U;
    }

    status = 0U;
    if (snapshot->ad8232_ok != 0U)
    {
        status |= BLE_VITALS_STATUS_AD_OK;
    }
    if (snapshot->max30102_ok != 0U)
    {
        status |= BLE_VITALS_STATUS_MAX_OK;
    }
    if (snapshot->present != 0U)
    {
        status |= BLE_VITALS_STATUS_FINGER;
    }
    if (snapshot->ecg_lead_off != 0U)
    {
        status |= BLE_VITALS_STATUS_LEAD_OFF;
    }
    if (snapshot->alarm_active != 0U)
    {
        status |= BLE_VITALS_STATUS_ALARM;
    }

    return status;
}

static void ble_find_pressure_marker(const uint8_t *data, uint8_t *marker_row, uint8_t *marker_col)
{
    uint32_t sum_row = 0U;
    uint32_t sum_col = 0U;
    uint32_t sum_weight = 0U;
    uint8_t row;
    uint8_t col;
    uint8_t count = 0U;
    uint8_t max_value = 0U;

    if ((marker_row == NULL) || (marker_col == NULL))
    {
        return;
    }

    *marker_row = 0xFFU;
    *marker_col = 0xFFU;

    if (data == NULL)
    {
        return;
    }

    for (row = 0U; row < APP_SENSOR_ROW_COUNT; row++)
    {
        for (col = 0U; col < APP_SENSOR_COL_COUNT; col++)
        {
            uint8_t value = data[(row * APP_SENSOR_COL_COUNT) + col];
            if (value > max_value)
            {
                max_value = value;
            }
        }
    }

    if (max_value == 0U)
    {
        return;
    }

    for (row = 0U; row < APP_SENSOR_ROW_COUNT; row++)
    {
        for (col = 0U; col < APP_SENSOR_COL_COUNT; col++)
        {
            uint8_t value = data[(row * APP_SENSOR_COL_COUNT) + col];
            uint8_t norm = (uint8_t)(((uint16_t)value * 255U) / max_value);
            if (norm > BLE_DIAG_MARK_THRESHOLD)
            {
                count++;
                sum_row += (uint32_t)row * norm;
                sum_col += (uint32_t)col * norm;
                sum_weight += norm;
            }
        }
    }

    if ((count < BLE_DIAG_MARK_MIN_AREA) || (sum_weight == 0U))
    {
        return;
    }

    *marker_row = (uint8_t)(sum_row / sum_weight);
    *marker_col = (uint8_t)(sum_col / sum_weight);
}

static uint32_t ble_map_probability_percent(float raw_p_det)
{
    float mapped;
    float gate_raw;
    float high_raw;

    if (raw_p_det <= 0.0f)
    {
        return 0U;
    }

    gate_raw = XGB_DET_THRESHOLD;
    high_raw = BLE_PROB_HIGH_RAW;
    if (gate_raw <= BLE_PROB_IDLE_RAW)
    {
        gate_raw = BLE_PROB_IDLE_RAW + 0.001f;
    }
    if (high_raw <= gate_raw)
    {
        high_raw = gate_raw + 0.001f;
    }

    if (raw_p_det <= BLE_PROB_IDLE_RAW)
    {
        mapped = (raw_p_det / BLE_PROB_IDLE_RAW) * BLE_PROB_IDLE_DISPLAY;
    }
    else if (raw_p_det < gate_raw)
    {
        mapped = BLE_PROB_IDLE_DISPLAY +
                 ((raw_p_det - BLE_PROB_IDLE_RAW) *
                  (BLE_PROB_GATE_DISPLAY - BLE_PROB_IDLE_DISPLAY) /
                  (gate_raw - BLE_PROB_IDLE_RAW));
    }
    else
    {
        mapped = BLE_PROB_GATE_DISPLAY +
                 ((raw_p_det - gate_raw) *
                  (100.0f - BLE_PROB_GATE_DISPLAY) /
                  (high_raw - gate_raw));
    }

    if (mapped < 0.0f)
    {
        mapped = 0.0f;
    }
    if (mapped > 100.0f)
    {
        mapped = 100.0f;
    }

    return (uint32_t)(mapped + 0.5f);
}

static void app_xgb_run_boot_self_test(void)
{
#if APP_XGB_BOOT_SELF_TEST
    float feature_err;
    float p_det_err;
    float size_err;
    uint32_t feature_err_ppm;
    uint32_t p_det_err_ppm;
    uint32_t size_err_ppm;
    uint8_t ok;

    feature_err = 0.0f;
    p_det_err = 0.0f;
    size_err = 0.0f;
    ok = xgb_infer_self_test(&feature_err, &p_det_err, &size_err);

    feature_err_ppm = (uint32_t)((feature_err * 1000000.0f) + 0.5f);
    p_det_err_ppm = (uint32_t)((p_det_err * 1000000.0f) + 0.5f);
    size_err_ppm = (uint32_t)((size_err * 1000000.0f) + 0.5f);
    app_verify_note_model_status(ok, feature_err_ppm, p_det_err_ppm, size_err_ppm);

    printf("[XGB] golden self-test %s, feature_err=%lu ppm, p_det_err=%lu ppm, size_err=%lu ppm\r\n",
           ok ? "OK" : "FAIL",
           feature_err_ppm,
           p_det_err_ppm,
           size_err_ppm);
#else
    app_verify_note_model_status(1U, 0UL, 0UL, 0UL);
#endif
}
