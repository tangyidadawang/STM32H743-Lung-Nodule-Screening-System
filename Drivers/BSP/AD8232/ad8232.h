#ifndef __AD8232_H
#define __AD8232_H

#include <stdint.h>

#define AD8232_ADC_MAX_VALUE       4095U
#define AD8232_SAMPLE_RATE_HZ      100U

typedef struct
{
    uint16_t raw;
    uint16_t filtered;
    uint16_t baseline;
    uint16_t envelope;
    uint8_t quality;
    uint8_t lead_off;
    uint8_t heart_rate_valid;
    uint8_t heart_rate_bpm;
} ad8232_signal_t;

uint8_t ad8232_init(void);
uint16_t ad8232_read_raw(void);
void ad8232_process_sample(uint16_t raw, ad8232_signal_t *signal);
uint8_t ad8232_latest(ad8232_signal_t *signal);
uint8_t ad8232_is_ready(void);

#endif
