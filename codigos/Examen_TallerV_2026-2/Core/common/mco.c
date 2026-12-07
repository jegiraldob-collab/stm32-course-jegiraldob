    /*Core/common/mco.c  salida de reloj MCO1 en PA8*/
/* Autor: Jeronimo Giraldo Betancur */
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_rcc.h"
#include <stdint.h>
#include "mco.h"

static uint32_t mco_source = RCC_MCO1SOURCE_HSI; /*arrancamos HSI / 4 = 4MHz*/
static uint32_t mco_divider = RCC_MCODIV_4;
static bool lse_ready = false;

static void mco_Apply(void);
/*Prende el cristal LSE que esta apagado y activa su salida*/
void mco_init(void)
{
    RCC_OscInitTypeDef osc={0};

    osc.OscillatorType = RCC_OSCILLATORTYPE_LSE;
    osc.LSEState = RCC_LSE_ON;
    osc.PLL.PLLState = RCC_PLL_NONE; /*no se toca el PLL*/
    lse_ready =(HAL_RCC_OscConfig(&osc)==HAL_OK);
    
    mco_Apply();


}

bool mco_setsource(mco_source_t source)
{
        switch(source){
           case MCO_SRC_HSI:
                mco_source = RCC_MCO1SOURCE_HSI;
                break;
            case MCO_SRC_LSE:
                if(!lse_ready){
                    return false;
                }        
                mco_source = RCC_MCO1SOURCE_LSE;
                break;
            case MCO_SRC_PLL:
                mco_source =RCC_MCO1SOURCE_PLLCLK;
                break;
        default:
                return false;                    
        }
        mco_Apply();
        return true;
}

bool mco_setdivider(uint32_t divider)
{
    static const uint32_t table[5]={
        RCC_MCODIV_1, RCC_MCODIV_2, RCC_MCODIV_3, RCC_MCODIV_4, RCC_MCODIV_5
    };
    if ((divider < 1) || (divider > 5)){
        return false;
    }   
    mco_divider = table[divider - 1];
    mco_Apply();
    return true;
}

/*El HAL configura PA8 y escribe la fuente y el divisor en el registro RCC>CFGR*/
static void mco_Apply(void)
{
    HAL_RCC_MCOConfig(RCC_MCO1, mco_source   , mco_divider);
}