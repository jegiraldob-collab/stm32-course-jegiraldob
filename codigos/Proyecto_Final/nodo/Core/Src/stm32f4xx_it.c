/*
 * stm32f4xx_it.c
 * Aqui quedan las interrupciones generales del proyecto.
 * Autor: Jeronimo Giraldo Betancur
 */

#include "stm32f4xx_hal.h"

/* SysTick: el HAL lo usa para contar el tiempo (HAL_Delay y esperas) */
void SysTick_Handler(void)
{
        HAL_IncTick();
}
