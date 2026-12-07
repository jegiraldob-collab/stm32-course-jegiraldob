/* Core/common/display.c: decide que se muestra en la pantalla LCD */
/* Autor: Jeronimo Giraldo Betancur */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "stm32f4xx_hal.h"
#include "display.h"
#include "lcd.h"
#include "rtc.h"
#include "servo.h"
#include "accel.h"
#include "i2c_bus.h"

#define DISPLAY_CHECK_MS  200     /* cada cuanto miramos si cambio el segundo */
#define DISPLAY_DATA_MS   1000    /* cada cuanto se refrescan servo y acelerometro */
#define DISPLAY_RETRY_MS  5000    /* minimo entre dos reinicios del bus */

static display_page_t current_page = DISPLAY_PAGE_ALL;
static bool redraw_all = true;        /* true al arrancar y al cambiar de pantalla */
static uint32_t last_check_ms = 0;
static uint32_t last_data_ms = 0;
static uint8_t shown_seconds = 99;    /* 99 no existe: asi la primera vez siempre se dibuja */
static uint8_t lcd_failures = 0;       /* escrituras seguidas que fallaron */
static uint32_t last_recover_ms = 0;

static void display_UpdateClock(uint8_t first_row);
static void display_ShowSummary(void);
static void display_ShowServo(void);
static void display_ShowAccel(void);
static const char *display_WeekDay(const rtc_date_t *date);
static uint32_t display_Sqrt(uint32_t value);
static void display_FormatMs2(char *text, size_t size, int16_t raw, bool two_decimals);
static void display_PrintRow(uint8_t row, const char *text);

void display_SetPage(display_page_t page)
{
    current_page = page;
    shown_seconds = 99;
    redraw_all = true;
}

display_page_t display_GetPage(void)
{
    return current_page;
}

/* Se llama en cada vuelta de app_loop(). Casi siempre sale de inmediato */
void display_Update(void)
{
    uint32_t now = HAL_GetTick();
    bool data_due;

    if ((!redraw_all) && ((now - last_check_ms) < DISPLAY_CHECK_MS)) {
        return;
    }
    last_check_ms = now;

    data_due = redraw_all || ((now - last_data_ms) >= DISPLAY_DATA_MS);
    if (data_due) {
        last_data_ms = now;
    }
    if (redraw_all) {
        (void)lcd_Clear();               /* que no queden restos de la pantalla anterior */
        redraw_all = false;
    }

    switch (current_page) {
    case DISPLAY_PAGE_RTC:
        if (data_due) {
            display_PrintRow(0, "     Reloj RTC");
        }
        display_UpdateClock(1);
        break;
    case DISPLAY_PAGE_SERVO:
        if (data_due) {
            display_ShowServo();
        }
        break;
    case DISPLAY_PAGE_ACCEL:
        if (data_due) {
            display_ShowAccel();
        }
        break;
    case DISPLAY_PAGE_ALL:
    default:
        display_UpdateClock(0);
        if (data_due) {
            display_ShowSummary();
        }
        break;
    }

    /* Tres escrituras seguidas fallaron: el bus se trabo o la pantalla perdio el hilo.
       Se reinicia el I2C2, se vuelve a preparar la pantalla y se dibuja todo de nuevo */
    if ((lcd_failures >= 3) && ((now - last_recover_ms) >= DISPLAY_RETRY_MS)) {
        last_recover_ms = now;
        lcd_failures = 0;
        i2c2_Reset();
        (void)lcd_Init();
        shown_seconds = 99;
        redraw_all = true;
    }
}

/* Hora y fecha del RTC en dos filas, solo cuando cambia el segundo */
static void display_UpdateClock(uint8_t first_row)
{
    rtc_time_t time;
    rtc_date_t date;
    char text[LCD_COLUMNS + 1];

    if (rtc_GetTime(&time) != HAL_OK) {
        display_PrintRow(first_row, "RTC sin respuesta");
        shown_seconds = 99;             /* cuando vuelva se dibuja de nuevo */
        return;
    }
    if (time.seconds == shown_seconds) {
        return;                         /* el segundo no ha cambiado */
    }
    shown_seconds = time.seconds;

    (void)snprintf(text, sizeof text, "Hora:  %02u:%02u:%02u",
                   (unsigned)time.hours, (unsigned)time.minutes, (unsigned)time.seconds);
    display_PrintRow(first_row, text);

    if (rtc_GetDate(&date) == HAL_OK) {
        (void)snprintf(text, sizeof text, "Fecha: %02u/%02u/20%02u",
                       (unsigned)date.day, (unsigned)date.month, (unsigned)date.year);
        display_PrintRow((uint8_t)(first_row + 1), text);
        if (current_page == DISPLAY_PAGE_RTC) {
            (void)snprintf(text, sizeof text, "Dia:   %s", display_WeekDay(&date));
            display_PrintRow(3, text);
        }
    }
}

/* Filas 3 y 4 del resumen: servo y acelerometro con un decimal */
static void display_ShowSummary(void)
{
    accel_data_t data;
    char text[40];
    char x[8];
    char y[8];
    char z[8];

    (void)snprintf(text, sizeof text, "Servo:  %lu deg", (unsigned long)servo_get_angle());
    display_PrintRow(2, text);

    if (accel_GetLast(&data) == 0) {
        display_PrintRow(3, "Acel: sin datos");
        return;
    }
    display_FormatMs2(x, sizeof x, data.x, false);
    display_FormatMs2(y, sizeof y, data.y, false);
    display_FormatMs2(z, sizeof z, data.z, false);
    (void)snprintf(text, sizeof text, "X%5s Y%5s Z%5s", x, y, z);    /* en m/s2 */
    display_PrintRow(3, text);
}

/* Pantalla del elemento de salida */
static void display_ShowServo(void)
{
    char text[32];

    display_PrintRow(0, "    Servomotor");
    (void)snprintf(text, sizeof text, "Angulo:  %lu deg", (unsigned long)servo_get_angle());
    display_PrintRow(1, text);
    (void)snprintf(text, sizeof text, "Barrido: %s", servo_IsSweeping() ? "on" : "off");
    display_PrintRow(2, text);
    (void)snprintf(text, sizeof text, "Pulso: %lu us 50Hz", (unsigned long)servo_get_pulse_us());
    display_PrintRow(3, text);
}

/* Pantalla del sensor: un eje por fila, en m/s2 con dos decimales */
static void display_ShowAccel(void)
{
    accel_data_t data;
    char text[32];
    char value[8];

    if (accel_GetLast(&data) == 0) {
        display_PrintRow(0, "Acel: sin datos");
        return;
    }
    display_PrintRow(0, "Acelerometro (m/s2)");
    display_FormatMs2(value, sizeof value, data.x, true);
    (void)snprintf(text, sizeof text, "X: %7s", value);
    display_PrintRow(1, text);
    display_FormatMs2(value, sizeof value, data.y, true);
    (void)snprintf(text, sizeof text, "Y: %7s", value);
    display_PrintRow(2, text);
    display_FormatMs2(value, sizeof value, data.z, true);
    {
        /* magnitud total: raiz de x2 + y2 + z2; en reposo debe dar cerca de 9.81 */
        int32_t x = data.x;
        int32_t y = data.y;
        int32_t z = data.z;
        char total[8];

        display_FormatMs2(total, sizeof total, (int16_t)display_Sqrt((uint32_t)(x * x + y * y + z * z)), true);
        (void)snprintf(text, sizeof text, "Z: %7s |a|%5s", value, total);
    }
    display_PrintRow(3, text);
}

/* Cuentas del sensor a m/s2 solo con enteros: 256 cuentas = 1 g = 9.81 m/s2,
   asi que cuentas * 981 / 256 da centesimas de m/s2 */
static void display_FormatMs2(char *text, size_t size, int16_t raw, bool two_decimals)
{
    int32_t hundredths = ((int32_t)raw * 981) / 256;
    const char *sign = (hundredths < 0) ? "-" : "";
    uint32_t value = (uint32_t)((hundredths < 0) ? -hundredths : hundredths);

    if (two_decimals) {
        (void)snprintf(text, size, "%s%lu.%02lu", sign,
                       (unsigned long)(value / 100), (unsigned long)(value % 100));
    } else {
        (void)snprintf(text, size, "%s%lu.%lu", sign,
                       (unsigned long)(value / 100), (unsigned long)((value % 100) / 10));
    }
}

/* Escribe una fila completa rellena con espacios hasta 20 letras */
static void display_PrintRow(uint8_t row, const char *text)
{
    char padded[LCD_COLUMNS + 1];

    (void)snprintf(padded, sizeof padded, "%-20.20s", text);
    HAL_StatusTypeDef status = lcd_SetCursor(row, 0);

    if (status == HAL_OK) {
        status = lcd_Print(padded);
    }
    lcd_failures = (status == HAL_OK) ? 0 : (uint8_t)(lcd_failures + 1);
}

/* Dia de la semana calculado a partir de la fecha (metodo de Sakamoto) */
static const char *display_WeekDay(const rtc_date_t *date)
{
    static const uint8_t offset[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    static const char names[7][10] = { "domingo", "lunes", "martes", "miercoles",
                                       "jueves", "viernes", "sabado" };
    uint32_t year = 2000U + date->year;

    if ((date->month < 1) || (date->month > 12)) {
        return "?";
    }
    if (date->month < 3) {
        year--;                          /* enero y febrero cuentan con el ano anterior */
    }
    return names[(year + year / 4 - year / 100 + year / 400 + offset[date->month - 1] + date->day) % 7];
}

/* Raiz cuadrada entera, bit por bit: siempre da como maximo 16 vueltas */
static uint32_t display_Sqrt(uint32_t value)
{
    uint32_t root = 0;

    for (uint32_t bit = 1UL << 15; bit != 0; bit >>= 1) {
        uint32_t attempt = root | bit;

        if (attempt * attempt <= value) {
            root = attempt;
        }
    }
    return root;
}
