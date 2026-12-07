/*Core/common/rtc.h real time clock lectura y escritura de registros del DS1307 por I2C2*/
/* Autor: Jeronimo Giraldo Betancur */

#ifndef _RTC_H_
#define _RTC_H_

#include <stdint.h>
#include "stm32f4xx_hal.h"

#define DS1307_ADDR  (0x68U << 1)    /* direccion de 7 bits, corrida para el HAL */
#define RTC_REG_SECONDS  0x00U    /*  segundos, minutos, horas */
#define RTC_REG_DATE  0x04U    /* seguidos: dia, mes, año */

HAL_StatusTypeDef rtc_ReadRegister(uint8_t reg_address, uint8_t *reg_value);
HAL_StatusTypeDef rtc_WriteRegister(uint8_t reg_address, uint8_t reg_value);

uint8_t rtc_BinToBcd(uint8_t value);
uint8_t rtc_BcdToBin(uint8_t value);

typedef struct {
        uint8_t hours;
        uint8_t minutes;
        uint8_t seconds;
} rtc_time_t;

HAL_StatusTypeDef rtc_SetTime(const rtc_time_t *time);
HAL_StatusTypeDef rtc_GetTime(rtc_time_t *time);

typedef struct {
        uint8_t day;
        uint8_t month;
        uint8_t year;    /* 0 a 99 osea 2000 a 2099 */
} rtc_date_t;

HAL_StatusTypeDef rtc_SetDate(const rtc_date_t *date);
HAL_StatusTypeDef rtc_GetDate(rtc_date_t *date);
uint8_t rtc_DaysInMonth(uint8_t month, uint8_t year);



#endif /* _RTC_H_ */