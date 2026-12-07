/*Core/common/accel.h   Acelerometro ADXL345 comunicacion I2C1 pb6=scl pb7=sda gnd=sdo*/
/* Autor: Jeronimo Giraldo Betancur */

#ifndef _ACCEL_H_
#define _ACCEL_H_

#include <stdint.h>
#include "stm32f4xx_hal.h"

#define ACCEL_ADDR       (0x53 << 1)    /* direccion de 7 bits corrida para el HAL */
#define ACCEL_REG_DEVID  0x00           /* identificacion del chip */
#define ACCEL_DEVID      0xE5           /* lo que debe responder un ADXL345 */
#define ACCEL_REG_BW_RATE      0x2C     /* cada cuanto hay un dato nuevo */
#define ACCEL_REG_POWER_CTL    0x2D     /* despertar el sensor */
#define ACCEL_REG_DATA_FORMAT  0x31     /* rango y resolucion */
#define ACCEL_REG_DATAX0       0x32     /* primero de los 6 bytes de X, Y, Z */

#define ACCEL_RATE_800HZ       0x0D     /* 800 muestras por segundo */
#define ACCEL_FULL_RES_2G      0x08     /* resolucion completa, rango de +-2 g */
#define ACCEL_MEASURE          0x08     /* bit Measure de POWER_CTL */
#define ACCEL_REG_INT_ENABLE   0x2E     /* que eventos generan interrupcion */
#define ACCEL_INT_DATA_READY   0x80     /* hay un dato nuevo, sale por INT1 */
#define ACCEL_INT_PORT         GPIOB
#define ACCEL_INT_PIN          GPIO_PIN_5
#define ACCEL_BUF_LEN          512      /* muestras por eje */

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} accel_data_t;

HAL_StatusTypeDef accel_ReadRegister(uint8_t reg_address, uint8_t *reg_value);
HAL_StatusTypeDef accel_WriteRegister(uint8_t reg_address, uint8_t reg_value);
HAL_StatusTypeDef accel_Init(void);

uint32_t accel_GetLast(accel_data_t *data);   /* devuelve cuantas muestras van */
void accel_Update(void);                      /* se llama en cada vuelta de app_loop */
void accel_GetStats(uint32_t *interrupts, uint32_t *skipped);   /* avisos de INT1 y muestras saltadas */
void accel_CaptureStart(void);                /* empieza a guardar las proximas 512 muestras */
uint16_t accel_CaptureCount(void);            /* cuantas van guardadas */
uint32_t accel_CaptureTimeMs(void);           /* cuanto tardo la captura completa */
void accel_GetSample(uint16_t index, accel_data_t *data);

#endif /* _ACCEL_H_ */