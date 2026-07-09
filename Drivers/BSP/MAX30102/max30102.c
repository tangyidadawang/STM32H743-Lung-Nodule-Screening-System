#include "max30102.h"

#include <math.h>
#include <string.h>
#include "./BSP/IIC/myiic.h"
#include "./SYSTEM/delay/delay.h"

#define MAX30102_I2C_WRITE_ADDR          0xAEU
#define MAX30102_I2C_READ_ADDR           0xAFU

#define MAX30102_REG_INTR_STATUS_1       0x00U
#define MAX30102_REG_INTR_STATUS_2       0x01U
#define MAX30102_REG_INTR_ENABLE_1       0x02U
#define MAX30102_REG_INTR_ENABLE_2       0x03U
#define MAX30102_REG_FIFO_WR_PTR         0x04U
#define MAX30102_REG_OVF_COUNTER         0x05U
#define MAX30102_REG_FIFO_RD_PTR         0x06U
#define MAX30102_REG_FIFO_DATA           0x07U
#define MAX30102_REG_FIFO_CONFIG         0x08U
#define MAX30102_REG_MODE_CONFIG         0x09U
#define MAX30102_REG_SPO2_CONFIG         0x0AU
#define MAX30102_REG_LED1_PA             0x0CU
#define MAX30102_REG_LED2_PA             0x0DU
#define MAX30102_REG_PILOT_PA            0x10U
#define MAX30102_REG_REV_ID              0xFEU
#define MAX30102_REG_PART_ID             0xFFU

#define MAX30102_PART_ID                 0x15U
#define MAX30102_STRICT_PART_ID          0U
#define MAX30102_INIT_RETRY_COUNT        4U
#define MAX30102_FIFO_DEPTH              32U
#define MAX30102_FIFO_PTR_MASK           0x1FU
#define MAX30102_FINGER_IR_ON_MIN        2500UL
#define MAX30102_FINGER_IR_OFF_MIN       1200UL
#define MAX30102_FINGER_RED_ON_MIN       1000UL
#define MAX30102_FINGER_RED_OFF_MIN      500UL
#define MAX30102_FINGER_CONFIRM_SAMPLES  2U
#define MAX30102_FINGER_LOST_SAMPLES     50U
#define MAX30102_BASELINE_INIT_SAMPLES   8U
#define MAX30102_BASELINE_DELTA_ON       180UL
#define MAX30102_BASELINE_DELTA_OFF      80UL
#define MAX30102_BASELINE_TRACK_SHIFT    5U
#define MAX30102_AC_QUALITY_MIN          20UL
#define MAX30102_PEAK_AC_MIN             25
#define MAX30102_PEAK_QUALITY_MIN        25U
#define MAX30102_HR_OUTPUT_MIN_BPM       40U
#define MAX30102_HR_OUTPUT_MAX_BPM       180U
#define MAX30102_PEAK_REFRACTORY         ((MAX30102_SAMPLE_RATE_HZ * 3U) / 10U)
#define MAX30102_PEAK_INTERVAL_MIN       ((60U * MAX30102_SAMPLE_RATE_HZ + MAX30102_HR_OUTPUT_MAX_BPM - 1U) / MAX30102_HR_OUTPUT_MAX_BPM)
#define MAX30102_PEAK_INTERVAL_MAX       ((60U * MAX30102_SAMPLE_RATE_HZ + (MAX30102_HR_OUTPUT_MIN_BPM / 2U)) / MAX30102_HR_OUTPUT_MIN_BPM)
#define MAX30102_PEAK_LOST_SAMPLES       (MAX30102_SAMPLE_RATE_HZ * 3U)
#define MAX30102_HR_INTERVAL_BUF_SIZE    5U
#define MAX30102_HR_VALID_INTERVALS      2U
#define MAX30102_HR_JUMP_LIMIT_PERCENT   40U
#define MAX30102_PEAK_POLARITY_UNKNOWN   0U
#define MAX30102_PEAK_POLARITY_POSITIVE  1U
#define MAX30102_PEAK_POLARITY_NEGATIVE  2U
#define MAX30102_LED_CURRENT             0x24U
#define MAX30102_PILOT_CURRENT           0x24U
#define MAX30102_FIFO_CONFIG_VALUE       0x5FU
#define MAX30102_SPO2_CONFIG_VALUE       0x27U
#define MAX30102_WINDOW_SAMPLES          100U
#define MAX30102_WINDOW_MIN_SAMPLES      60U
#define MAX30102_WINDOW_UPDATE_SAMPLES   12U
#define MAX30102_SPO2_RMS_MIN            20.0f
#define MAX30102_SPO2_CORR_MIN           0.62f
#define MAX30102_SPO2_RATIO_MIN          0.20f
#define MAX30102_SPO2_RATIO_MAX          1.35f
#define MAX30102_SPO2_RATIO_CAL_SCALE    0.82f
#define MAX30102_RAW_SATURATION_LIMIT    250000UL
#define MAX30102_SPO2_BAD_HOLD_COUNT     3U

static max30102_result_t g_max30102_latest;
static uint32_t g_red_dc;
static uint32_t g_ir_dc;
static uint32_t g_red_ac_env;
static uint32_t g_ir_ac_env;
static uint32_t g_red_baseline;
static uint32_t g_ir_baseline;
static uint32_t g_red_window[MAX30102_WINDOW_SAMPLES];
static uint32_t g_ir_window[MAX30102_WINDOW_SAMPLES];
static int32_t g_prev_ir_filt;
static int32_t g_prev_ir_slope;
static int32_t g_ir_peak_filt;
static uint16_t g_sample_index;
static uint16_t g_last_peak_index;
static uint16_t g_hr_intervals[MAX30102_HR_INTERVAL_BUF_SIZE];
static uint16_t g_hr_smoothed_interval;
static uint16_t g_window_pos;
static uint16_t g_window_count;
static uint8_t g_window_update_count;
static uint8_t g_refractory;
static uint8_t g_valid_peak_count;
static uint8_t g_hr_interval_count;
static uint8_t g_hr_interval_pos;
static uint8_t g_peak_polarity;
static uint8_t g_present_latched;
static uint8_t g_present_count;
static uint8_t g_absent_count;
static uint8_t g_baseline_count;
static uint8_t g_baseline_ready;
static uint8_t g_spo2_bad_count;
static uint8_t g_last_part_id;
static uint8_t g_last_rev_id;

static void max30102_reset_state(void);
static void max30102_reset_hr_state(void);
static void max30102_update_presence(uint32_t red, uint32_t ir);
static void max30102_track_baseline(uint32_t red, uint32_t ir, uint8_t looks_present);
static uint8_t max30102_interval_is_stable(uint16_t interval);
static void max30102_accept_peak_interval(uint16_t interval);
static uint16_t max30102_median_interval(void);
static uint8_t max30102_quality_from_ac(uint32_t ir_ac);
static void max30102_store_window_sample(uint32_t red, uint32_t ir);
static uint8_t max30102_update_window_result(void);
static uint16_t max30102_window_index(uint16_t ordered_index);
static uint8_t max30102_is_supported_id(uint8_t part_id);
static uint8_t max30102_soft_reset(void);
static uint8_t max30102_write_reg(uint8_t reg, uint8_t value);
static uint8_t max30102_read_reg(uint8_t reg, uint8_t *value);
static uint8_t max30102_read_bytes(uint8_t reg, uint8_t *buf, uint8_t len);
static uint8_t max30102_fifo_available(uint8_t *samples);
static uint32_t max30102_abs32(int32_t value);
static uint16_t max30102_abs16_diff(uint16_t a, uint16_t b);
static uint32_t max30102_positive_delta(uint32_t value, uint32_t baseline);

uint8_t max30102_init(void)
{
    uint8_t part_id;
    uint8_t rev_id;
    uint8_t dummy;
    uint8_t retry;

    max30102_reset_state();
    iic_init();
    delay_ms(30);

    for (retry = 0U; retry < MAX30102_INIT_RETRY_COUNT; retry++)
    {
        part_id = 0x00U;
        rev_id = 0x00U;
        if (max30102_read_reg(MAX30102_REG_PART_ID, &part_id) == 0U)
        {
            g_last_part_id = part_id;
            (void)max30102_read_reg(MAX30102_REG_REV_ID, &rev_id);
            g_last_rev_id = rev_id;

            if (max30102_is_supported_id(part_id) != 0U)
            {
                break;
            }
        }
        delay_ms(20);
    }

    if (retry >= MAX30102_INIT_RETRY_COUNT)
    {
        return 0U;
    }

    if (max30102_soft_reset() == 0U)
    {
        return 0U;
    }

    (void)max30102_write_reg(MAX30102_REG_INTR_ENABLE_1, 0xC0U);
    (void)max30102_write_reg(MAX30102_REG_INTR_ENABLE_2, 0x00U);
    (void)max30102_write_reg(MAX30102_REG_FIFO_WR_PTR, 0x00U);
    (void)max30102_write_reg(MAX30102_REG_OVF_COUNTER, 0x00U);
    (void)max30102_write_reg(MAX30102_REG_FIFO_RD_PTR, 0x00U);

    /*
     * SpO2 mode, 100 sps, 4-sample FIFO average, 18-bit, 4096 nA range.
     * This follows the MAXREFDES117/SparkFun SpO2 examples and feeds a 25 Hz
     * stream into the heart-rate and ratio-of-ratios algorithm.
     */
    (void)max30102_write_reg(MAX30102_REG_FIFO_CONFIG, MAX30102_FIFO_CONFIG_VALUE);
    (void)max30102_write_reg(MAX30102_REG_SPO2_CONFIG, MAX30102_SPO2_CONFIG_VALUE);
    (void)max30102_write_reg(MAX30102_REG_LED1_PA, MAX30102_LED_CURRENT);
    (void)max30102_write_reg(MAX30102_REG_LED2_PA, MAX30102_LED_CURRENT);
    (void)max30102_write_reg(MAX30102_REG_PILOT_PA, MAX30102_PILOT_CURRENT);
    (void)max30102_write_reg(MAX30102_REG_MODE_CONFIG, 0x03U);
    (void)max30102_read_reg(MAX30102_REG_INTR_STATUS_1, &dummy);
    (void)max30102_read_reg(MAX30102_REG_INTR_STATUS_2, &dummy);

    return 1U;
}

uint8_t max30102_probe(void)
{
    uint8_t part_id;

    if (max30102_read_reg(MAX30102_REG_PART_ID, &part_id) != 0U)
    {
        return 0U;
    }

    g_last_part_id = part_id;
    return (max30102_is_supported_id(part_id) != 0U) ? 1U : 0U;
}

uint8_t max30102_read_sample(uint32_t *red, uint32_t *ir)
{
    uint8_t buf[6];
    uint8_t available;
    uint32_t raw_red;
    uint32_t raw_ir;

    if ((red == 0) || (ir == 0))
    {
        return MAX30102_READ_ERROR;
    }

    if (max30102_fifo_available(&available) == 0U)
    {
        return MAX30102_READ_ERROR;
    }
    if (available == 0U)
    {
        return MAX30102_READ_NO_DATA;
    }

    if (max30102_read_bytes(MAX30102_REG_FIFO_DATA, buf, 6U) != 0U)
    {
        return MAX30102_READ_ERROR;
    }

    raw_red = (((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | (uint32_t)buf[2]) & 0x03FFFFUL;
    raw_ir = (((uint32_t)buf[3] << 16) | ((uint32_t)buf[4] << 8) | (uint32_t)buf[5]) & 0x03FFFFUL;
    *red = raw_red;
    *ir = raw_ir;

    return MAX30102_READ_OK;
}

void max30102_process_sample(uint32_t red, uint32_t ir, max30102_result_t *result)
{
    int32_t red_filt;
    int32_t ir_filt;
    uint32_t red_ac;
    uint32_t ir_ac;
    int32_t slope;
    int32_t peak_threshold;
    int32_t ir_peak_filt;
    uint16_t interval;
    uint8_t positive_peak;
    uint8_t negative_peak;
    uint8_t peak_candidate;

    if ((g_red_dc == 0U) || (g_ir_dc == 0U))
    {
        g_red_dc = red;
        g_ir_dc = ir;
    }
    else
    {
        g_red_dc = ((g_red_dc * 15U) + red) / 16U;
        g_ir_dc = ((g_ir_dc * 15U) + ir) / 16U;
    }

    red_filt = (int32_t)red - (int32_t)g_red_dc;
    ir_filt = (int32_t)ir - (int32_t)g_ir_dc;
    red_ac = max30102_abs32(red_filt);
    ir_ac = max30102_abs32(ir_filt);

    g_red_ac_env = ((g_red_ac_env * 7U) + red_ac) / 8U;
    g_ir_ac_env = ((g_ir_ac_env * 7U) + ir_ac) / 8U;
    g_sample_index++;

    g_max30102_latest.red_raw = red;
    g_max30102_latest.ir_raw = ir;
    g_max30102_latest.red_dc = g_red_dc;
    g_max30102_latest.ir_dc = g_ir_dc;
    g_max30102_latest.red_ac = g_red_ac_env;
    g_max30102_latest.ir_ac = g_ir_ac_env;
    g_max30102_latest.ppg_value = ir_filt;
    max30102_store_window_sample(red, ir);
    max30102_update_presence(red, ir);
    g_max30102_latest.present = g_present_latched;
    g_max30102_latest.signal_quality = max30102_quality_from_ac(g_ir_ac_env);

    if (g_refractory > 0U)
    {
        g_refractory--;
    }

    if (g_sample_index <= 1U)
    {
        g_ir_peak_filt = ir_filt;
    }
    else
    {
        g_ir_peak_filt = ((g_ir_peak_filt * 3) + ir_filt) / 4;
    }
    ir_peak_filt = g_ir_peak_filt;
    slope = ir_peak_filt - g_prev_ir_filt;
    peak_threshold = (int32_t)((g_ir_ac_env * 3U) / 5U);
    if (peak_threshold < MAX30102_PEAK_AC_MIN)
    {
        peak_threshold = MAX30102_PEAK_AC_MIN;
    }

    positive_peak = ((g_prev_ir_slope > 0) &&
                     (slope <= 0) &&
                     (g_prev_ir_filt > peak_threshold)) ? 1U : 0U;
    negative_peak = ((g_prev_ir_slope < 0) &&
                     (slope >= 0) &&
                     (g_prev_ir_filt < -peak_threshold)) ? 1U : 0U;
    peak_candidate = 0U;

    if ((g_max30102_latest.present != 0U) &&
        (g_max30102_latest.signal_quality >= MAX30102_PEAK_QUALITY_MIN) &&
        (g_refractory == 0U))
    {
        if (g_peak_polarity == MAX30102_PEAK_POLARITY_UNKNOWN)
        {
            if (negative_peak != 0U)
            {
                g_peak_polarity = MAX30102_PEAK_POLARITY_NEGATIVE;
            }
            else if (positive_peak != 0U)
            {
                g_peak_polarity = MAX30102_PEAK_POLARITY_POSITIVE;
            }
        }

        if (((g_peak_polarity == MAX30102_PEAK_POLARITY_POSITIVE) &&
             (positive_peak != 0U)) ||
            ((g_peak_polarity == MAX30102_PEAK_POLARITY_NEGATIVE) &&
             (negative_peak != 0U)))
        {
            peak_candidate = 1U;
        }
    }

    if (peak_candidate != 0U)
    {
        if (g_last_peak_index == 0U)
        {
            g_last_peak_index = g_sample_index;
            g_refractory = MAX30102_PEAK_REFRACTORY;
        }
        else
        {
            interval = (uint16_t)(g_sample_index - g_last_peak_index);
            if (interval < MAX30102_PEAK_INTERVAL_MIN)
            {
                g_refractory = MAX30102_PEAK_REFRACTORY / 2U;
            }
            else if (interval > MAX30102_PEAK_INTERVAL_MAX)
            {
                max30102_reset_hr_state();
                g_last_peak_index = g_sample_index;
                g_refractory = MAX30102_PEAK_REFRACTORY;
            }
            else if (max30102_interval_is_stable(interval) != 0U)
            {
                g_last_peak_index = g_sample_index;
                g_refractory = MAX30102_PEAK_REFRACTORY;
                max30102_accept_peak_interval(interval);
            }
        }
    }
    g_prev_ir_filt = ir_peak_filt;
    g_prev_ir_slope = slope;

    if ((g_last_peak_index != 0U) &&
        ((uint16_t)(g_sample_index - g_last_peak_index) > MAX30102_PEAK_LOST_SAMPLES))
    {
        max30102_reset_hr_state();
        g_max30102_latest.heart_rate_valid = 0U;
    }

    if (g_max30102_latest.present == 0U)
    {
        g_max30102_latest.heart_rate_valid = 0U;
        g_max30102_latest.heart_rate_bpm = 0U;
        g_max30102_latest.spo2_valid = 0U;
        g_max30102_latest.spo2_percent = 0U;
        max30102_reset_hr_state();
    }
    else if (g_window_update_count >= MAX30102_WINDOW_UPDATE_SAMPLES)
    {
        g_window_update_count = 0U;
        if (max30102_update_window_result() == 0U)
        {
            if (g_spo2_bad_count < MAX30102_SPO2_BAD_HOLD_COUNT)
            {
                g_spo2_bad_count++;
            }
            if (g_spo2_bad_count >= MAX30102_SPO2_BAD_HOLD_COUNT)
            {
                g_max30102_latest.spo2_valid = 0U;
            }
        }
    }

    if (result != 0)
    {
        *result = g_max30102_latest;
    }
}

uint8_t max30102_latest(max30102_result_t *result)
{
    if (result == 0)
    {
        return 0U;
    }

    *result = g_max30102_latest;
    return g_max30102_latest.present;
}

static void max30102_reset_state(void)
{
    memset(&g_max30102_latest, 0, sizeof(g_max30102_latest));
    g_red_dc = 0U;
    g_ir_dc = 0U;
    g_red_ac_env = 0U;
    g_ir_ac_env = 0U;
    g_red_baseline = 0U;
    g_ir_baseline = 0U;
    memset(g_red_window, 0, sizeof(g_red_window));
    memset(g_ir_window, 0, sizeof(g_ir_window));
    g_prev_ir_filt = 0;
    g_prev_ir_slope = 0;
    g_ir_peak_filt = 0;
    g_sample_index = 0U;
    g_window_pos = 0U;
    g_window_count = 0U;
    g_window_update_count = 0U;
    g_present_latched = 0U;
    g_present_count = 0U;
    g_absent_count = 0U;
    g_baseline_count = 0U;
    g_baseline_ready = 0U;
    g_spo2_bad_count = 0U;
    max30102_reset_hr_state();
}

static void max30102_reset_hr_state(void)
{
    memset(g_hr_intervals, 0, sizeof(g_hr_intervals));
    g_hr_smoothed_interval = 0U;
    g_hr_interval_count = 0U;
    g_hr_interval_pos = 0U;
    g_last_peak_index = 0U;
    g_refractory = 0U;
    g_valid_peak_count = 0U;
    g_peak_polarity = MAX30102_PEAK_POLARITY_UNKNOWN;
    g_max30102_latest.heart_rate_valid = 0U;
    g_max30102_latest.heart_rate_bpm = 0U;
}

static void max30102_update_presence(uint32_t red, uint32_t ir)
{
    uint8_t looks_present;
    uint8_t raw_in_range;
    uint8_t raw_present;
    uint8_t delta_present;
    uint8_t ac_present;
    uint32_t ir_delta;
    uint32_t red_delta;

    ir_delta = max30102_positive_delta(ir, g_ir_baseline);
    red_delta = max30102_positive_delta(red, g_red_baseline);
    raw_in_range = ((ir > 100U) &&
                    (red > 100U) &&
                    (ir < MAX30102_RAW_SATURATION_LIMIT) &&
                    (red < MAX30102_RAW_SATURATION_LIMIT)) ? 1U : 0U;

    raw_present = 0U;
    if (g_present_latched != 0U)
    {
        if ((ir > MAX30102_FINGER_IR_OFF_MIN) ||
            ((red > MAX30102_FINGER_RED_OFF_MIN) &&
             (ir > (MAX30102_FINGER_IR_OFF_MIN / 2U))))
        {
            raw_present = 1U;
        }
    }
    else if ((ir > MAX30102_FINGER_IR_ON_MIN) ||
             ((red > MAX30102_FINGER_RED_ON_MIN) &&
              (ir > (MAX30102_FINGER_IR_ON_MIN / 2U))))
    {
        raw_present = 1U;
    }

    delta_present = 0U;
    if (g_baseline_ready != 0U)
    {
        if (g_present_latched != 0U)
        {
            if ((ir_delta > MAX30102_BASELINE_DELTA_OFF) ||
                ((red_delta > MAX30102_BASELINE_DELTA_OFF) &&
                 (ir_delta > (MAX30102_BASELINE_DELTA_OFF / 2U))))
            {
                delta_present = 1U;
            }
        }
        else if ((ir_delta > MAX30102_BASELINE_DELTA_ON) ||
                 ((red_delta > MAX30102_BASELINE_DELTA_ON) &&
                  (ir_delta > (MAX30102_BASELINE_DELTA_ON / 2U))))
        {
            delta_present = 1U;
        }
    }

    ac_present = ((ir > 500U) && (g_ir_ac_env > MAX30102_AC_QUALITY_MIN)) ? 1U : 0U;
    looks_present = ((raw_in_range != 0U) &&
                     ((raw_present != 0U) ||
                      (delta_present != 0U) ||
                      (ac_present != 0U))) ? 1U : 0U;
    max30102_track_baseline(red, ir, looks_present);

    if (looks_present != 0U)
    {
        if (g_present_count < MAX30102_FINGER_CONFIRM_SAMPLES)
        {
            g_present_count++;
        }
        g_absent_count = 0U;
    }
    else
    {
        if (g_absent_count < MAX30102_FINGER_LOST_SAMPLES)
        {
            g_absent_count++;
        }
        g_present_count = 0U;
    }

    if (g_present_count >= MAX30102_FINGER_CONFIRM_SAMPLES)
    {
        g_present_latched = 1U;
    }
    else if (g_absent_count >= MAX30102_FINGER_LOST_SAMPLES)
    {
        g_present_latched = 0U;
        max30102_reset_hr_state();
        g_max30102_latest.present = 0U;
        g_max30102_latest.signal_quality = 0U;
        g_max30102_latest.spo2_valid = 0U;
        g_max30102_latest.spo2_percent = 0U;
        g_spo2_bad_count = MAX30102_SPO2_BAD_HOLD_COUNT;
    }
}

static void max30102_track_baseline(uint32_t red, uint32_t ir, uint8_t looks_present)
{
    if ((looks_present != 0U) && (g_baseline_ready != 0U))
    {
        return;
    }

    if (g_baseline_count == 0U)
    {
        g_red_baseline = red;
        g_ir_baseline = ir;
        g_baseline_count = 1U;
        return;
    }

    if (g_baseline_count < MAX30102_BASELINE_INIT_SAMPLES)
    {
        g_red_baseline = ((g_red_baseline * (uint32_t)g_baseline_count) + red) /
                         ((uint32_t)g_baseline_count + 1U);
        g_ir_baseline = ((g_ir_baseline * (uint32_t)g_baseline_count) + ir) /
                        ((uint32_t)g_baseline_count + 1U);
        g_baseline_count++;
        if (g_baseline_count >= MAX30102_BASELINE_INIT_SAMPLES)
        {
            g_baseline_ready = 1U;
        }
        return;
    }

    g_baseline_ready = 1U;
    g_red_baseline = g_red_baseline - (g_red_baseline >> MAX30102_BASELINE_TRACK_SHIFT) +
                     (red >> MAX30102_BASELINE_TRACK_SHIFT);
    g_ir_baseline = g_ir_baseline - (g_ir_baseline >> MAX30102_BASELINE_TRACK_SHIFT) +
                    (ir >> MAX30102_BASELINE_TRACK_SHIFT);
}

static uint8_t max30102_interval_is_stable(uint16_t interval)
{
    uint16_t diff;
    uint32_t limit;

    if ((g_hr_smoothed_interval == 0U) || (g_hr_interval_count < 2U))
    {
        return 1U;
    }

    diff = max30102_abs16_diff(interval, g_hr_smoothed_interval);
    limit = ((uint32_t)g_hr_smoothed_interval * MAX30102_HR_JUMP_LIMIT_PERCENT) / 100U;
    if (limit < 3U)
    {
        limit = 3U;
    }

    /*
     * A much shorter interval is normally a dicrotic wave or motion artifact.
     * A longer interval usually means we missed a beat, so restart the estimate.
     */
    if ((uint32_t)diff > limit)
    {
        if (interval > g_hr_smoothed_interval)
        {
            max30102_reset_hr_state();
            g_last_peak_index = g_sample_index;
            g_refractory = MAX30102_PEAK_REFRACTORY;
        }
        return 0U;
    }

    return 1U;
}

static void max30102_accept_peak_interval(uint16_t interval)
{
    uint16_t median;
    uint16_t bpm;

    g_hr_intervals[g_hr_interval_pos] = interval;
    g_hr_interval_pos++;
    if (g_hr_interval_pos >= MAX30102_HR_INTERVAL_BUF_SIZE)
    {
        g_hr_interval_pos = 0U;
    }
    if (g_hr_interval_count < MAX30102_HR_INTERVAL_BUF_SIZE)
    {
        g_hr_interval_count++;
    }

    median = max30102_median_interval();
    if (median == 0U)
    {
        return;
    }
    if (g_hr_smoothed_interval == 0U)
    {
        g_hr_smoothed_interval = median;
    }
    else
    {
        g_hr_smoothed_interval = (uint16_t)(((uint32_t)g_hr_smoothed_interval * 3U +
                                             (uint32_t)median + 2U) / 4U);
    }

    if (g_valid_peak_count < MAX30102_HR_VALID_INTERVALS)
    {
        g_valid_peak_count++;
    }

    bpm = (uint16_t)((60U * MAX30102_SAMPLE_RATE_HZ +
                      (g_hr_smoothed_interval / 2U)) / g_hr_smoothed_interval);
    if ((g_valid_peak_count >= MAX30102_HR_VALID_INTERVALS) &&
        (bpm >= MAX30102_HR_OUTPUT_MIN_BPM) &&
        (bpm <= MAX30102_HR_OUTPUT_MAX_BPM))
    {
        g_max30102_latest.heart_rate_bpm = (uint8_t)bpm;
        g_max30102_latest.heart_rate_valid = 1U;
    }
}

static uint16_t max30102_median_interval(void)
{
    uint16_t values[MAX30102_HR_INTERVAL_BUF_SIZE];
    uint8_t i;
    uint8_t j;
    uint16_t tmp;

    if (g_hr_interval_count == 0U)
    {
        return 0U;
    }

    for (i = 0U; i < g_hr_interval_count; i++)
    {
        values[i] = g_hr_intervals[i];
    }
    for (i = 1U; i < g_hr_interval_count; i++)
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

    return values[g_hr_interval_count / 2U];
}

static uint8_t max30102_quality_from_ac(uint32_t ir_ac)
{
    uint32_t quality;

    if (g_present_latched == 0U)
    {
        return 0U;
    }
    if (ir_ac < MAX30102_AC_QUALITY_MIN)
    {
        return 15U;
    }

    quality = (ir_ac * 100U) / 1800U;
    if (quality > 100U)
    {
        quality = 100U;
    }
    if (quality < 20U)
    {
        quality = 20U;
    }
    return (uint8_t)quality;
}

static void max30102_store_window_sample(uint32_t red, uint32_t ir)
{
    g_red_window[g_window_pos] = red;
    g_ir_window[g_window_pos] = ir;
    g_window_pos++;
    if (g_window_pos >= MAX30102_WINDOW_SAMPLES)
    {
        g_window_pos = 0U;
    }
    if (g_window_count < MAX30102_WINDOW_SAMPLES)
    {
        g_window_count++;
    }
    if (g_window_update_count < MAX30102_WINDOW_UPDATE_SAMPLES)
    {
        g_window_update_count++;
    }
}

static uint16_t max30102_window_index(uint16_t ordered_index)
{
    uint16_t start;

    start = (uint16_t)((g_window_pos + MAX30102_WINDOW_SAMPLES - g_window_count) %
                       MAX30102_WINDOW_SAMPLES);
    return (uint16_t)((start + ordered_index) % MAX30102_WINDOW_SAMPLES);
}

static uint8_t max30102_update_window_result(void)
{
    uint16_t i;
    uint16_t idx;
    uint16_t n;
    float mean_red;
    float mean_ir;
    float x_mean;
    float x;
    float sum_x2;
    float beta_red;
    float beta_ir;
    float red_ac;
    float ir_ac;
    float sum_red2;
    float sum_ir2;
    float sum_cross;
    float red_rms;
    float ir_rms;
    float denom;
    float corr;
    float ratio;
    float spo2;
    uint32_t quality;
    uint8_t spo2_percent;

    n = g_window_count;
    if ((g_present_latched == 0U) || (n < MAX30102_WINDOW_MIN_SAMPLES))
    {
        return 0U;
    }

    mean_red = 0.0f;
    mean_ir = 0.0f;
    for (i = 0U; i < n; i++)
    {
        idx = max30102_window_index(i);
        mean_red += (float)g_red_window[idx];
        mean_ir += (float)g_ir_window[idx];
    }
    mean_red /= (float)n;
    mean_ir /= (float)n;

    if ((mean_ir < (float)MAX30102_FINGER_IR_ON_MIN) ||
        (mean_red < (float)MAX30102_FINGER_RED_ON_MIN) ||
        (mean_ir > (float)MAX30102_RAW_SATURATION_LIMIT) ||
        (mean_red > (float)MAX30102_RAW_SATURATION_LIMIT))
    {
        return 0U;
    }

    x_mean = ((float)n - 1.0f) / 2.0f;
    sum_x2 = 0.0f;
    beta_red = 0.0f;
    beta_ir = 0.0f;
    for (i = 0U; i < n; i++)
    {
        idx = max30102_window_index(i);
        x = (float)i - x_mean;
        sum_x2 += x * x;
        beta_red += x * ((float)g_red_window[idx] - mean_red);
        beta_ir += x * ((float)g_ir_window[idx] - mean_ir);
    }
    if (sum_x2 <= 0.0f)
    {
        return 0U;
    }
    beta_red /= sum_x2;
    beta_ir /= sum_x2;

    sum_red2 = 0.0f;
    sum_ir2 = 0.0f;
    sum_cross = 0.0f;
    for (i = 0U; i < n; i++)
    {
        idx = max30102_window_index(i);
        x = (float)i - x_mean;
        red_ac = ((float)g_red_window[idx] - mean_red) - (beta_red * x);
        ir_ac = ((float)g_ir_window[idx] - mean_ir) - (beta_ir * x);
        sum_red2 += red_ac * red_ac;
        sum_ir2 += ir_ac * ir_ac;
        sum_cross += red_ac * ir_ac;
    }

    if ((sum_red2 <= 0.0f) || (sum_ir2 <= 0.0f))
    {
        return 0U;
    }

    red_rms = (float)sqrt((double)(sum_red2 / (float)n));
    ir_rms = (float)sqrt((double)(sum_ir2 / (float)n));
    if ((red_rms < MAX30102_SPO2_RMS_MIN) || (ir_rms < MAX30102_SPO2_RMS_MIN))
    {
        return 0U;
    }

    denom = (float)sqrt((double)(sum_red2 * sum_ir2));
    if (denom <= 0.0f)
    {
        return 0U;
    }
    corr = sum_cross / denom;
    if (corr < 0.0f)
    {
        corr = -corr;
    }
    if (corr < MAX30102_SPO2_CORR_MIN)
    {
        return 0U;
    }

    ratio = (red_rms * mean_ir) / (ir_rms * mean_red);
    ratio *= MAX30102_SPO2_RATIO_CAL_SCALE;
    if ((ratio < MAX30102_SPO2_RATIO_MIN) || (ratio > MAX30102_SPO2_RATIO_MAX))
    {
        return 0U;
    }

    spo2 = ((-45.060f * ratio) + 30.354f) * ratio + 94.845f;
    if ((spo2 < 85.0f) || (spo2 > 100.5f))
    {
        return 0U;
    }
    if (spo2 > 100.0f)
    {
        spo2 = 100.0f;
    }
    spo2_percent = (uint8_t)(spo2 + 0.5f);
    if (g_max30102_latest.spo2_valid != 0U)
    {
        spo2_percent = (uint8_t)(((uint16_t)g_max30102_latest.spo2_percent * 3U +
                                  (uint16_t)spo2_percent + 2U) / 4U);
    }

    g_max30102_latest.spo2_percent = spo2_percent;
    g_max30102_latest.spo2_valid = 1U;
    g_spo2_bad_count = 0U;

    quality = (uint32_t)((corr - MAX30102_SPO2_CORR_MIN) *
                         (100.0f / (1.0f - MAX30102_SPO2_CORR_MIN)));
    if (quality > 100U)
    {
        quality = 100U;
    }
    if (quality < 35U)
    {
        quality = 35U;
    }
    if (quality > g_max30102_latest.signal_quality)
    {
        g_max30102_latest.signal_quality = (uint8_t)quality;
    }

    return 1U;
}

static uint8_t max30102_is_supported_id(uint8_t part_id)
{
#if MAX30102_STRICT_PART_ID
    return (part_id == MAX30102_PART_ID) ? 1U : 0U;
#else
    /*
     * Some low-cost MAX30102 breakouts use compatible/re-marked chips or
     * return a non-standard PART_ID.  If the device ACKed register 0xFF and
     * did not return a floating-bus value, allow the standard MAX30102
     * register initialization to continue.
     */
    if ((part_id == 0x00U) || (part_id == 0xFFU))
    {
        return 0U;
    }
    return 1U;
#endif
}

static uint8_t max30102_soft_reset(void)
{
    uint8_t value;
    uint8_t retry;

    if (max30102_write_reg(MAX30102_REG_MODE_CONFIG, 0x40U) != 0U)
    {
        return 0U;
    }

    for (retry = 0U; retry < 20U; retry++)
    {
        delay_ms(5);
        if (max30102_read_reg(MAX30102_REG_MODE_CONFIG, &value) == 0U)
        {
            if ((value & 0x40U) == 0U)
            {
                return 1U;
            }
        }
    }

    return 0U;
}

static uint8_t max30102_write_reg(uint8_t reg, uint8_t value)
{
    iic_start();
    iic_send_byte(MAX30102_I2C_WRITE_ADDR);
    if (iic_wait_ack() != 0U)
    {
        iic_stop();
        return 1U;
    }
    iic_send_byte(reg);
    if (iic_wait_ack() != 0U)
    {
        iic_stop();
        return 1U;
    }
    iic_send_byte(value);
    if (iic_wait_ack() != 0U)
    {
        iic_stop();
        return 1U;
    }
    iic_stop();
    return 0U;
}

static uint8_t max30102_read_reg(uint8_t reg, uint8_t *value)
{
    return max30102_read_bytes(reg, value, 1U);
}

static uint8_t max30102_read_bytes(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t i;

    if ((buf == 0) || (len == 0U))
    {
        return 1U;
    }

    iic_start();
    iic_send_byte(MAX30102_I2C_WRITE_ADDR);
    if (iic_wait_ack() != 0U)
    {
        iic_stop();
        return 1U;
    }
    iic_send_byte(reg);
    if (iic_wait_ack() != 0U)
    {
        iic_stop();
        return 1U;
    }

    iic_start();
    iic_send_byte(MAX30102_I2C_READ_ADDR);
    if (iic_wait_ack() != 0U)
    {
        iic_stop();
        return 1U;
    }

    for (i = 0U; i < len; i++)
    {
        buf[i] = iic_read_byte((i + 1U) < len ? 1U : 0U);
    }
    iic_stop();

    return 0U;
}

static uint8_t max30102_fifo_available(uint8_t *samples)
{
    uint8_t wr_ptr;
    uint8_t rd_ptr;

    if (samples == 0)
    {
        return 0U;
    }

    if (max30102_read_reg(MAX30102_REG_FIFO_WR_PTR, &wr_ptr) != 0U)
    {
        return 0U;
    }
    if (max30102_read_reg(MAX30102_REG_FIFO_RD_PTR, &rd_ptr) != 0U)
    {
        return 0U;
    }

    wr_ptr &= MAX30102_FIFO_PTR_MASK;
    rd_ptr &= MAX30102_FIFO_PTR_MASK;
    if (wr_ptr >= rd_ptr)
    {
        *samples = (uint8_t)(wr_ptr - rd_ptr);
    }
    else
    {
        *samples = (uint8_t)(wr_ptr + MAX30102_FIFO_DEPTH - rd_ptr);
    }

    return 1U;
}

static uint32_t max30102_abs32(int32_t value)
{
    return (value < 0) ? (uint32_t)(-value) : (uint32_t)value;
}

static uint16_t max30102_abs16_diff(uint16_t a, uint16_t b)
{
    return (a > b) ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

static uint32_t max30102_positive_delta(uint32_t value, uint32_t baseline)
{
    return (value > baseline) ? (value - baseline) : 0U;
}
