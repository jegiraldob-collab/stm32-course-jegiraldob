/*
 * Core/common/servo.c
 * Servomotor SG92R en PA6 (TIM3 canal 1), 50 Hz, pulso de 500 a 2500 us
 * Autor: Jeronimo Giraldo Betancur
 */
#include "stm32f4xx_hal.h"
#include "servo.h"
#include "system.h"

#define SERVO_TICK_HZ       1000000     /* el contador va a 1 MHz: cada paso dura 1 us */
#define SERVO_PERIOD_TICKS  20000       /* 20000 pasos son 20 ms, o sea 50 Hz */
#define SERVO_MIN_US        500         /* pulso a 0 grados: 0.5 ms (datasheet del SG92R) */
#define SERVO_MAX_US        2500        /* pulso a 180 grados: 2.5 ms */
#define SERVO_MAX_ANGLE     180
#define SERVO_START_ANGLE   90          /* posicion central al arrancar */
#define SERVO_SWEEP_STEP_MS 20          /* un grado cada 20 ms: 180 grados en 3.6 s */

static TIM_HandleTypeDef htim_servo;    /* static: solo este archivo lo toca */
static bool servo_started = false;
static uint32_t servo_angle = SERVO_START_ANGLE;
static bool sweep_on = false;
static bool sweep_up = true;            /* true: va hacia 180; false: va hacia 0 */
static uint32_t last_step_ms = 0;

static uint32_t servo_timer_clock_hz(void);
static uint32_t servo_AngleToUs(uint32_t degrees);

/* Deja lista la senal del servo en PA6 y la arranca en 90 grados.
   El orden es el de siempre: relojes, pin, timer, canal y arranque */
void servo_init(void)
{
	GPIO_InitTypeDef gpio = {0};
	TIM_OC_InitTypeDef channel = {0};

	/* 1. relojes del pin (GPIOA) y del timer (TIM3) */
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_TIM3_CLK_ENABLE();

	/* 2. PA6 lo maneja TIM3 (AF2) */
	gpio.Pin       = GPIO_PIN_6;
	gpio.Mode      = GPIO_MODE_AF_PP;
	gpio.Pull      = GPIO_NOPULL;
	gpio.Speed     = GPIO_SPEED_FREQ_LOW;
	gpio.Alternate = GPIO_AF2_TIM3;
	HAL_GPIO_Init(GPIOA, &gpio);

	/* 3. el timer cuenta de 0 a 19999: cada vuelta dura 20 ms */
	htim_servo.Instance               = TIM3;
	htim_servo.Init.Prescaler         = (servo_timer_clock_hz() / SERVO_TICK_HZ) - 1;
	htim_servo.Init.CounterMode       = TIM_COUNTERMODE_UP;
	htim_servo.Init.Period            = SERVO_PERIOD_TICKS - 1;
	htim_servo.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
	htim_servo.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
	if (HAL_TIM_PWM_Init(&htim_servo) != HAL_OK) {
		Error_Handler();
	}

	/* 4. canal 1: el pin esta en alto mientras la cuenta sea menor que el pulso */
	channel.OCMode     = TIM_OCMODE_PWM1;
	channel.Pulse      = servo_AngleToUs(SERVO_START_ANGLE);
	channel.OCPolarity = TIM_OCPOLARITY_HIGH;
	channel.OCFastMode = TIM_OCFAST_DISABLE;
	if (HAL_TIM_PWM_ConfigChannel(&htim_servo, &channel, TIM_CHANNEL_1) != HAL_OK) {
		Error_Handler();
	}

	/* 5. arrancamos; el timer mueve el pin solo, sin interrupcion */
	if (HAL_TIM_PWM_Start(&htim_servo, TIM_CHANNEL_1) != HAL_OK) {
		Error_Handler();
	}
	servo_started = true;
}

/* Mueve el servo. Devuelve false si el angulo pasa de 180 o si no se llamo servo_init() */
bool servo_set_angle(uint32_t degrees)
{
	if ((!servo_started) || (degrees > SERVO_MAX_ANGLE)) {
		return false;
	}
	servo_angle = degrees;
	__HAL_TIM_SET_COMPARE(&htim_servo, TIM_CHANNEL_1, servo_AngleToUs(degrees));
	return true;
}

uint32_t servo_get_angle(void)
{
	return servo_angle;
}

uint32_t servo_get_pulse_us(void)
{
	return servo_AngleToUs(servo_angle);
}

/* Angulo a ancho de pulso. Se multiplica antes de dividir para no perder precision:
   en enteros, 90 / 180 daria 0 */
static uint32_t servo_AngleToUs(uint32_t degrees)
{
	return SERVO_MIN_US + ((degrees * (SERVO_MAX_US - SERVO_MIN_US)) / SERVO_MAX_ANGLE);
}

/* TIM3 esta en APB1: su reloj es PCLK1, o el doble si el prescaler de APB1 no es 1 */
static uint32_t servo_timer_clock_hz(void)
{
	uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

	if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {
		return pclk1;
	}
	return 2 * pclk1;
}

void servo_SetSweep(bool on)
{
        sweep_on = on;
}

bool servo_IsSweeping(void)
{
        return sweep_on;
}

/* Un paso del barrido cada 20 ms. Sin HAL_Delay: casi siempre sale de inmediato */
void servo_Update(void)
{
        uint32_t now = HAL_GetTick();

        if ((!sweep_on) || ((now - last_step_ms) < SERVO_SWEEP_STEP_MS)) {
                return;
        }
        last_step_ms = now;

        if (sweep_up) {
                if (servo_angle < SERVO_MAX_ANGLE) {
                        (void)servo_set_angle(servo_angle + 1);
                }
                if (servo_angle >= SERVO_MAX_ANGLE) {
                        sweep_up = false;            /* llego al extremo: da la vuelta */
                }
        } else {
                if (servo_angle > 0) {
                        (void)servo_set_angle(servo_angle - 1);
                }
                if (servo_angle == 0) {
                        sweep_up = true;
                }
        }
}
