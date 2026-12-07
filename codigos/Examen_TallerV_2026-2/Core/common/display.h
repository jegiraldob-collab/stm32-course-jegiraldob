/*Core/common/display.h muestra lo que queremos en la pantalla*/
/* Autor: Jeronimo Giraldo Betancur */

#ifndef _DISPLAY_H_
#define _DISPLAY_H_

/* lo que se puede ver en la pantalla; se escoge con el comando screen */
typedef enum {
    DISPLAY_PAGE_ALL,       /* resumen de todo (la de arranque) */
    DISPLAY_PAGE_RTC,
    DISPLAY_PAGE_SERVO,
    DISPLAY_PAGE_ACCEL
} display_page_t;

void display_Update(void);
void display_SetPage(display_page_t page);
display_page_t display_GetPage(void);

#endif /* _DISPLAY_H_ */
