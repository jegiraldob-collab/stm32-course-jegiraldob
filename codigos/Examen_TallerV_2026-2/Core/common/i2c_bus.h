/*Core/common/i2c_bus.h bus I2C2: PB10=SCL, PB9=SDA para el tiny RTC y la pantalla*/
/* Autor: Jeronimo Giraldo Betancur */

#ifndef _I2C_BUS_H_
#define _I2C_BUS_H_

#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <stdint.h>

#define I2C_TIMEOUT_MS   10U     /* mucho mas que una transferencia I2C */

extern I2C_HandleTypeDef hi2c2;
extern I2C_HandleTypeDef hi2c1;

void i2c2_Init(void);
void i2c1_Init(void);
void i2c2_Reset(void);                 /* reinicia el I2C2 si se trabo */

/* Escribe en text las direcciones que contestan en el bus devuelve cuantas */
uint8_t i2c2_ScanBus(char *text, size_t size);

#endif /* _I2C_BUS_H_ */