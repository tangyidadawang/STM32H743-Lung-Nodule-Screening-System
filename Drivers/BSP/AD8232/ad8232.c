#include "ad8232.h"

#include <string.h>
#include "./SYSTEM/sys/sys.h"

#define AD8232_ADC_INSTANCE        ADC1
#define AD8232_ADC_CHANNEL         ADC_CHANNEL_19
#define AD8232_GPIO_PORT           GPIOA
#define AD8232_GPIO_PIN            GPIO_PIN_5
#define AD8232_LO_PLUS_GPIO_PORT   GPIOA
#define AD8232_LO_PLUS_GPIO_PIN    GPIO_PIN_6
#define AD8232_LO_MINUS_GPIO_PORT  GPIOB
#define AD8232_LO_MINUS_GPIO_PIN   GPIO_PIN_7
#define AD8232_LO_ACTIVE_LEVEL     GPIO_PIN_SET
#define AD8232_CENTER_VALUE        (AD8232_ADC_MAX_VALUE / 2U)
#define AD8232_RAIL_LOW            100U
#define AD8232_RAIL_HIGH           (AD8232_ADC_MAX_VALUE - 100U)
#define AD8232_BASELINE_LOW        350
#define AD8232_BASELINE_HIGH       3750
#define AD8232_BASELINE_DIV        256
#define AD8232_DISPLAY_LP_NUM      2
#define AD8232_DISPLAY_LP_DEN      5
#define AD8232_DISPLAY_DRIFT_DIV   48
#define AD8232_DISPLAY_DERIV_CLIP  360
#define AD8232_DISPLAY_QRS_BOOST   4
#define AD8232_DISPLAY_SAMPLE_CLIP 1500
#define AD8232_ENV_CONTACT_MAX     1600U
#define AD8232_DIFF_NOISE_MAX      900U
#define AD8232_QRS_WINDOW_SAMPLES  ((AD8232_SAMPLE_RATE_HZ * 15U) / 100U)
#define AD8232_QRS_MIN_INTEGRATED  80U
#define AD8232_QRS_DERIV_CLIP      800
#define AD8232_QRS_REFRACTORY      ((AD8232_SAMPLE_RATE_HZ * 25U) / 100U)
#define AD8232_QRS_INTERVAL_MIN    ((AD8232_SAMPLE_RATE_HZ * 33U) / 100U)
#define AD8232_QRS_INTERVAL_MAX    ((AD8232_SAMPLE_RATE_HZ * 150U) / 100U)
#define AD8232_QRS_LOST_SAMPLES    (AD8232_SAMPLE_RATE_HZ * 3U)
#define AD8232_QRS_VALID_PEAKS     1U
#define AD8232_CONTACT_SCORE_ON    25U
#define AD8232_LO_DEBOUNCE_SAMPLES 3U
#define AD8232_ADC_AVG_SAMPLES     7U
#define AD8232_HR_OUTPUT_MIN_BPM   40U
#define AD8232_HR_OUTPUT_MAX_BPM   180U
#define AD8232_HR_INTERVAL_BUF_SIZE 5U
#define AD8232_HR_VALID_INTERVALS  2U
#define AD8232_HR_JUMP_LIMIT_PERCENT 35U

static ADC_HandleTypeDef g_ad8232_adc;
static uint8_t g_ad8232_ready;
static ad8232_signal_t g_ad8232_latest;
static int32_t g_ad8232_baseline;
static int32_t g_ad8232_display_lp;
static int32_t g_ad8232_display_drift;
static int32_t g_ad8232_display_prev_band;
static uint32_t g_ad8232_envelope;
static uint32_t g_ad8232_diff_envelope;
static uint32_t g_ad8232_qrs_energy_buf[AD8232_QRS_WINDOW_SAMPLES];
static uint32_t g_ad8232_qrs_energy_sum;
static uint32_t g_ad8232_qrs_integrated;
static uint32_t g_ad8232_qrs_prev_integrated;
static uint32_t g_ad8232_qrs_prev2_integrated;
static uint32_t g_ad8232_qrs_signal_level;
static uint32_t g_ad8232_qrs_noise_level;
static int32_t g_ad8232_qrs_prev_sample;
static uint16_t g_ad8232_prev_raw;
static uint16_t g_ad8232_sample_index;
static uint16_t g_ad8232_last_peak_index;
static uint16_t g_ad8232_hr_intervals[AD8232_HR_INTERVAL_BUF_SIZE];
static uint16_t g_ad8232_hr_smoothed_interval;
static uint8_t g_ad8232_qrs_energy_pos;
static uint8_t g_ad8232_qrs_energy_count;
static uint8_t g_ad8232_refractory;
static uint8_t g_ad8232_valid_peak_count;
static uint8_t g_ad8232_hr_interval_count;
static uint8_t g_ad8232_hr_interval_pos;
static uint8_t g_ad8232_hr_valid;
static uint8_t g_ad8232_hr_bpm;
static uint8_t g_ad8232_contact_score;
static uint8_t g_ad8232_ecg_valid;
static uint8_t g_ad8232_filter_ready;
static uint8_t g_ad8232_hw_lead_off;
static uint8_t g_ad8232_lo_off_count;
static uint8_t g_ad8232_lo_on_count;

static uint32_t ad8232_abs32(int32_t value);
static uint16_t ad8232_abs16_diff(uint16_t a, uint16_t b);
static uint16_t ad8232_centered_to_adc(int32_t centered);
static int32_t ad8232_limit32(int32_t value, int32_t min_value, int32_t max_value);
static uint8_t ad8232_update_qrs(int32_t display_sample, uint8_t contact_candidate);
static uint8_t ad8232_interval_is_stable(uint16_t interval);
static void ad8232_accept_peak_interval(uint16_t interval);
static uint16_t ad8232_median_interval(void);
static void ad8232_reset_hr_state(void);
static uint8_t ad8232_read_leads_off(void);
static void ad8232_reset_qrs_state(void);
static void ad8232_reset_filter_state(void);

uint8_t ad8232_init(void)
{
    GPIO_InitTypeDef gpio_init;
    GPIO_InitTypeDef lo_gpio_init;
    ADC_ChannelConfTypeDef channel_config;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_ADC12_CLK_ENABLE();
#ifdef RCC_ADCCLKSOURCE_CLKP
    __HAL_RCC_ADC_CONFIG(RCC_ADCCLKSOURCE_CLKP);
#endif

    memset(&gpio_init, 0, sizeof(gpio_init));
    gpio_init.Pin = AD8232_GPIO_PIN;
    gpio_init.Mode = GPIO_MODE_ANALOG;
    gpio_init.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(AD8232_GPIO_PORT, &gpio_init);

    memset(&lo_gpio_init, 0, sizeof(lo_gpio_init));
    lo_gpio_init.Mode = GPIO_MODE_INPUT;
    lo_gpio_init.Pull = GPIO_PULLDOWN;
    lo_gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
    lo_gpio_init.Pin = AD8232_LO_PLUS_GPIO_PIN;
    HAL_GPIO_Init(AD8232_LO_PLUS_GPIO_PORT, &lo_gpio_init);
    lo_gpio_init.Pin = AD8232_LO_MINUS_GPIO_PIN;
    HAL_GPIO_Init(AD8232_LO_MINUS_GPIO_PORT, &lo_gpio_init);

    memset(&g_ad8232_adc, 0, sizeof(g_ad8232_adc));
    g_ad8232_adc.Instance = AD8232_ADC_INSTANCE;
    g_ad8232_adc.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV8;
    g_ad8232_adc.Init.Resolution = ADC_RESOLUTION_12B;
    g_ad8232_adc.Init.ScanConvMode = ADC_SCAN_DISABLE;
    g_ad8232_adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    g_ad8232_adc.Init.LowPowerAutoWait = DISABLE;
    g_ad8232_adc.Init.ContinuousConvMode = DISABLE;
    g_ad8232_adc.Init.NbrOfConversion = 1;
    g_ad8232_adc.Init.DiscontinuousConvMode = DISABLE;
    g_ad8232_adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    g_ad8232_adc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    g_ad8232_adc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
    g_ad8232_adc.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    g_ad8232_adc.Init.LeftBitShift = ADC_LEFTBITSHIFT_NONE;
    g_ad8232_adc.Init.OversamplingMode = DISABLE;

    if (HAL_ADC_Init(&g_ad8232_adc) != HAL_OK)
    {
        g_ad8232_ready = 0U;
        return 0U;
    }

#ifdef ADC_CALIB_OFFSET
    (void)HAL_ADCEx_Calibration_Start(&g_ad8232_adc, ADC_CALIB_OFFSET, ADC_SINGLE_ENDED);
#endif

    memset(&channel_config, 0, sizeof(channel_config));
    channel_config.Channel = AD8232_ADC_CHANNEL;
    channel_config.Rank = ADC_REGULAR_RANK_1;
#ifdef ADC_SAMPLETIME_387CYCLES_5
    channel_config.SamplingTime = ADC_SAMPLETIME_387CYCLES_5;
#else
    channel_config.SamplingTime = ADC_SAMPLETIME_64CYCLES_5;
#endif
    channel_config.SingleDiff = ADC_SINGLE_ENDED;
    channel_config.OffsetNumber = ADC_OFFSET_NONE;
    channel_config.Offset = 0;

    if (HAL_ADC_ConfigChannel(&g_ad8232_adc, &channel_config) != HAL_OK)
    {
        g_ad8232_ready = 0U;
        return 0U;
    }

    ad8232_reset_filter_state();
    g_ad8232_ready = 1U;
    return 1U;
}

uint16_t ad8232_read_raw(void)
{
    uint32_t value;
    uint32_t sum;
    uint32_t min_value;
    uint32_t max_value;
    uint8_t sample_count;
    uint8_t i;

    if (g_ad8232_ready == 0U)
    {
        return (uint16_t)(AD8232_ADC_MAX_VALUE / 2U);
    }

    sum = 0U;
    min_value = AD8232_ADC_MAX_VALUE;
    max_value = 0U;
    sample_count = 0U;
    for (i = 0U; i < AD8232_ADC_AVG_SAMPLES; i++)
    {
        value = AD8232_ADC_MAX_VALUE / 2U;
        if (HAL_ADC_Start(&g_ad8232_adc) == HAL_OK)
        {
            if (HAL_ADC_PollForConversion(&g_ad8232_adc, 2U) == HAL_OK)
            {
                value = HAL_ADC_GetValue(&g_ad8232_adc);
                if (value > AD8232_ADC_MAX_VALUE)
                {
                    value = AD8232_ADC_MAX_VALUE;
                }
                sum += value;
                if (value < min_value)
                {
                    min_value = value;
                }
                if (value > max_value)
                {
                    max_value = value;
                }
                sample_count++;
            }
            (void)HAL_ADC_Stop(&g_ad8232_adc);
        }
    }

    if (sample_count >= 3U)
    {
        sum = sum - min_value - max_value;
        value = sum / (uint32_t)(sample_count - 2U);
    }
    else if (sample_count > 0U)
    {
        value = sum / sample_count;
    }
    else
    {
        value = AD8232_ADC_MAX_VALUE / 2U;
    }

    return (uint16_t)value;
}

void ad8232_process_sample(uint16_t raw, ad8232_signal_t *signal)
{
    int32_t raw_i;
    int32_t high_pass;
    int32_t band_pass;
    int32_t display_sample;
    int32_t display_deriv;
    int32_t diff;
    int32_t display_adc;
    uint32_t env;
    uint32_t diff_env;
    uint32_t quality;
    uint32_t qrs_margin;
    uint8_t contact_candidate;
    uint8_t qrs_detected;
    uint8_t lead_off;
    uint8_t hw_lead_off;

    raw_i = (int32_t)raw;
    if (g_ad8232_filter_ready == 0U)
    {
        g_ad8232_baseline = raw_i;
        g_ad8232_display_lp = 0;
        g_ad8232_display_drift = 0;
        g_ad8232_display_prev_band = 0;
        g_ad8232_envelope = 0U;
        g_ad8232_diff_envelope = 0U;
        g_ad8232_prev_raw = raw;
        g_ad8232_sample_index = 0U;
        ad8232_reset_qrs_state();
        g_ad8232_contact_score = 0U;
        g_ad8232_ecg_valid = 0U;
        g_ad8232_filter_ready = 1U;
    }

    g_ad8232_sample_index++;
    g_ad8232_baseline = ((g_ad8232_baseline * (AD8232_BASELINE_DIV - 1)) + raw_i) /
                         AD8232_BASELINE_DIV;
    high_pass = raw_i - g_ad8232_baseline;
    g_ad8232_display_lp = ((g_ad8232_display_lp *
                            (AD8232_DISPLAY_LP_DEN - AD8232_DISPLAY_LP_NUM)) +
                           (high_pass * AD8232_DISPLAY_LP_NUM)) /
                          AD8232_DISPLAY_LP_DEN;
    g_ad8232_display_drift = ((g_ad8232_display_drift * (AD8232_DISPLAY_DRIFT_DIV - 1)) +
                              g_ad8232_display_lp) / AD8232_DISPLAY_DRIFT_DIV;
    band_pass = g_ad8232_display_lp - g_ad8232_display_drift;
    display_deriv = band_pass - g_ad8232_display_prev_band;
    g_ad8232_display_prev_band = band_pass;
    display_deriv = ad8232_limit32(display_deriv,
                                   -AD8232_DISPLAY_DERIV_CLIP,
                                   AD8232_DISPLAY_DERIV_CLIP);
    display_sample = band_pass + (display_deriv / AD8232_DISPLAY_QRS_BOOST);
    display_sample = ad8232_limit32(display_sample,
                                    -AD8232_DISPLAY_SAMPLE_CLIP,
                                    AD8232_DISPLAY_SAMPLE_CLIP);
    g_ad8232_envelope = ((g_ad8232_envelope * 31U) +
                         ad8232_abs32(display_sample)) / 32U;

    diff = raw_i - (int32_t)g_ad8232_prev_raw;
    g_ad8232_prev_raw = raw;
    g_ad8232_diff_envelope = ((g_ad8232_diff_envelope * 31U) + ad8232_abs32(diff)) / 32U;

    env = g_ad8232_envelope;
    diff_env = g_ad8232_diff_envelope;
    lead_off = 0U;
    hw_lead_off = ad8232_read_leads_off();
    quality = 0U;
    contact_candidate = 1U;

    if (hw_lead_off != 0U)
    {
        contact_candidate = 0U;
    }
    else if ((raw <= AD8232_RAIL_LOW) ||
        (raw >= AD8232_RAIL_HIGH) ||
        (g_ad8232_baseline < AD8232_BASELINE_LOW) ||
        (g_ad8232_baseline > AD8232_BASELINE_HIGH))
    {
        contact_candidate = 0U;
    }
    else if ((env > AD8232_ENV_CONTACT_MAX) ||
             (diff_env > AD8232_DIFF_NOISE_MAX))
    {
        contact_candidate = 0U;
    }

    qrs_detected = ad8232_update_qrs(display_sample, contact_candidate);

    if (contact_candidate != 0U)
    {
        if (g_ad8232_contact_score < 100U)
        {
            g_ad8232_contact_score = (uint8_t)((g_ad8232_contact_score +
                                                ((qrs_detected != 0U) ? 8U : 2U)) > 100U ?
                                               100U :
                                               (g_ad8232_contact_score +
                                                ((qrs_detected != 0U) ? 8U : 2U)));
        }
    }
    else
    {
        g_ad8232_contact_score = (g_ad8232_contact_score > 12U) ?
                                 (uint8_t)(g_ad8232_contact_score - 12U) : 0U;
        if (g_ad8232_contact_score == 0U)
        {
            ad8232_reset_qrs_state();
            g_ad8232_ecg_valid = 0U;
        }
    }

    if ((g_ad8232_last_peak_index != 0U) &&
        ((uint16_t)(g_ad8232_sample_index - g_ad8232_last_peak_index) > AD8232_QRS_LOST_SAMPLES))
    {
        g_ad8232_valid_peak_count = 0U;
        g_ad8232_ecg_valid = 0U;
    }

    qrs_margin = (g_ad8232_qrs_signal_level > g_ad8232_qrs_noise_level) ?
                 (g_ad8232_qrs_signal_level - g_ad8232_qrs_noise_level) : 0U;
    if ((g_ad8232_contact_score >= AD8232_CONTACT_SCORE_ON) &&
        (g_ad8232_valid_peak_count >= AD8232_QRS_VALID_PEAKS) &&
        (qrs_margin >= AD8232_QRS_MIN_INTEGRATED))
    {
        g_ad8232_ecg_valid = 1U;
    }
    else if ((g_ad8232_contact_score == 0U) || (g_ad8232_valid_peak_count == 0U))
    {
        g_ad8232_ecg_valid = 0U;
    }

    lead_off = (hw_lead_off != 0U) ? 1U : 0U;
    if (lead_off == 0U)
    {
        quality = 20U + ((uint32_t)g_ad8232_contact_score / 2U) +
                  ((uint32_t)g_ad8232_valid_peak_count * 10U);
        if (g_ad8232_qrs_signal_level > 0U)
        {
            quality += (qrs_margin * 30U) / g_ad8232_qrs_signal_level;
        }
        if (quality > 100U)
        {
            quality = 100U;
        }
        if ((diff_env > 260U) && (quality > 20U))
        {
            quality -= 20U;
        }
    }

    g_ad8232_latest.raw = raw;
    g_ad8232_latest.baseline = (uint16_t)g_ad8232_baseline;
    g_ad8232_latest.envelope = (env > 65535U) ? 65535U : (uint16_t)env;
    g_ad8232_latest.quality = (uint8_t)quality;
    g_ad8232_latest.lead_off = lead_off;
    if ((lead_off == 0U) &&
        (g_ad8232_ecg_valid != 0U) &&
        (g_ad8232_hr_valid != 0U) &&
        (quality >= 45U))
    {
        g_ad8232_latest.heart_rate_valid = 1U;
        g_ad8232_latest.heart_rate_bpm = g_ad8232_hr_bpm;
    }
    else
    {
        g_ad8232_latest.heart_rate_valid = 0U;
        g_ad8232_latest.heart_rate_bpm = 0U;
    }

    display_adc = (hw_lead_off != 0U) ?
                  (int32_t)AD8232_CENTER_VALUE :
                  (int32_t)ad8232_centered_to_adc(display_sample);
    g_ad8232_latest.filtered = (uint16_t)display_adc;

    if (signal != 0)
    {
        *signal = g_ad8232_latest;
    }
}

uint8_t ad8232_latest(ad8232_signal_t *signal)
{
    if (signal == 0)
    {
        return 0U;
    }

    *signal = g_ad8232_latest;
    return (g_ad8232_ready != 0U) ? 1U : 0U;
}

uint8_t ad8232_is_ready(void)
{
    return g_ad8232_ready;
}

static void ad8232_reset_filter_state(void)
{
    memset(&g_ad8232_latest, 0, sizeof(g_ad8232_latest));
    g_ad8232_baseline = (int32_t)AD8232_CENTER_VALUE;
    g_ad8232_display_lp = 0;
    g_ad8232_display_drift = 0;
    g_ad8232_display_prev_band = 0;
    g_ad8232_envelope = 0U;
    g_ad8232_diff_envelope = 0U;
    g_ad8232_prev_raw = (uint16_t)AD8232_CENTER_VALUE;
    g_ad8232_sample_index = 0U;
    ad8232_reset_qrs_state();
    g_ad8232_contact_score = 0U;
    g_ad8232_ecg_valid = 0U;
    g_ad8232_filter_ready = 0U;
    g_ad8232_hw_lead_off = 1U;
    g_ad8232_lo_off_count = AD8232_LO_DEBOUNCE_SAMPLES;
    g_ad8232_lo_on_count = 0U;
}

static void ad8232_reset_qrs_state(void)
{
    memset(g_ad8232_qrs_energy_buf, 0, sizeof(g_ad8232_qrs_energy_buf));
    g_ad8232_qrs_energy_sum = 0U;
    g_ad8232_qrs_integrated = 0U;
    g_ad8232_qrs_prev_integrated = 0U;
    g_ad8232_qrs_prev2_integrated = 0U;
    g_ad8232_qrs_signal_level = 0U;
    g_ad8232_qrs_noise_level = 0U;
    g_ad8232_qrs_prev_sample = g_ad8232_display_lp;
    g_ad8232_qrs_energy_pos = 0U;
    g_ad8232_qrs_energy_count = 0U;
    g_ad8232_last_peak_index = 0U;
    g_ad8232_refractory = 0U;
    g_ad8232_valid_peak_count = 0U;
    ad8232_reset_hr_state();
}

static uint32_t ad8232_abs32(int32_t value)
{
    return (value < 0) ? (uint32_t)(-value) : (uint32_t)value;
}

static uint16_t ad8232_abs16_diff(uint16_t a, uint16_t b)
{
    return (a >= b) ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

static uint16_t ad8232_centered_to_adc(int32_t centered)
{
    int32_t value;

    value = (int32_t)AD8232_CENTER_VALUE + centered;
    if (value < 0)
    {
        value = 0;
    }
    else if (value > (int32_t)AD8232_ADC_MAX_VALUE)
    {
        value = (int32_t)AD8232_ADC_MAX_VALUE;
    }

    return (uint16_t)value;
}

static int32_t ad8232_limit32(int32_t value, int32_t min_value, int32_t max_value)
{
    if (value < min_value)
    {
        return min_value;
    }
    if (value > max_value)
    {
        return max_value;
    }
    return value;
}

static uint8_t ad8232_read_leads_off(void)
{
    GPIO_PinState lo_plus;
    GPIO_PinState lo_minus;
    uint8_t raw_lead_off;

    lo_plus = HAL_GPIO_ReadPin(AD8232_LO_PLUS_GPIO_PORT, AD8232_LO_PLUS_GPIO_PIN);
    lo_minus = HAL_GPIO_ReadPin(AD8232_LO_MINUS_GPIO_PORT, AD8232_LO_MINUS_GPIO_PIN);
    raw_lead_off = ((lo_plus == AD8232_LO_ACTIVE_LEVEL) ||
                    (lo_minus == AD8232_LO_ACTIVE_LEVEL)) ? 1U : 0U;

    if (raw_lead_off != 0U)
    {
        if (g_ad8232_lo_off_count < AD8232_LO_DEBOUNCE_SAMPLES)
        {
            g_ad8232_lo_off_count++;
        }
        g_ad8232_lo_on_count = 0U;
        if (g_ad8232_lo_off_count >= AD8232_LO_DEBOUNCE_SAMPLES)
        {
            g_ad8232_hw_lead_off = 1U;
        }
    }
    else
    {
        if (g_ad8232_lo_on_count < AD8232_LO_DEBOUNCE_SAMPLES)
        {
            g_ad8232_lo_on_count++;
        }
        g_ad8232_lo_off_count = 0U;
        if (g_ad8232_lo_on_count >= AD8232_LO_DEBOUNCE_SAMPLES)
        {
            g_ad8232_hw_lead_off = 0U;
        }
    }

    return g_ad8232_hw_lead_off;
}

static uint8_t ad8232_update_qrs(int32_t display_sample, uint8_t contact_candidate)
{
    int32_t deriv;
    uint32_t abs_deriv;
    uint32_t energy;
    uint32_t old_energy;
    uint32_t integrated;
    uint32_t threshold;
    uint32_t peak_energy;
    uint16_t peak_index;
    uint16_t interval;
    uint8_t detected;

    detected = 0U;
    deriv = display_sample - g_ad8232_qrs_prev_sample;
    g_ad8232_qrs_prev_sample = display_sample;

    if (deriv > AD8232_QRS_DERIV_CLIP)
    {
        deriv = AD8232_QRS_DERIV_CLIP;
    }
    else if (deriv < -AD8232_QRS_DERIV_CLIP)
    {
        deriv = -AD8232_QRS_DERIV_CLIP;
    }

    abs_deriv = ad8232_abs32(deriv);
    energy = abs_deriv * abs_deriv;
    old_energy = g_ad8232_qrs_energy_buf[g_ad8232_qrs_energy_pos];
    g_ad8232_qrs_energy_buf[g_ad8232_qrs_energy_pos] = energy;
    g_ad8232_qrs_energy_pos++;
    if (g_ad8232_qrs_energy_pos >= AD8232_QRS_WINDOW_SAMPLES)
    {
        g_ad8232_qrs_energy_pos = 0U;
    }

    if (g_ad8232_qrs_energy_count < AD8232_QRS_WINDOW_SAMPLES)
    {
        g_ad8232_qrs_energy_count++;
        g_ad8232_qrs_energy_sum += energy;
    }
    else
    {
        g_ad8232_qrs_energy_sum += energy;
        g_ad8232_qrs_energy_sum -= old_energy;
    }

    integrated = g_ad8232_qrs_energy_sum /
                 ((g_ad8232_qrs_energy_count == 0U) ? 1U : g_ad8232_qrs_energy_count);
    g_ad8232_qrs_integrated = integrated;

    if (g_ad8232_refractory > 0U)
    {
        g_ad8232_refractory--;
    }

    threshold = g_ad8232_qrs_noise_level;
    if (g_ad8232_qrs_signal_level > g_ad8232_qrs_noise_level)
    {
        threshold += (g_ad8232_qrs_signal_level - g_ad8232_qrs_noise_level) / 4U;
    }
    if (threshold < AD8232_QRS_MIN_INTEGRATED)
    {
        threshold = AD8232_QRS_MIN_INTEGRATED;
    }

    if ((g_ad8232_qrs_energy_count >= AD8232_QRS_WINDOW_SAMPLES) &&
        (g_ad8232_qrs_prev_integrated > g_ad8232_qrs_prev2_integrated) &&
        (g_ad8232_qrs_prev_integrated >= integrated))
    {
        peak_energy = g_ad8232_qrs_prev_integrated;
        peak_index = (uint16_t)(g_ad8232_sample_index - 1U);

        if ((contact_candidate != 0U) &&
            (g_ad8232_refractory == 0U) &&
            (peak_energy > threshold))
        {
            if (g_ad8232_last_peak_index == 0U)
            {
                g_ad8232_valid_peak_count = 1U;
            }
            else
            {
                interval = (uint16_t)(peak_index - g_ad8232_last_peak_index);
                if ((interval >= AD8232_QRS_INTERVAL_MIN) &&
                    (interval <= AD8232_QRS_INTERVAL_MAX))
                {
                    if (ad8232_interval_is_stable(interval) != 0U)
                    {
                        if (g_ad8232_valid_peak_count < 4U)
                        {
                            g_ad8232_valid_peak_count++;
                        }
                        ad8232_accept_peak_interval(interval);
                    }
                    else
                    {
                        g_ad8232_valid_peak_count = 1U;
                        ad8232_reset_hr_state();
                    }
                }
                else
                {
                    g_ad8232_valid_peak_count = 1U;
                    ad8232_reset_hr_state();
                }
            }

            g_ad8232_last_peak_index = peak_index;
            g_ad8232_refractory = AD8232_QRS_REFRACTORY;
            if (g_ad8232_qrs_signal_level == 0U)
            {
                g_ad8232_qrs_signal_level = peak_energy;
            }
            else
            {
                g_ad8232_qrs_signal_level = ((g_ad8232_qrs_signal_level * 7U) +
                                             peak_energy) / 8U;
            }
            detected = 1U;
        }
        else if (peak_energy > 0U)
        {
            if (g_ad8232_qrs_noise_level == 0U)
            {
                g_ad8232_qrs_noise_level = peak_energy;
            }
            else
            {
                g_ad8232_qrs_noise_level = ((g_ad8232_qrs_noise_level * 15U) +
                                            peak_energy) / 16U;
            }
        }
    }

    g_ad8232_qrs_prev2_integrated = g_ad8232_qrs_prev_integrated;
    g_ad8232_qrs_prev_integrated = integrated;

    return detected;
}

static void ad8232_reset_hr_state(void)
{
    memset(g_ad8232_hr_intervals, 0, sizeof(g_ad8232_hr_intervals));
    g_ad8232_hr_smoothed_interval = 0U;
    g_ad8232_hr_interval_count = 0U;
    g_ad8232_hr_interval_pos = 0U;
    g_ad8232_hr_valid = 0U;
    g_ad8232_hr_bpm = 0U;
}

static uint8_t ad8232_interval_is_stable(uint16_t interval)
{
    uint16_t diff;
    uint32_t limit;

    if ((g_ad8232_hr_smoothed_interval == 0U) ||
        (g_ad8232_hr_interval_count < 2U))
    {
        return 1U;
    }

    diff = ad8232_abs16_diff(interval, g_ad8232_hr_smoothed_interval);
    limit = ((uint32_t)g_ad8232_hr_smoothed_interval * AD8232_HR_JUMP_LIMIT_PERCENT) / 100U;
    if (limit < 3U)
    {
        limit = 3U;
    }

    return ((uint32_t)diff <= limit) ? 1U : 0U;
}

static void ad8232_accept_peak_interval(uint16_t interval)
{
    uint16_t median;
    uint16_t bpm;

    g_ad8232_hr_intervals[g_ad8232_hr_interval_pos] = interval;
    g_ad8232_hr_interval_pos++;
    if (g_ad8232_hr_interval_pos >= AD8232_HR_INTERVAL_BUF_SIZE)
    {
        g_ad8232_hr_interval_pos = 0U;
    }
    if (g_ad8232_hr_interval_count < AD8232_HR_INTERVAL_BUF_SIZE)
    {
        g_ad8232_hr_interval_count++;
    }

    median = ad8232_median_interval();
    if (median == 0U)
    {
        return;
    }
    if (g_ad8232_hr_smoothed_interval == 0U)
    {
        g_ad8232_hr_smoothed_interval = median;
    }
    else
    {
        g_ad8232_hr_smoothed_interval = (uint16_t)(((uint32_t)g_ad8232_hr_smoothed_interval * 3U +
                                                    (uint32_t)median + 2U) / 4U);
    }

    bpm = (uint16_t)((60U * AD8232_SAMPLE_RATE_HZ +
                      (g_ad8232_hr_smoothed_interval / 2U)) /
                     g_ad8232_hr_smoothed_interval);
    if ((g_ad8232_hr_interval_count >= AD8232_HR_VALID_INTERVALS) &&
        (bpm >= AD8232_HR_OUTPUT_MIN_BPM) &&
        (bpm <= AD8232_HR_OUTPUT_MAX_BPM))
    {
        g_ad8232_hr_bpm = (uint8_t)bpm;
        g_ad8232_hr_valid = 1U;
    }
}

static uint16_t ad8232_median_interval(void)
{
    uint16_t values[AD8232_HR_INTERVAL_BUF_SIZE];
    uint8_t i;
    uint8_t j;
    uint16_t tmp;

    if (g_ad8232_hr_interval_count == 0U)
    {
        return 0U;
    }

    for (i = 0U; i < g_ad8232_hr_interval_count; i++)
    {
        values[i] = g_ad8232_hr_intervals[i];
    }
    for (i = 1U; i < g_ad8232_hr_interval_count; i++)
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

    return values[g_ad8232_hr_interval_count / 2U];
}
