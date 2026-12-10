/* Core/common/accel.h — acelerometro ADXL345 por SPI1 */
#ifndef ACCEL_H
#define ACCEL_H

#include <stdint.h>

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} accel_data_t;

void     accel_Init(void);                      /* prepara el SPI1 y configura el sensor */
uint8_t  accel_ReadId(void);                    /* devuelve el ID del sensor, o 0 si falla */
void     accel_Start(void);                     /* enciende la interrupcion y empieza a medir */
uint32_t accel_GetCount(void);                  /* cuantas muestras van */
void     accel_GetLatest(accel_data_t *data);   /* copia la ultima muestra */

#endif