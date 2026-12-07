#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "i2c_bus.h"
#include "rtc.h"
#include "cmd_parser.h"
#include "mco.h"
#include "stm32f4xx_hal.h"
#include "commands.h"
#include "heartbeat.h"
#include "servo.h"
#include "accel.h"
#include "display.h"


static void cmd_blink(const cmd_t *cmd, char *reply, size_t size);
static void cmd_mcosrc(const cmd_t *cmd, char *reply, size_t size);
static void cmd_mcodiv(const cmd_t *cmd, char *reply, size_t size);
static void cmd_mcoshow(char *reply, size_t size);
static void cmd_i2cscan(const cmd_t *cmd, char *reply, size_t size);
static bool parse_number(const char *text, long min, long max, long *value);
static void cmd_settime(const cmd_t *cmd, char *reply, size_t size);
static void cmd_time(const cmd_t *cmd, char *reply, size_t size);
static void cmd_setdate(const cmd_t *cmd, char *reply, size_t size);
static void cmd_date(const cmd_t *cmd, char *reply, size_t size);
static void cmd_sweep(const cmd_t *cmd, char *reply, size_t size);
static void cmd_accelid(char *reply, size_t size);
static void cmd_accel(char *reply, size_t size);
static void cmd_capture(char *reply, size_t size);
static void cmd_dump(char *reply, size_t size);
static void cmd_screen(const cmd_t *cmd, char *reply, size_t size);

static uint16_t dump_index = ACCEL_BUF_LEN;    /* ACCEL_BUF_LEN = no hay dump en curso */

/* La lista de ayuda: un comando por linea y una descripcion corta.
   Salen una por una desde app_loop(), igual que el dump, porque juntas no caben en reply */
static const char *const help_lines[] = {
    "help                    muestra esta lista",
    "blink [ms]              periodo del LED (50..5000 ms)",
    "servo [0..180]          mueve el servo o muestra su angulo",
    "sweep [on|off]          barrido del servo de 0 a 180",
    "mcosrc [hsi|lse|pll]    fuente del reloj en PA8 (MCO1)",
    "mcodiv [1..5]           divisor del MCO1",
    "mco                     fuente y frecuencia del MCO1",
    "settime <h> <m> <s>     pone la hora del RTC",
    "time                    muestra la hora del RTC",
    "setdate <d> <m> <a>     pone la fecha del RTC (ano 00..99)",
    "date                    muestra la fecha del RTC",
    "accel                   muestra x, y, z en mg",
    "capture                 guarda 512 muestras por eje",
    "dump                    imprime las muestras guardadas",
    "screen <pagina>         LCD: all, rtc, servo o accel",
    "i2cscan                 lista los dispositivos del I2C2",
    "accelid                 lee el id del ADXL345",
};
#define HELP_COUNT  (sizeof help_lines / sizeof help_lines[0])
static uint8_t help_index = HELP_COUNT;        /* HELP_COUNT = no hay lista en curso */
static void cmd_servo(const cmd_t *cmd, char *reply, size_t size);

/* Hace lo que pide el comando y deja en reply lo que hay que contestar.
   Con enum y switch llamamos cada funcion directamente, sin punteros */
void commands_execute(const cmd_t *cmd, char *reply, size_t size)
{
    if (cmd->too_many_args) {
        (void)snprintf(reply, size, "error: too many arguments");
        return;
    }
    switch (cmd->id) {
    case CMD_HELP:
        help_index = 0;                  /* las lineas salen despues, desde app_loop */
        (void)snprintf(reply, size, "commands:");
        break;
    case CMD_BLINK:
        cmd_blink(cmd, reply, size);
        break;
    case CMD_MCOSRC:
        cmd_mcosrc(cmd, reply, size);
        break;
    case CMD_MCODIV:
        cmd_mcodiv(cmd, reply, size);
        break;
    case CMD_MCO:
        cmd_mcoshow(reply, size);
        break;
    case CMD_I2CSCAN:
        cmd_i2cscan(cmd, reply, size);
        break;
     case CMD_SETTIME:
        cmd_settime(cmd, reply, size);
        break;
    case CMD_TIME:
        cmd_time(cmd, reply, size);
        break;
     case CMD_SETDATE:
        cmd_setdate(cmd, reply, size);
        break;
    case CMD_DATE:
        cmd_date(cmd, reply, size);
        break;
    case CMD_SWEEP:
        cmd_sweep(cmd, reply, size);
        break;
    case CMD_ACCELID:
        cmd_accelid(reply, size);
        break; 
    case CMD_ACCEL:
        cmd_accel(reply, size);
        break;
     case CMD_CAPTURE:
        cmd_capture(reply, size);
        break;
    case CMD_SCREEN:
        cmd_screen(cmd, reply, size);
        break;
    case CMD_DUMP:
        cmd_dump(reply, size);
        break;               
    case CMD_SERVO:
        cmd_servo(cmd, reply, size);
        break;
    case CMD_UNKNOWN:
    default:
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name);
        break;
    }
}



/*servo <grados> revisa que sea un numero de 0 a 180
   y mueve el servo a ese angulo.
   Si solo se escribe servo entrega el angulo actual */
static void cmd_servo(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL;
    long degrees;

    if (cmd->argc == 0) {
        (void)snprintf(reply, size, "servo %lu deg", (unsigned long)servo_get_angle());
        return;
    }

    if (cmd->argc != 1) {
        (void)snprintf(reply, size, "usage: servo <0..180>");
        return;
    }
    degrees = strtol(cmd->argv[0], &end, 10);
    servo_SetSweep(false);               /* una orden manual apaga el barrido */
    if ((end == cmd->argv[0]) || (*end != '\0')) {
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((degrees < 0L) || (degrees > 180L)) {
        (void)snprintf(reply, size, "error: servo accepts 0 to 180 degrees");
    } else if (!servo_set_angle((uint32_t)degrees)) {
        (void)snprintf(reply, size, "error: servo is not started in this application");
    } else {
        (void)snprintf(reply, size, "ok: servo %ld deg", degrees);
    }
}

/* "mco": dice que reloj sale por PA8, entre cuanto se divide y la frecuencia que resulta.
   mcosrc y mcodiv sin argumentos dan la misma respuesta */
static void cmd_mcoshow(char *reply, size_t size)
{
    static const char names[3][4] = { "hsi", "lse", "pll" };    /* mismo orden que mco_source_t */

    (void)snprintf(reply, size, "mco: source %s, divider %lu, %lu Hz on PA8", names[mco_getsource()],
                   (unsigned long)mco_getdivider(), (unsigned long)mco_getfrequency());
}

/*mcosrc hsi|lse|pll se escoge un reloj que salga por PA8*/
static void cmd_mcosrc(const cmd_t *cmd, char *reply, size_t size)
{
    mco_source_t source;

    if (cmd->argc == 0U) {
        cmd_mcoshow(reply, size);
        return;
    }
    if (cmd->argc != 1){
        (void)snprintf(reply, size, "usage: mcosrc [hsi|lse|pll]");
        return;
    }
    if(strcmp(cmd->argv[0],"hsi") == 0){
        source = MCO_SRC_HSI;
    } else if (strcmp(cmd -> argv[0],"lse") == 0){
        source = MCO_SRC_LSE;
    } else if (strcmp(cmd->argv[0],"pll") == 0){
        source = MCO_SRC_PLL;
    } else {
        (void)snprintf(reply,size,"error: '%s' is not hsi, lse or pll",cmd->argv[0]);
        return;
    }
    if (mco_setsource(source)){
            (void)snprintf(reply,size,"ok: mco source %s",cmd->argv[0]);
    }   else {
            (void)snprintf(reply,size,"error: lse did not start");
    }
}

/* "mcodiv <1..5>": divide el reloj que sale por PA8 */
static void cmd_mcodiv(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL;
    long divider;

    if (cmd->argc == 0U) {
        cmd_mcoshow(reply, size);
        return;
    }
    if (cmd->argc != 1U) {
        (void)snprintf(reply, size, "usage: mcodiv [1..5]");
        return;
    }
    divider = strtol(cmd->argv[0], &end, 10);
    if ((end == cmd->argv[0]) || (*end != '\0')) {
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((divider < 1L) || (divider > 5L) || !mco_setdivider((uint32_t)divider)) {
        (void)snprintf(reply, size, "error: mcodiv accepts 1 to 5");
    } else {
        (void)snprintf(reply, size, "ok: mco divider %ld", divider);
    }
}

/*i2scan dice las direcciones que contestan al bus I2C2*/
static void cmd_i2cscan(const cmd_t *cmd,char *reply, size_t size)
    {
        char found_text[64];
        uint8_t found;

        (void)cmd;
        found = i2c2_ScanBus(found_text, sizeof found_text);
        if (found == 0) {
            i2c2_Reset();                    /* tal vez el bus estaba trabado: se reinicia y se prueba otra vez */
            found = i2c2_ScanBus(found_text, sizeof found_text);
        }
        if (found == 0) {
            (void)snprintf(reply,size, "i2c scan: no device found");
        } else {
            (void)snprintf(reply,size,"i2c scan: %u device(s): %s",
            (unsigned)found, found_text);
        }
    }


/*Convierte un numero en texto y revisa que este entre Min y Max
el numero sale por el puntero y si no sirv devuelve un false*/

static bool parse_number(const char *text, long min, long max, long *value)
{
    char *end = NULL;

    *value = strtol(text, &end, 10);
    if ((end == text) || (*end != '\0')) {
        return false;
    }
    return (*value >= min) && (*value <= max);
}

/*settime escribe la hora con segundos minutos y hora y arranca el reloj */
static void cmd_settime(const cmd_t *cmd, char *reply, size_t size)
{
    long hours;
    long minutes;
    long seconds;
    rtc_time_t time;

    if (cmd->argc != 3) {
        (void)snprintf(reply, size, "usage: settime <h> <m> <s>");
        return;
    }
    if (!parse_number(cmd->argv[0], 0L, 23L, &hours) ||
        !parse_number(cmd->argv[1], 0L, 59L, &minutes) ||
        !parse_number(cmd->argv[2], 0L, 59L, &seconds)) {
        (void)snprintf(reply, size, "error: h 0-23, m 0-59, s 0-59");
        return;
    }
    time.hours   = (uint8_t)hours;
    time.minutes = (uint8_t)minutes;
    time.seconds = (uint8_t)seconds;
    if (rtc_SetTime(&time) != HAL_OK) {
        (void)snprintf(reply, size, "error: rtc does not answer");
    } else {
        (void)snprintf(reply, size, "ok: time %02ld:%02ld:%02ld", hours, minutes, seconds);
    }
}

/*time muestra la hora actual */
static void cmd_time(const cmd_t *cmd, char *reply, size_t size)
{
    rtc_time_t time;

    (void)cmd;                           
    if (rtc_GetTime(&time) != HAL_OK) {
        (void)snprintf(reply, size, "error: rtc does not answer");
    } else {
        (void)snprintf(reply, size, "time %02u:%02u:%02u",
                       (unsigned)time.hours, (unsigned)time.minutes, (unsigned)time.seconds);
    }
}

/*setdate escribe la fecha el año va de 0 a 99; 26 es 2026*/

static void cmd_setdate(const cmd_t *cmd, char *reply, size_t size)
{
    long day;
    long month;
    long year;
    rtc_date_t date;

    if (cmd->argc != 3U) {
        (void)snprintf(reply, size, "usage: setdate <d> <m> <a>");
        return;
    }
    if (!parse_number(cmd->argv[0], 1L, 31L, &day) ||
        !parse_number(cmd->argv[1], 1L, 12L, &month) ||
        !parse_number(cmd->argv[2], 0L, 99L, &year)) {
        (void)snprintf(reply, size, "error: d 1-31, m 1-12, a 0-99");
        return;
    }
    if (day > (long)rtc_DaysInMonth((uint8_t)month, (uint8_t)year)) {
        (void)snprintf(reply, size, "error: that month does not have %ld days", day);
        return;
    }
    date.day   = (uint8_t)day;
    date.month = (uint8_t)month;
    date.year  = (uint8_t)year;
    if (rtc_SetDate(&date) != HAL_OK) {
        (void)snprintf(reply, size, "error: rtc does not answer");
    } else {
        (void)snprintf(reply, size, "ok: date %02ld/%02ld/20%02ld", day, month, year);
    }
}

/*date muestra la fecha actual*/

static void cmd_date(const cmd_t *cmd, char *reply, size_t size)
{
    rtc_date_t date;

    (void)cmd;                           /* este comando no usa argumentos */
    if (rtc_GetDate(&date) != HAL_OK) {
        (void)snprintf(reply, size, "error: rtc does not answer");
    } else {
        (void)snprintf(reply, size, "date %02u/%02u/20%02u",
                       (unsigned)date.day, (unsigned)date.month, (unsigned)date.year);
    }
}

/* "sweep <on|off>": enciende o apaga el barrido del servo.
   Si solo se escribe sweep, dice como esta */
static void cmd_sweep(const cmd_t *cmd, char *reply, size_t size)
{
    if (cmd->argc == 0U) {
        (void)snprintf(reply, size, "sweep %s", servo_IsSweeping() ? "on" : "off");
        return;
    }
    if (cmd->argc != 1U) {
        (void)snprintf(reply, size, "usage: sweep <on|off>");
        return;
    }
    if (strcmp(cmd->argv[0], "on") == 0) {
        servo_SetSweep(true);
        (void)snprintf(reply, size, "ok: sweep on");
    } else if (strcmp(cmd->argv[0], "off") == 0) {
        servo_SetSweep(false);
        (void)snprintf(reply, size, "ok: sweep off");
    } else {
        (void)snprintf(reply, size, "usage: sweep <on|off>");
    }
}

/* "accelid": lee la identificacion del acelerometro para saber si contesta */
static void cmd_accelid(char *reply, size_t size)
{
    uint8_t id = 0;

    if (accel_ReadRegister(ACCEL_REG_DEVID, &id) != HAL_OK) {
        (void)snprintf(reply, size, "error: accelerometer does not answer");
    } else if (id != ACCEL_DEVID) {
        (void)snprintf(reply, size, "error: unexpected id 0x%02X", id);
    } else {
        (void)snprintf(reply, size, "ok: ADXL345 id 0x%02X", id);
    }
}
/* "accel": muestra los tres ejes en mg (milesimas de g) */
static void cmd_accel(char *reply, size_t size)
{
    accel_data_t data;
    uint32_t count = accel_GetLast(&data);
    uint32_t interrupts;
    uint32_t skipped;

    if (count == 0) {
        (void)snprintf(reply, size, "error: no samples from accelerometer");
        return;
    }
    accel_GetStats(&interrupts, &skipped);
    /* en resolucion completa son 256 cuentas por g */
    (void)snprintf(reply, size, "accel x=%ld y=%ld z=%ld mg, n=%lu, int=%lu, skipped=%lu",
                   ((long)data.x * 1000) / 256,
                   ((long)data.y * 1000) / 256,
                   ((long)data.z * 1000) / 256, (unsigned long)count,
                   (unsigned long)interrupts, (unsigned long)skipped);
}

/* "capture": guarda las proximas 512 muestras de cada eje */
static void cmd_capture(char *reply, size_t size)
{
    if (commands_StreamActive()) {
        (void)snprintf(reply, size, "error: wait until the list is printed");
        return;
    }
    accel_CaptureStart();
    (void)snprintf(reply, size, "ok: capturing %d samples", ACCEL_BUF_LEN);
}

/* "dump": avisa y deja el dump listo; las lineas salen una por una desde app_loop */
static void cmd_dump(char *reply, size_t size)
{
    uint16_t count = accel_CaptureCount();
    uint32_t ms = accel_CaptureTimeMs();

    if ((count < ACCEL_BUF_LEN) || (ms == 0)) {
        (void)snprintf(reply, size, "error: capture not ready (%u of %d)", count, ACCEL_BUF_LEN);
        return;
    }
    dump_index = 0;
    /* 512 muestras son 511 intervalos */
    (void)snprintf(reply, size, "dump: %d samples in %lu ms (%lu Hz): i,x,y,z in mg",
                   ACCEL_BUF_LEN, (unsigned long)ms,
                   (unsigned long)(((ACCEL_BUF_LEN - 1) * 1000UL) / ms));
}

bool commands_StreamActive(void)
{
    return (help_index < HELP_COUNT) || (dump_index < ACCEL_BUF_LEN);
}

/* Entrega la siguiente linea de la ayuda o del dump; false si no hay ninguna en curso */
bool commands_NextLine(char *text, size_t size)
{
    accel_data_t data;

    if (help_index < HELP_COUNT) {
        (void)snprintf(text, size, "  %s\r\n", help_lines[help_index]);
        help_index++;
        return true;
    }
    if (dump_index >= ACCEL_BUF_LEN) {
        return false;                    /* no hay nada en curso */
    }
    accel_GetSample(dump_index, &data);
    (void)snprintf(text, size, "%u,%ld,%ld,%ld\r\n", dump_index,
                   ((long)data.x * 1000) / 256,
                   ((long)data.y * 1000) / 256,
                   ((long)data.z * 1000) / 256);
    dump_index++;
    return true;
}
/* "screen <all|rtc|servo|accel>": escoge que muestra la pantalla.
   Si solo se escribe screen, dice cual esta puesta */
static void cmd_screen(const cmd_t *cmd, char *reply, size_t size)
{
    /* mismo orden que display_page_t */
    static const char names[4][6] = { "all", "rtc", "servo", "accel" };

    if (cmd->argc == 0U) {
        (void)snprintf(reply, size, "screen %s", names[display_GetPage()]);
        return;
    }
    if (cmd->argc == 1U) {
        for (uint8_t i = 0; i < 4; i++) {
            if (strcmp(cmd->argv[0], names[i]) == 0) {
                display_SetPage((display_page_t)i);
                (void)snprintf(reply, size, "ok: screen %s", names[i]);
                return;
            }
        }
    }
    (void)snprintf(reply, size, "usage: screen <all|rtc|servo|accel>");
}

/* "blink <ms>": revisa que sea un numero dentro del rango permitido
   y cambia cada cuanto parpadea el latido.
   Si solo se escribe blink, dice cada cuantos ms cambia el LED */
static void cmd_blink(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL;
    long period_ms;

    if (cmd->argc == 0U) {
        (void)snprintf(reply, size, "blink %lu ms", (unsigned long)heartbeat_get_period());
        return;
    }
    if (cmd->argc != 1U) {
        (void)snprintf(reply, size, "usage: blink <ms>");
        return;
    }
    period_ms = strtol(cmd->argv[0], &end, 10);
    if ((end == cmd->argv[0]) || (*end != '\0')) {
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((period_ms < 0L) || !heartbeat_set_period((uint32_t)period_ms)) {
        (void)snprintf(reply, size, "error: blink accepts %u to %u ms",
                       HEARTBEAT_MIN_MS, HEARTBEAT_MAX_MS);
    } else {
        (void)snprintf(reply, size, "ok: blink %ld ms", period_ms);
    }
}
