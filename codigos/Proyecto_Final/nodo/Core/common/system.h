/* Core/common/system.h */
#ifndef SYSTEM_H
#define SYSTEM_H

void SystemClock_Config(void);
void Error_Handler(void);   /* si algo falla, apaga las interrupciones y se queda ahi para siempre */

#endif