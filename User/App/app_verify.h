#ifndef __APP_VERIFY_H
#define __APP_VERIFY_H

#include <stdint.h>
#include "./SYSTEM/sys/sys.h"

#define APP_VERIFY_TASK_LED       (1UL << 0)
#define APP_VERIFY_TASK_LOGGER    (1UL << 1)
#define APP_VERIFY_TASK_MONITOR   (1UL << 2)
#define APP_VERIFY_TASK_LVGL      (1UL << 3)
#define APP_VERIFY_TASK_SENSOR    (1UL << 4)
#define APP_VERIFY_TASK_PREPROC   (1UL << 5)
#define APP_VERIFY_TASK_INFER     (1UL << 6)
#define APP_VERIFY_TASK_SPEECH    (1UL << 7)
#define APP_VERIFY_TASK_BLE       (1UL << 8)
#define APP_VERIFY_TASK_VITALS    (1UL << 9)

typedef struct
{
    uint32_t sysclk_hz;
    uint32_t hclk_hz;
    uint32_t pclk1_hz;
    uint32_t pclk2_hz;
    uint8_t icache_on;
    uint8_t dcache_on;
    uint8_t clock_ok;

    uint8_t sdram_ok;
    uint8_t iic_bus_ok;
    uint8_t sensor_ack;
    uint8_t sensor_i2c_addr;
    uint8_t sensor_reg0_read_ok;
    uint8_t sensor_reg0_first_byte;

    uint8_t touch_calibration_requested;
    uint8_t lcd_ready;
    uint16_t lcd_id;
    uint16_t lcd_width;
    uint16_t lcd_height;
    uint8_t touch_ready;
    uint8_t touch_is_capacitive;
    uint16_t touch_last_x;
    uint16_t touch_last_y;
    uint32_t touch_press_count;

    uint32_t task_create_ok_mask;
    uint32_t task_create_fail_mask;
    uint32_t led_heartbeat_count;
    uint32_t logger_heartbeat_count;
    uint32_t monitor_heartbeat_count;
    uint32_t lvgl_handler_count;
    uint32_t lvgl_button_click_count;

    uint32_t sensor_frame_count;
    uint32_t sensor_fail_count;
    uint8_t sensor_last_ok;
    uint8_t sensor_max_value;
    uint16_t sensor_sum_value;
    uint16_t sensor_active_points;

    uint32_t preprocess_count;
    uint32_t inference_count;
    uint8_t inference_has_pressure;
    uint8_t inference_confidence;
    uint8_t model_loaded_ok;
    uint32_t model_feature_err_ppm;
    uint32_t model_p_det_err_ppm;
    uint32_t model_size_err_ppm;

    uint32_t speech_request_count;
    uint32_t speech_sent_count;
    uint32_t speech_fail_count;
    uint8_t speech_module_ok;
    uint8_t speech_last_status;

    uint32_t free_heap_bytes;
    uint32_t min_free_heap_bytes;
    uint32_t lvgl_stack_high_water;
    uint32_t logger_stack_high_water;
    uint32_t monitor_stack_high_water;
    uint32_t sensor_stack_high_water;
    uint32_t speech_stack_high_water;
} app_verify_status_t;

void app_verify_boot_checks(uint8_t touch_calibration_requested);
const app_verify_status_t *app_verify_get_status(void);

void app_verify_note_lcd_ready(uint16_t id, uint16_t width, uint16_t height);
void app_verify_note_touch_ready(uint8_t touchtype);
void app_verify_note_touch_sample(uint16_t x, uint16_t y);
uint8_t app_verify_touch_calibration_requested(void);

void app_verify_note_task_create(uint32_t task_bit, uint8_t ok);
void app_verify_note_led_heartbeat(void);
void app_verify_note_logger_heartbeat(void);
void app_verify_note_monitor_heartbeat(uint32_t free_heap, uint32_t min_free_heap,
                                       uint32_t lvgl_stack, uint32_t logger_stack,
                                       uint32_t monitor_stack, uint32_t sensor_stack,
                                       uint32_t speech_stack);
void app_verify_note_lvgl_handler(void);
void app_verify_note_lvgl_button_click(void);
void app_verify_note_sensor_frame(uint8_t ok, uint8_t max_value, uint16_t sum_value, uint16_t active_points);
void app_verify_note_preprocess(void);
void app_verify_note_inference(uint8_t has_pressure, uint8_t confidence);
void app_verify_note_model_status(uint8_t ok, uint32_t feature_err_ppm,
                                  uint32_t p_det_err_ppm, uint32_t size_err_ppm);
void app_verify_note_speech_request(void);
void app_verify_note_speech_result(uint8_t ok);
void app_verify_note_speech_module(uint8_t ok, uint8_t status);

void app_verify_print_boot_summary(void);
void app_verify_print_runtime_summary(void);

#endif
