/* Core/common/heartbeat.c — el LED que parpadea para mostrar que todo sigue vivo */
#include "stm32f4xx_hal.h"
#include "heartbeat.h"
#include "system.h"

#define HB_TIM       TIM2
#define HB_TICK_HZ   10000        /* el contador va a 10 kHz: cada paso dura 0.1 ms */
#define HB_LED_PORT  GPIOC
#define HB_LED_PIN   GPIO_PIN_13   /* PC13: el LED de la Black Pill, enciende en bajo */

static TIM_HandleTypeDef htim_hb;  /* static: solo este archivo lo puede usar */
static volatile uint32_t hb_period_ms;

/* El reloj de TIM2 es el de APB1, o el doble si APB1 esta dividido */
static uint32_t hb_timer_clock_hz(void)
{
        uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

        if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1)
        {
                return pclk1;
        }
        return 2 * pclk1;
}
void heartbeat_init(uint32_t toggle_ms)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. Prendemos los relojes del LED (GPIOC) y del timer (TIM2) */
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();

    /* 2. El pin del LED como salida */
    gpio.Pin   = HB_LED_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(HB_LED_PORT, &gpio);

    /* 3. El timer: cada cuanto debe avisar */
    hb_period_ms = toggle_ms;
    htim_hb.Instance               = HB_TIM;
    htim_hb.Init.Prescaler         = (hb_timer_clock_hz() / HB_TICK_HZ) - 1;
    htim_hb.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim_hb.Init.Period            = (toggle_ms * (HB_TICK_HZ / 1000)) - 1;
    htim_hb.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim_hb.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim_hb) != HAL_OK) {
        Error_Handler();
    }

    /* 4. Primero dejamos pasar la interrupcion en el NVIC y despues arrancamos el timer */
    HAL_NVIC_SetPriority(TIM2_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
    if (HAL_TIM_Base_Start_IT(&htim_hb) != HAL_OK) {
        Error_Handler();
    }
}

bool heartbeat_set_period(uint32_t toggle_ms)
{
    if ((toggle_ms < HEARTBEAT_MIN_MS) || (toggle_ms > HEARTBEAT_MAX_MS)) {
        return false;                  /* muy rapido o muy lento no se notaria: lo rechazamos */
    }
    hb_period_ms = toggle_ms;
    __HAL_TIM_SET_AUTORELOAD(&htim_hb, (toggle_ms * (HB_TICK_HZ / 1000)) - 1);
    return true;
}

uint32_t heartbeat_get_period(void)
{
    return hb_period_ms;
}

/* ---- La interrupcion y el aviso del HAL: reemplazamos sus funciones debiles ---- */
void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim_hb);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == HB_TIM) {
        HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN);
    }
}