#ifndef CMD_PARSER_H
#define CMD_PARSER_H

#include <stdbool.h>
#include <stdint.h>

#define CMD_MAX_ARGS  4U 

typedef enum {
    CMD_HELP,
    CMD_BLINK,
    CMD_SERVO,
    CMD_MCOSRC,
    CMD_MCODIV,
    CMD_MCO,
    CMD_I2CSCAN,
    CMD_SETTIME,
    CMD_TIME,
    CMD_SETDATE,
    CMD_DATE,
    CMD_SWEEP,
    CMD_ACCELID,
    CMD_ACCEL,
    CMD_CAPTURE,
    CMD_DUMP,
    CMD_SCREEN,
    CMD_UNKNOWN
} cmd_id_t;

typedef struct {
    cmd_id_t    id;                     /* queda en CMD_UNKNOWN si no conocemos la palabra */
    const char *name;                   /* la primera palabra, tal como la escribieron */
    uint8_t     argc;                   /* cuantos argumentos llegaron despues del comando */
    const char *argv[CMD_MAX_ARGS];     /* los argumentos; cada uno termina en '\0' */
    bool        too_many_args;
} cmd_t;

/* Parte 'line' ahi mismo, cambiando los separadores por '\0'.
   Devuelve false si la linea esta vacia. */
bool cmd_parse(char *line, cmd_t *cmd);

#endif