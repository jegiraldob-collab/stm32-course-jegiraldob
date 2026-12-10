/*
* main.c
* Author: Jeronimo Giraldo betancur
*/

#include "stm32f4xx_hal.h"
#include "system.h"
#include "heartbeat.h"
#include "app.h"

int main(void)
{
                HAL_Init();
        SystemClock_Config();
        heartbeat_init(250);   /* el LED cambia cada 250 ms: asi sabemos que el programa sigue vivo */
        app_init();             /* prepara lo propio del nodo */

        while (1)
        {
                app_loop(); /* se repite siempre; lo que hace esta en app.c */
        }
}
