/* Core/common/accel.c — acelerometro ADXL345 por SPI1, con FIFO e interrupcion */
#include <stdbool.h>
#include "stm32f4xx_hal.h"
#include "accel.h"
#include "system.h"

#define ACCEL_CS_PORT          GPIOA
#define ACCEL_CS_PIN           GPIO_PIN_4
#define ACCEL_INT_PORT         GPIOB
#define ACCEL_INT_PIN          GPIO_PIN_0

#define ACCEL_REG_DEVID        0x00     /* registro que guarda el ID */
#define ACCEL_REG_BW_RATE      0x2C
#define ACCEL_REG_POWER_CTL    0x2D
#define ACCEL_REG_INT_ENABLE   0x2E     /* que avisos estan encendidos */
#define ACCEL_REG_INT_MAP      0x2F     /* por que pin sale cada aviso */
#define ACCEL_REG_DATA_FORMAT  0x31
#define ACCEL_REG_DATAX0       0x32
#define ACCEL_REG_FIFO_CTL     0x38     /* control de la FIFO */

#define ACCEL_READ             0x80     /* bit 7 en 1: quiero leer */
#define ACCEL_MULTI            0x40     /* bit 6 en 1: varios bytes seguidos */
#define SPI_TIMEOUT_MS         10
#define FIFO_WATERMARK         16       /* las muestras que pedimos en FIFO_CTL */
#define MAX_ROUNDS             4        /* tope para no quedarnos en la interrupcion */

static SPI_HandleTypeDef hspi1;
static volatile uint32_t sample_count = 0;
static volatile accel_data_t latest = {0};

static void accel_WriteReg(uint8_t reg, uint8_t value);
static bool accel_ReadXYZ(accel_data_t *data);

void accel_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. Relojes de los pines (GPIOA) y del SPI1 */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_SPI1_CLK_ENABLE();

    /* 2. CS en alto (sensor sin seleccionar) antes de volverlo salida */
    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_SET);
    gpio.Pin   = ACCEL_CS_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ACCEL_CS_PORT, &gpio);

    /* 3. PA5 = SCK, PA6 = MISO, PA7 = MOSI, entregados al SPI1 (AF5) */
    gpio.Pin       = GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Alternate = GPIO_AF5_SPI1;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* 4. SPI1 como maestro, en el modo que pide el ADXL345: CPOL = 1, CPHA = 1 */
    hspi1.Instance               = SPI1;
    hspi1.Init.Mode              = SPI_MODE_MASTER;
    hspi1.Init.Direction         = SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize          = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity       = SPI_POLARITY_HIGH;          /* CPOL = 1 */
    hspi1.Init.CLKPhase          = SPI_PHASE_2EDGE;            /* CPHA = 1 */
    hspi1.Init.NSS               = SPI_NSS_SOFT;               /* el CS lo manejamos nosotros */
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;   /* 100 MHz / 32 = 3.125 MHz */
    hspi1.Init.FirstBit          = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode            = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    if (HAL_SPI_Init(&hspi1) != HAL_OK) {
        Error_Handler();
    }
    __HAL_SPI_ENABLE(&hspi1);    /* deja el reloj en alto desde ya, antes del primer CS */

    /* 5. Configuramos el sensor, todavia en reposo */
    accel_WriteReg(ACCEL_REG_POWER_CTL, 0x00);      /* en reposo mientras se configura */
    accel_WriteReg(ACCEL_REG_BW_RATE, 0x0F);        /* 3200 muestras por segundo */
    accel_WriteReg(ACCEL_REG_DATA_FORMAT, 0x0B);    /* resolucion completa, +-16 g, SPI de 4 hilos */
    accel_WriteReg(ACCEL_REG_INT_MAP, 0x00);        /* Watermark sale por INT1 */
    accel_WriteReg(ACCEL_REG_INT_ENABLE, 0x02);     /* encender el aviso de Watermark */
}

void accel_Start(void)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. PB0 interrumpe cuando INT1 sube */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin  = ACCEL_INT_PIN;
    gpio.Mode = GPIO_MODE_IT_RISING;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(ACCEL_INT_PORT, &gpio);
    HAL_NVIC_SetPriority(EXTI0_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);

    /* 2. Vaciamos la FIFO para que INT1 arranque en bajo, y a medir */
    accel_WriteReg(ACCEL_REG_FIFO_CTL, 0x00);       /* FIFO apagada: se vacia */
    accel_WriteReg(ACCEL_REG_FIFO_CTL, 0x90);       /* Stream, aviso a las 16 muestras */
    accel_WriteReg(ACCEL_REG_POWER_CTL, 0x08);      /* a medir */
}

uint8_t accel_ReadId(void)
{
    uint8_t tx[2] = { ACCEL_REG_DEVID | ACCEL_READ, 0x00 };
    uint8_t rx[2] = { 0, 0 };
    HAL_StatusTypeDef status;

    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_RESET);    /* le hablo al sensor */
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2, SPI_TIMEOUT_MS);
    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_SET);      /* lo suelto */

    return (status == HAL_OK) ? rx[1] : 0;    /* el dato llega en el segundo byte */
}

uint32_t accel_GetCount(void)
{
    return sample_count;
}

void accel_GetLatest(accel_data_t *data)
{
    HAL_NVIC_DisableIRQ(EXTI0_IRQn);    /* que no cambie mientras la copiamos */
    data->x = latest.x;
    data->y = latest.y;
    data->z = latest.z;
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

/* ---- Interrupcion de INT1 ---- */

void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(ACCEL_INT_PIN);    /* borra la bandera y llama al callback */
}

/* Hay al menos 16 muestras: las sacamos todas para que INT1 vuelva a bajar */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    accel_data_t data;
    int rounds = 0;
    int i;

    if (pin != ACCEL_INT_PIN) {
        return;
    }
    do {
        for (i = 0; i < FIFO_WATERMARK; i++) {
            if (accel_ReadXYZ(&data)) {
                latest.x = data.x;
                latest.y = data.y;
                latest.z = data.z;
                sample_count++;
            }
        }
        rounds++;
    } while ((HAL_GPIO_ReadPin(ACCEL_INT_PORT, ACCEL_INT_PIN) == GPIO_PIN_SET) &&
             (rounds < MAX_ROUNDS));
}

/* ---- Funciones privadas ---- */

/* Lee una muestra: 1 byte para pedir y 6 de datos */
static bool accel_ReadXYZ(accel_data_t *data)
{
    uint8_t tx[7] = { ACCEL_REG_DATAX0 | ACCEL_READ | ACCEL_MULTI };
    uint8_t rx[7] = { 0 };
    HAL_StatusTypeDef status;

    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_RESET);
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, 7, SPI_TIMEOUT_MS);
    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_SET);

    if (status != HAL_OK) {
        return false;
    }
    /* cada eje llega en dos bytes: primero el bajo y despues el alto */
    data->x = (int16_t)((rx[2] << 8) | rx[1]);
    data->y = (int16_t)((rx[4] << 8) | rx[3]);
    data->z = (int16_t)((rx[6] << 8) | rx[5]);
    return true;
}

/* Escribe un registro: primero la direccion, despues el valor */
static void accel_WriteReg(uint8_t reg, uint8_t value)
{
    uint8_t tx[2] = { reg, value };

    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_RESET);
    if (HAL_SPI_Transmit(&hspi1, tx, 2, SPI_TIMEOUT_MS) != HAL_OK) {
        Error_Handler();
    }
    HAL_GPIO_WritePin(ACCEL_CS_PORT, ACCEL_CS_PIN, GPIO_PIN_SET);
}