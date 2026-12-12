/*
 * DipStick for the LiteVNA 64: signal source and receiver.
 * GPL v3 or later, like DipStick.
 */
#pragma once
#include <stdint.h>

typedef struct { float re, im; } cf_t;

#define RF_SOURCE_FOUND 1          /* the MS5351M answered on I2C */
#define RF_TCXO_RUNNING 2          /* the core runs from the 24 MHz TCXO (needed to measure) */
int  rf_init(void);                /* returns RF_* flags */
void rf_set_freq(uint64_t hz);     /* 50 kHz .. 6.3 GHz; waits for the source to settle */
/* Raw reflection (port 1 over the reference) at the last frequency set, averaged over the
   usual number of captures for that frequency times `mult`. 0 if the reference was too weak. */
int  rf_measure_s11(cf_t *g, int mult);
/* The same, with port 2 too (transmission from port 1, over the reference; a third more time).
   s21 NULL: port 1 only. */
int  rf_measure(cf_t *s11, cf_t *s21, int mult);
void rf_off(void);                 /* both synthesizers and the MS5351M outputs off */
