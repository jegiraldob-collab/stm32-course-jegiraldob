/*Core/common/accel.c ADXL345 comunicacion I2C1*/
/* Autor: Jeronimo Giraldo Betancur */

#include "accel.h"
#include "i2c_bus.h"
#include <stdbool.h>

static uint8_t rx_bytes[6];                    /* aqui deja los datos la interrupcion del I2C */
static volatile accel_data_t last_data;        /* la ultima muestra completa */
static volatile uint32_t sample_count = 0;
static volatile uint32_t int_count = 0;       /* avisos de INT1 que llegaron */
static volatile uint32_t skipped_count = 0;   /* avisos que encontraron el I2C1 ocupado: muestras perdidas */

/* un arreglo por eje; int16_t porque el sensor entrega numeros con signo */
static int16_t x_buf[ACCEL_BUF_LEN];
static int16_t y_buf[ACCEL_BUF_LEN];
static int16_t z_buf[ACCEL_BUF_LEN];
static volatile uint16_t capture_count = 0;
static volatile bool capturing = false;
static uint32_t capture_start_ms = 0;
static volatile uint32_t capture_ms = 0;

static void accel_StartRead(void);
static void accel_IntPinInit(void);
static void accel_StoreSample(void);

/* Lee un registro: manda su numero y recibe su valor en una sola transferencia */
HAL_StatusTypeDef accel_ReadRegister(uint8_t reg_address, uint8_t *reg_value)
{
    return HAL_I2C_Mem_Read(&hi2c1, ACCEL_ADDR, reg_address, I2C_MEMADD_SIZE_8BIT,
                            reg_value, 1, I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef accel_WriteRegister(uint8_t reg_address, uint8_t reg_value)
{
    return HAL_I2C_Mem_Write(&hi2c1, ACCEL_ADDR, reg_address, I2C_MEMADD_SIZE_8BIT,
                             &reg_value, 1, I2C_TIMEOUT_MS);
}

/* Configura frecuencia y rango, despierta el sensor y activa su interrupcion */
HAL_StatusTypeDef accel_Init(void)
{
    HAL_StatusTypeDef status;

    accel_IntPinInit();

    status = accel_WriteRegister(ACCEL_REG_BW_RATE, ACCEL_RATE_800HZ);
    if (status != HAL_OK) {
        return status;
    }
    status = accel_WriteRegister(ACCEL_REG_DATA_FORMAT, ACCEL_FULL_RES_2G);
    if (status != HAL_OK) {
        return status;
    }
    status = accel_WriteRegister(ACCEL_REG_POWER_CTL, ACCEL_MEASURE);
    if (status != HAL_OK) {
        return status;
    }
    return accel_WriteRegister(ACCEL_REG_INT_ENABLE, ACCEL_INT_DATA_READY);
}

/* Copia la ultima muestra sin que una interrupcion la cambie a la mitad */
uint32_t accel_GetLast(accel_data_t *data)
{
    uint32_t count;

    __disable_irq();
    *data = last_data;
    count = sample_count;
    __enable_irq();
    return count;
}

/* Rescate: INT1 sigue en alto mientras no se lean los datos. Si una lectura
   fallo o el bus estaba ocupado, no habra otro flanco: aqui se vuelve a intentar */
void accel_Update(void)
{
    HAL_NVIC_DisableIRQ(EXTI9_5_IRQn);
    if (HAL_GPIO_ReadPin(ACCEL_INT_PORT, ACCEL_INT_PIN) == GPIO_PIN_SET) {
        accel_StartRead();
    }
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
}

/* Pide los 6 bytes por interrupcion: la funcion regresa sin esperar */
static void accel_StartRead(void)
{
    if (HAL_I2C_GetState(&hi2c1) == HAL_I2C_STATE_READY) {
        (void)HAL_I2C_Mem_Read_IT(&hi2c1, ACCEL_ADDR, ACCEL_REG_DATAX0,
                                  I2C_MEMADD_SIZE_8BIT, rx_bytes, sizeof rx_bytes);
    }
}

/* PB5 como entrada con interrupcion en flanco de subida, y las del I2C1 */
static void accel_IntPinInit(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin  = ACCEL_INT_PIN;
    gpio.Mode = GPIO_MODE_IT_RISING;
    gpio.Pull = GPIO_PULLDOWN;              /* sin sensor, el pin queda en 0 */
    HAL_GPIO_Init(ACCEL_INT_PORT, &gpio);

    HAL_NVIC_SetPriority(EXTI9_5_IRQn, 1, 0);
    HAL_NVIC_SetPriority(I2C1_EV_IRQn, 1, 0);
    HAL_NVIC_SetPriority(I2C1_ER_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
    HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
}

void EXTI9_5_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(ACCEL_INT_PIN);
}

void I2C1_EV_IRQHandler(void)
{
    HAL_I2C_EV_IRQHandler(&hi2c1);
}

void I2C1_ER_IRQHandler(void)
{
    HAL_I2C_ER_IRQHandler(&hi2c1);
}

/* El sensor aviso que hay dato nuevo */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == ACCEL_INT_PIN) {
        int_count++;
        if (HAL_I2C_GetState(&hi2c1) != HAL_I2C_STATE_READY) {
            skipped_count++;                   /* la lectura anterior no ha terminado */
        }
        accel_StartRead();
    }
}

/* Llegaron los 6 bytes: cada eje viene en dos, primero el bajo */
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C1) {
        last_data.x = (int16_t)((rx_bytes[1] << 8) | rx_bytes[0]);
        last_data.y = (int16_t)((rx_bytes[3] << 8) | rx_bytes[2]);
        last_data.z = (int16_t)((rx_bytes[5] << 8) | rx_bytes[4]);
        sample_count++;
        accel_StoreSample();
    }
}

/* Empieza una captura nueva: la interrupcion llena los arreglos */
void accel_CaptureStart(void)
{
    __disable_irq();
    capture_count = 0;
    capture_ms = 0;
    capturing = true;
    __enable_irq();
}

uint16_t accel_CaptureCount(void)
{
    return capture_count;
}

uint32_t accel_CaptureTimeMs(void)
{
    return capture_ms;
}

/* Entrega una muestra guardada (en cuentas del sensor) */
void accel_GetSample(uint16_t index, accel_data_t *data)
{
    if (index < ACCEL_BUF_LEN) {
        data->x = x_buf[index];
        data->y = y_buf[index];
        data->z = z_buf[index];
    }
}

/* Se llama desde la interrupcion con cada muestra nueva */
static void accel_StoreSample(void)
{
    if (!capturing) {
        return;
    }
    if (capture_count == 0) {
        capture_start_ms = HAL_GetTick();
    }
    x_buf[capture_count] = last_data.x;
    y_buf[capture_count] = last_data.y;
    z_buf[capture_count] = last_data.z;
    capture_count++;
    if (capture_count >= ACCEL_BUF_LEN) {
        capture_ms = HAL_GetTick() - capture_start_ms;
        capturing = false;                      /* arreglos llenos */
    }
}
/* Para comprobar que no se pierden muestras: avisos de INT1 y cuantos se saltaron */
void accel_GetStats(uint32_t *interrupts, uint32_t *skipped)
{
    __disable_irq();
    *interrupts = int_count;
    *skipped = skipped_count;
    __enable_irq();
}
