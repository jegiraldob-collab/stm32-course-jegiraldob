/* Core/common/app.c — programa del nodo (Black Pill) */
#include "stm32f4xx_hal.h"
#include "app.h"
#include "accel.h"
#include "heartbeat.h"

volatile uint8_t  accel_id = 0;          /* globales para verlas con el ST-Link */
volatile int16_t  accel_x = 0;
volatile int16_t  accel_y = 0;
volatile int16_t  accel_z = 0;
volatile uint32_t samples_per_s = 0;     /* debe dar cerca de 3200 */

void app_init(void)
{
    accel_Init();
    accel_id = accel_ReadId();
    (void)heartbeat_set_period((accel_id == 0xE5) ? 1000 : 100);
    accel_Start();
}

void app_loop(void)
{
    static uint32_t last_ms = 0;
    static uint32_t last_count = 0;
    accel_data_t data;
    uint32_t count;

    if ((HAL_GetTick() - last_ms) >= 1000) {    /* una vez por segundo, sin frenar */
        last_ms = HAL_GetTick();
        count = accel_GetCount();
        samples_per_s = count - last_count;
        last_count = count;

        accel_GetLatest(&data);
        accel_x = data.x;
        accel_y = data.y;
        accel_z = data.z;
    }
}