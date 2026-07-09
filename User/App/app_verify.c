#include "app_verify.h"

#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "app_runtime.h"
#include "./BSP/IIC/myiic.h"
#include "./BSP/SDRAM/sdram.h"
#include "tactile_sensor.h"

#define APP_SENSOR_DATA_REG       0x00U
#define APP_SDRAM_TEST_OFFSET     0x1000U
#define APP_SDRAM_TEST_WORDS      64U

static volatile app_verify_status_t g_app_verify_status;

static uint8_t app_verify_sdram_test(void);
#if !TACTILE_SENSOR_USE_UART_MODULE
static uint8_t app_verify_iic_read_reg(uint8_t addr_7bit, uint8_t reg, uint8_t *data);
#endif

void app_verify_boot_checks(uint8_t touch_calibration_requested)
{
    memset((void *)&g_app_verify_status, 0, sizeof(g_app_verify_status));

    g_app_verify_status.sysclk_hz = HAL_RCC_GetSysClockFreq();
    g_app_verify_status.hclk_hz = HAL_RCC_GetHCLKFreq();
    g_app_verify_status.pclk1_hz = HAL_RCC_GetPCLK1Freq();
    g_app_verify_status.pclk2_hz = HAL_RCC_GetPCLK2Freq();
    g_app_verify_status.icache_on = (SCB->CCR & SCB_CCR_IC_Msk) ? 1U : 0U;
    g_app_verify_status.dcache_on = (SCB->CCR & SCB_CCR_DC_Msk) ? 1U : 0U;
    g_app_verify_status.clock_ok = (g_app_verify_status.sysclk_hz == 480000000UL) ? 1U : 0U;
    g_app_verify_status.touch_calibration_requested = touch_calibration_requested ? 1U : 0U;

    g_app_verify_status.sdram_ok = app_verify_sdram_test();

#if TACTILE_SENSOR_USE_UART_MODULE
    g_app_verify_status.iic_bus_ok = 0U;
    g_app_verify_status.sensor_ack = 0U;
#else
    g_app_verify_status.iic_bus_ok = 1U;
    g_app_verify_status.sensor_ack = tactile_sensor_probe();
    g_app_verify_status.sensor_i2c_addr = tactile_sensor_i2c_active_addr();
    if (g_app_verify_status.sensor_ack)
    {
        uint8_t first_byte = 0;
        g_app_verify_status.sensor_reg0_read_ok =
            app_verify_iic_read_reg(g_app_verify_status.sensor_i2c_addr, APP_SENSOR_DATA_REG, &first_byte);
        g_app_verify_status.sensor_reg0_first_byte = first_byte;
    }
#endif

    app_verify_print_boot_summary();
}

const app_verify_status_t *app_verify_get_status(void)
{
    return (const app_verify_status_t *)&g_app_verify_status;
}

void app_verify_note_lcd_ready(uint16_t id, uint16_t width, uint16_t height)
{
    g_app_verify_status.lcd_ready = 1U;
    g_app_verify_status.lcd_id = id;
    g_app_verify_status.lcd_width = width;
    g_app_verify_status.lcd_height = height;
}

void app_verify_note_touch_ready(uint8_t touchtype)
{
    g_app_verify_status.touch_ready = 1U;
    g_app_verify_status.touch_is_capacitive = (touchtype & 0x80U) ? 1U : 0U;
}

void app_verify_note_touch_sample(uint16_t x, uint16_t y)
{
    g_app_verify_status.touch_last_x = x;
    g_app_verify_status.touch_last_y = y;
    g_app_verify_status.touch_press_count++;
}

uint8_t app_verify_touch_calibration_requested(void)
{
    return g_app_verify_status.touch_calibration_requested;
}

void app_verify_note_task_create(uint32_t task_bit, uint8_t ok)
{
    if (ok)
    {
        g_app_verify_status.task_create_ok_mask |= task_bit;
    }
    else
    {
        g_app_verify_status.task_create_fail_mask |= task_bit;
    }
}

void app_verify_note_led_heartbeat(void)
{
    g_app_verify_status.led_heartbeat_count++;
}

void app_verify_note_logger_heartbeat(void)
{
    g_app_verify_status.logger_heartbeat_count++;
}

void app_verify_note_monitor_heartbeat(uint32_t free_heap, uint32_t min_free_heap,
                                       uint32_t lvgl_stack, uint32_t logger_stack,
                                       uint32_t monitor_stack, uint32_t sensor_stack,
                                       uint32_t speech_stack)
{
    g_app_verify_status.monitor_heartbeat_count++;
    g_app_verify_status.free_heap_bytes = free_heap;
    g_app_verify_status.min_free_heap_bytes = min_free_heap;
    g_app_verify_status.lvgl_stack_high_water = lvgl_stack;
    g_app_verify_status.logger_stack_high_water = logger_stack;
    g_app_verify_status.monitor_stack_high_water = monitor_stack;
    g_app_verify_status.sensor_stack_high_water = sensor_stack;
    g_app_verify_status.speech_stack_high_water = speech_stack;
}

void app_verify_note_lvgl_handler(void)
{
    g_app_verify_status.lvgl_handler_count++;
}

void app_verify_note_lvgl_button_click(void)
{
    g_app_verify_status.lvgl_button_click_count++;
}

void app_verify_note_sensor_frame(uint8_t ok, uint8_t max_value, uint16_t sum_value, uint16_t active_points)
{
    if (ok)
    {
        g_app_verify_status.sensor_frame_count++;
        g_app_verify_status.sensor_last_ok = 1U;
        g_app_verify_status.sensor_max_value = max_value;
        g_app_verify_status.sensor_sum_value = sum_value;
        g_app_verify_status.sensor_active_points = active_points;
    }
    else
    {
        g_app_verify_status.sensor_fail_count++;
        g_app_verify_status.sensor_last_ok = 0U;
    }
}

void app_verify_note_preprocess(void)
{
    g_app_verify_status.preprocess_count++;
}

void app_verify_note_inference(uint8_t has_pressure, uint8_t confidence)
{
    g_app_verify_status.inference_count++;
    g_app_verify_status.inference_has_pressure = has_pressure ? 1U : 0U;
    g_app_verify_status.inference_confidence = confidence;
}

void app_verify_note_model_status(uint8_t ok, uint32_t feature_err_ppm,
                                  uint32_t p_det_err_ppm, uint32_t size_err_ppm)
{
    g_app_verify_status.model_loaded_ok = ok ? 1U : 0U;
    g_app_verify_status.model_feature_err_ppm = feature_err_ppm;
    g_app_verify_status.model_p_det_err_ppm = p_det_err_ppm;
    g_app_verify_status.model_size_err_ppm = size_err_ppm;
}

void app_verify_note_speech_request(void)
{
    g_app_verify_status.speech_request_count++;
}

void app_verify_note_speech_result(uint8_t ok)
{
    if (ok)
    {
        g_app_verify_status.speech_sent_count++;
    }
    else
    {
        g_app_verify_status.speech_fail_count++;
    }
}

void app_verify_note_speech_module(uint8_t ok, uint8_t status)
{
    g_app_verify_status.speech_module_ok = ok ? 1U : 0U;
    g_app_verify_status.speech_last_status = status;
}

void app_verify_print_boot_summary(void)
{
    printf("\r\n================ Boot Verify ================\r\n");
    printf("[Step1] Clock SYSCLK=%lu Hz HCLK=%lu Hz PCLK1=%lu Hz PCLK2=%lu Hz %s\r\n",
           g_app_verify_status.sysclk_hz,
           g_app_verify_status.hclk_hz,
           g_app_verify_status.pclk1_hz,
           g_app_verify_status.pclk2_hz,
           g_app_verify_status.clock_ok ? "OK" : "CHECK");
    printf("[Step1] Cache I=%u D=%u, SDRAM=%s\r\n",
           g_app_verify_status.icache_on,
           g_app_verify_status.dcache_on,
           g_app_verify_status.sdram_ok ? "OK" : "FAIL");
#if TACTILE_SENSOR_USE_UART_MODULE
    printf("[Step1] Tactile sensor: USART2 PA2/PA3 TTL 115200 8N1 via vendor bridge module\r\n");
    printf("[Step1] Sensor online rule: menu shows NORMAL after valid runtime frames arrive\r\n");
#else
    printf("[Step1] IIC PH4/PH5 scan sensor addr=0x%02X: ACK=%s",
           g_app_verify_status.sensor_i2c_addr,
           g_app_verify_status.sensor_ack ? "YES" : "NO");
    if (g_app_verify_status.sensor_reg0_read_ok)
    {
        printf(", reg0 first byte=%u", g_app_verify_status.sensor_reg0_first_byte);
    }
    printf("\r\n");
#endif
    printf("[Step1] Touch calibration request by KEY0: %s\r\n",
           g_app_verify_status.touch_calibration_requested ? "YES" : "NO");
    printf("=============================================\r\n");
}

void app_verify_print_runtime_summary(void)
{
    printf("[RTOS] led=%lu logger=%lu monitor=%lu lvgl_handler=%lu heap=%lu/%lu task_ok=0x%08lX task_fail=0x%08lX\r\n",
           g_app_verify_status.led_heartbeat_count,
           g_app_verify_status.logger_heartbeat_count,
           g_app_verify_status.monitor_heartbeat_count,
           g_app_verify_status.lvgl_handler_count,
           g_app_verify_status.free_heap_bytes,
           g_app_verify_status.min_free_heap_bytes,
           g_app_verify_status.task_create_ok_mask,
           g_app_verify_status.task_create_fail_mask);
    printf("[LVGL] lcd=0x%04X %ux%u touch=%s press=%lu last=(%u,%u) clicks=%lu\r\n",
           g_app_verify_status.lcd_id,
           g_app_verify_status.lcd_width,
           g_app_verify_status.lcd_height,
           g_app_verify_status.touch_is_capacitive ? "CTP" : "RTP",
           g_app_verify_status.touch_press_count,
           g_app_verify_status.touch_last_x,
           g_app_verify_status.touch_last_y,
           g_app_verify_status.lvgl_button_click_count);
    printf("[APP] sensor=%lu fail=%lu max=%u active=%u fps=%u model=%s infer=%lu conf=%u speech=%lu/%lu/%lu module=%s(0x%02X)\r\n",
           g_app_verify_status.sensor_frame_count,
           g_app_verify_status.sensor_fail_count,
           g_app_verify_status.sensor_max_value,
           g_app_verify_status.sensor_active_points,
           app_sensor_get_fps(),
           g_app_verify_status.model_loaded_ok ? "OK" : "CHECK",
           g_app_verify_status.inference_count,
           g_app_verify_status.inference_confidence,
           g_app_verify_status.speech_request_count,
           g_app_verify_status.speech_sent_count,
           g_app_verify_status.speech_fail_count,
           g_app_verify_status.speech_module_ok ? "OK" : "CHECK",
           g_app_verify_status.speech_last_status);
}

static uint8_t app_verify_sdram_test(void)
{
    volatile uint32_t *mem = (volatile uint32_t *)(BANK5_SDRAM_ADDR + APP_SDRAM_TEST_OFFSET);
    uint32_t i;

    for (i = 0; i < APP_SDRAM_TEST_WORDS; i++)
    {
        mem[i] = 0x55555555UL;
    }
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)mem, APP_SDRAM_TEST_WORDS * sizeof(uint32_t));
    for (i = 0; i < APP_SDRAM_TEST_WORDS; i++)
    {
        if (mem[i] != 0x55555555UL) return 0U;
    }

    for (i = 0; i < APP_SDRAM_TEST_WORDS; i++)
    {
        mem[i] = 0xAAAAAAAAUL;
    }
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)mem, APP_SDRAM_TEST_WORDS * sizeof(uint32_t));
    for (i = 0; i < APP_SDRAM_TEST_WORDS; i++)
    {
        if (mem[i] != 0xAAAAAAAAUL) return 0U;
    }

    for (i = 0; i < APP_SDRAM_TEST_WORDS; i++)
    {
        mem[i] = 0x12340000UL + i;
    }
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)mem, APP_SDRAM_TEST_WORDS * sizeof(uint32_t));
    for (i = 0; i < APP_SDRAM_TEST_WORDS; i++)
    {
        if (mem[i] != (0x12340000UL + i)) return 0U;
    }

    return 1U;
}

#if !TACTILE_SENSOR_USE_UART_MODULE
static uint8_t app_verify_iic_read_reg(uint8_t addr_7bit, uint8_t reg, uint8_t *data)
{
    iic_start();
    iic_send_byte((uint8_t)(addr_7bit << 1));
    if (iic_wait_ack()) goto fail;

    iic_send_byte(reg);
    if (iic_wait_ack()) goto fail;

    iic_start();
    iic_send_byte((uint8_t)((addr_7bit << 1) | 0x01U));
    if (iic_wait_ack()) goto fail;

    *data = iic_read_byte(0);
    iic_stop();
    return 1U;

fail:
    iic_stop();
    return 0U;
}
#endif

void vApplicationMallocFailedHook(void)
{
    printf("[FreeRTOS] malloc failed\r\n");
    taskDISABLE_INTERRUPTS();
    while (1) {}
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    printf("[FreeRTOS] stack overflow: %s\r\n", pcTaskName);
    taskDISABLE_INTERRUPTS();
    while (1) {}
}
