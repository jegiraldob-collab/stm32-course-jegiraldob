/*Core/common/lcd.h pantalla lcd con 20 columnas 4 filas con adaptador I2C PCF8574*/
/* Autor: Jeronimo Giraldo Betancur */



#ifndef _LCD_H_
#define _LCD_H_

#include <stdint.h>
#include "stm32f4xx_hal.h"

#define LCD_ADDR  (0x22U << 1)    /* direccion de 7 bits corrida para el HAL */

#define LCD_COLUMNS  20U
#define LCD_ROWS      4U

HAL_StatusTypeDef lcd_Init(void);
HAL_StatusTypeDef lcd_Clear(void);
HAL_StatusTypeDef lcd_SetCursor(uint8_t row, uint8_t col);
HAL_StatusTypeDef lcd_Print(const char *text);

#endif /* _LCD_H_ */