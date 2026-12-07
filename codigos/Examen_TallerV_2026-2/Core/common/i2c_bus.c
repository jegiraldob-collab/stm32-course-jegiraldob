/*Core/common/i2c_bus.c BUS I2C2: PB10=SCL, PB9=SDA tiny rtc y pantalla*/
/* Autor: Jeronimo Giraldo Betancur */
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_gpio.h"
#include "stm32f4xx_hal_gpio_ex.h"
#include "stm32f4xx_hal_i2c.h"
#include "system.h"
#include "stm32f4xx_hal_rcc.h"
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include "i2c_bus.h"

I2C_HandleTypeDef hi2c1;
I2C_HandleTypeDef hi2c2;

/* Si el STM32 se reinicio a mitad de una transferencia (o hubo un falso contacto),
   un dispositivo puede quedarse sujetando SDA. Se le dan 9 pulsos de reloj para que
   termine su byte y luego un STOP. Los pines son de GPIOB */
static void i2c_BusRecover(uint16_t scl_pin, uint16_t sda_pin)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOB, scl_pin | sda_pin, GPIO_PIN_SET);    /* en OD: soltar */
    gpio.Pin   = scl_pin | sda_pin;
    gpio.Mode  = GPIO_MODE_OUTPUT_OD;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &gpio);

    for (uint8_t i = 0; i < 9; i++) {                    /* 8 bits + la confirmacion */
        HAL_GPIO_WritePin(GPIOB, scl_pin, GPIO_PIN_RESET);
        HAL_Delay(1);
        HAL_GPIO_WritePin(GPIOB, scl_pin, GPIO_PIN_SET);
        HAL_Delay(1);
    }

    /* STOP: SDA sube mientras SCL esta en alto */
    HAL_GPIO_WritePin(GPIOB, scl_pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, sda_pin, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOB, scl_pin, GPIO_PIN_SET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOB, sda_pin, GPIO_PIN_SET);
    HAL_Delay(1);
}

/* Reinicia el I2C2 completo: lo apaga, libera el bus y lo vuelve a configurar */
void i2c2_Reset(void)
{
    (void)HAL_I2C_DeInit(&hi2c2);
    i2c2_Init();
}

void i2c2_Init(void){
    GPIO_InitTypeDef gpio = {0};
    i2c_BusRecover(GPIO_PIN_10, GPIO_PIN_9);  /* primero se libera el bus: PB10 = SCL, PB9 = SDA */
    /*los relojes de los pines: PB10 y PB9 estan en el GPIOB*/
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /*los pines del open drain y sin pull-up interno
    ya que son las resistencias que trae el modulo*/

    gpio.Pin    =   GPIO_PIN_10;
    gpio.Mode      = GPIO_MODE_AF_OD;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C2;         /* SCL */
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Pin       = GPIO_PIN_9;
    gpio.Alternate = GPIO_AF9_I2C2;         /* SDA en PB9 es otra funcion alterna */
    HAL_GPIO_Init(GPIOB, &gpio);

    /*Encendemos el reloj del periferico I2C2*/
    __HAL_RCC_I2C2_CLK_ENABLE();
    /*Usamos 100 KHz debido a que el chip DS1307 no recibe una frecuencia   */

        hi2c2.Instance  =  I2C2;
        hi2c2.Init.ClockSpeed = 100000;
        hi2c2.Init.DutyCycle =  I2C_DUTYCYCLE_2;
        hi2c2.Init.OwnAddress1 = 0;
        hi2c2.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
        hi2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
        hi2c2.Init.OwnAddress2 = 0;
        hi2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
        hi2c2.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
        if (HAL_I2C_Init(&hi2c2) != HAL_OK) {
                Error_Handler();
        }    


}

/*Pregunta una por una las direcciones y escribe text las que contestan, devuelve cuantas contestaron. */
uint8_t i2c2_ScanBus(char *text, size_t size)
{
            uint8_t scan_address;
            uint8_t  found = 0;
            size_t used = 0;
            int written;

            text[0] = '\0'; 
            for (scan_address = 0x08; scan_address <= 0x77; scan_address ++){
                /*el HAL le pide la direccion ya entregada un bit  la izquierda*/
                if(HAL_I2C_IsDeviceReady(&hi2c2,(uint16_t)(scan_address << 1),
                1, I2C_TIMEOUT_MS) == HAL_OK){
                    written = snprintf(&text[used], size - used, "%s0x%02X",
                                           (found == 0U) ? "" : " ", scan_address);
                        if ((written < 0) || ((size_t)written >= (size - used))){
                            break; /*No cabe mas texto*/
                        }
                        used += (size_t)written;
                        found ++;
                }
            }
            return found;



}


/*Para el acelerometro usaremos I2C1 PB6 para  SCL PB7 para SDA los dos iran en AF4 a 400 kHz*/
void i2c1_Init(void)
{
    GPIO_InitTypeDef gpio={0};
    i2c_BusRecover(GPIO_PIN_6, GPIO_PIN_7);   /* primero se libera el bus: PB6 = SCL, PB7 = SDA */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    
    gpio.Pin =  GPIO_PIN_6 | GPIO_PIN_7;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL; /*Las resistencias estan en el modulo*/
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);
    
    __HAL_RCC_I2C1_CLK_ENABLE();

    hi2c1.Instance  = I2C1;
    hi2c1.Init.ClockSpeed = 400000;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        Error_Handler();
    }

}