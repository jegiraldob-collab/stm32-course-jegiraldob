/*
 * Core/common/servo.h
 * Servomotor SG92R en PA6 (TIM3 canal 1), 50 Hz, pulso de 500 a 2500 us
 * Autor: Jeronimo Giraldo Betancur
 */
#ifndef _SERVO_H_
#define _SERVO_H_

#include <stdbool.h>
#include <stdint.h>

void     servo_init(void);                     /* arranca la senal con el servo a 90 grados */
bool     servo_set_angle(uint32_t degrees);    /* de 0 a 180; false si se pasa o no se ha iniciado */
uint32_t servo_get_angle(void);
uint32_t servo_get_pulse_us(void);             /* ancho del pulso que sale ahora */
void     servo_SetSweep(bool on);              /* enciende o apaga el barrido de 0 a 180 */
bool     servo_IsSweeping(void);
void     servo_Update(void);                   /* se llama en cada vuelta de app_loop */

#endif /* _SERVO_H_ */
