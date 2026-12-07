/*Core/common/rtc.c lectura y escritura de los registros del DS1307 */
/* Autor: Jeronimo Giraldo Betancur */

#include "rtc.h"
#include "i2c_bus.h"

/*Lee un registro El valor sale por un puntero, porque el retorno ya lo usamos para decir si
la transferencia salio bien*/

HAL_StatusTypeDef rtc_ReadRegister(uint8_t reg_address, uint8_t *reg_value)
{
        HAL_StatusTypeDef status;

        /* escribimos el numero de registro, DS1307 lo guarda en su puntero */
        status = HAL_I2C_Master_Transmit(&hi2c2, DS1307_ADDR, &reg_address, 1U, I2C_TIMEOUT_MS);
        if (status != HAL_OK) {
                return status;
        }
        /* leemos desde el registro al que apunta el puntero */
        return HAL_I2C_Master_Receive(&hi2c2, DS1307_ADDR, reg_value, 1U, I2C_TIMEOUT_MS);
}

/* Escribe un registro en una sola transferencia van el numero y el valor */
HAL_StatusTypeDef rtc_WriteRegister(uint8_t reg_address, uint8_t reg_value)
{
        uint8_t bytes[2];

        bytes[0] = reg_address;
        bytes[1] = reg_value;
        return HAL_I2C_Master_Transmit(&hi2c2, DS1307_ADDR, bytes, 2U, I2C_TIMEOUT_MS);
}
/* 37 -> 0x37 la cifra de las decenas va en los 4 bits de arriba */
uint8_t rtc_BinToBcd(uint8_t value)
{
        return (uint8_t)(((value / 10U) << 4) | (value % 10U));
}

/* 0x37 -> 37 */
uint8_t rtc_BcdToBin(uint8_t value)
{
        return (uint8_t)(((value >> 4) * 10U) + (value & 0x0FU));
}

/* Escribe horas, minutos y segundos de una sola vez y arranca el reloj
   el bit 7 de los segundos queda en 0 y el bit 6 de las horas en 0 */
HAL_StatusTypeDef rtc_SetTime(const rtc_time_t *time)
{
        uint8_t bytes[3];

        bytes[0] = rtc_BinToBcd(time->seconds);
        bytes[1] = rtc_BinToBcd(time->minutes);
        bytes[2] = rtc_BinToBcd(time->hours);
        return HAL_I2C_Mem_Write(&hi2c2, DS1307_ADDR, RTC_REG_SECONDS,
                                 I2C_MEMADD_SIZE_8BIT, bytes, 3U, I2C_TIMEOUT_MS);
}

/* Lee los tres registros de una sola vez. Con las mascaras quitamos
   el bit CH de los segundos y el bit de formato de las horas */
HAL_StatusTypeDef rtc_GetTime(rtc_time_t *time)
{
        uint8_t bytes[3];
        HAL_StatusTypeDef status;

        status = HAL_I2C_Mem_Read(&hi2c2, DS1307_ADDR, RTC_REG_SECONDS,
                                  I2C_MEMADD_SIZE_8BIT, bytes, 3U, I2C_TIMEOUT_MS);
        if (status != HAL_OK) {
                return status;
        }
        time->seconds = rtc_BcdToBin(bytes[0] & 0x7FU);
        time->minutes = rtc_BcdToBin(bytes[1] & 0x7FU);
        time->hours   = rtc_BcdToBin(bytes[2] & 0x3FU);
        return HAL_OK;
}
/* Escribe dia mes y año de una sola vez */
HAL_StatusTypeDef rtc_SetDate(const rtc_date_t *date)
{
        uint8_t bytes[3];

        bytes[0] = rtc_BinToBcd(date->day);
        bytes[1] = rtc_BinToBcd(date->month);
        bytes[2] = rtc_BinToBcd(date->year);
        return HAL_I2C_Mem_Write(&hi2c2, DS1307_ADDR, RTC_REG_DATE,
                                 I2C_MEMADD_SIZE_8BIT, bytes, 3U, I2C_TIMEOUT_MS);
}
/* Lee dia, mes y año de una sola vez las mascaras dejan solo los bits que son fecha */
HAL_StatusTypeDef rtc_GetDate(rtc_date_t *date)
{
        uint8_t bytes[3];
        HAL_StatusTypeDef status;

        status = HAL_I2C_Mem_Read(&hi2c2, DS1307_ADDR, RTC_REG_DATE,
                                  I2C_MEMADD_SIZE_8BIT, bytes, 3U, I2C_TIMEOUT_MS);
        if (status != HAL_OK) {
                return status;
        }
        date->day   = rtc_BcdToBin(bytes[0] & 0x3FU);
        date->month = rtc_BcdToBin(bytes[1] & 0x1FU);
        date->year  = rtc_BcdToBin(bytes[2]);
        return HAL_OK;
}
/* Dias que tiene un mes devuelve 0 si el mes no existe
   Entre 2000 y 2099 todo año divisible por 4 es bisiesto */
uint8_t rtc_DaysInMonth(uint8_t month, uint8_t year)
{
        static const uint8_t days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

        if ((month < 1U) || (month > 12U)) {
                return 0U;
        }
        if ((month == 2U) && ((year % 4U) == 0U)) {
                return 29U;
        }
        return days[month - 1U];
}