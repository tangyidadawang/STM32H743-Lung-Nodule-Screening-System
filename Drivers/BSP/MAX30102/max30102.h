#ifndef __MAX30102_H
#define __MAX30102_H

#include <stdint.h>

#define MAX30102_SAMPLE_RATE_HZ     25U
#define MAX30102_READ_ERROR         0U
#define MAX30102_READ_OK            1U
#define MAX30102_READ_NO_DATA       2U

typedef struct
{
    uint8_t present;
    uint8_t signal_quality;
    uint8_t heart_rate_valid;
    uint8_t spo2_valid;
    uint8_t heart_rate_bpm;
    uint8_t spo2_percent;
    uint32_t red_raw;
    uint32_t ir_raw;
    uint32_t red_dc;
    uint32_t ir_dc;
    uint32_t red_ac;
    uint32_t ir_ac;
    int32_t ppg_value;
} max30102_result_t;

uint8_t max30102_init(void);
uint8_t max30102_probe(void);
uint8_t max30102_read_sample(uint32_t *red, uint32_t *ir);
void max30102_process_sample(uint32_t red, uint32_t ir, max30102_result_t *result);
uint8_t max30102_latest(max30102_result_t *result);

#endif
