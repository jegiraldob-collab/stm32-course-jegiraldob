/*Core/common/mco.h saca un reloj interno para el pin PA8 (MCO1)*/
/* Autor: Jeronimo Giraldo Betancur */
#ifndef MCO_H
#define MCO_H

#include <stdbool.h>
#include <stdint.h>

typedef enum{
    MCO_SRC_HSI,
    MCO_SRC_LSE,
    MCO_SRC_PLL
}   mco_source_t;

void mco_init(void);
bool mco_setsource(mco_source_t source); /*false si pedimos el LSE y no arranco*/ 
bool mco_setdivider(uint32_t divider);  /*false si no est entre 1 y 5*/


#endif 
