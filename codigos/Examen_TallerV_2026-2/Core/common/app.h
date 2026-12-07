#ifndef APP_H
#define APP_H

void app_init(void);   /* se llama una sola vez, cuando el reloj y el latido ya funcionan */
void app_loop(void);   /* se llama una y otra vez desde el while del main() */

#endif