#include <string.h>
#include "cmd_parser.h"

typedef struct {
    const char *name;
    cmd_id_t    id;
} cmd_entry_t;

static const cmd_entry_t cmd_table[] = {
    { "help",  CMD_HELP  },
    { "blink", CMD_BLINK },
    { "servo", CMD_SERVO },
    { "mcosrc", CMD_MCOSRC },
    { "mcodiv", CMD_MCODIV },
    { "mco",    CMD_MCO },
    { "i2cscan", CMD_I2CSCAN },
    { "settime", CMD_SETTIME },
    { "time",    CMD_TIME },
    { "setdate", CMD_SETDATE },
    { "date",    CMD_DATE },
    { "sweep",   CMD_SWEEP },
    { "accelid", CMD_ACCELID },
    { "accel",   CMD_ACCEL },
    { "capture", CMD_CAPTURE },
    { "dump",    CMD_DUMP },
    { "screen",  CMD_SCREEN },
    
};

#define CMD_TABLE_LEN  (sizeof cmd_table / sizeof cmd_table[0])

static bool is_separator(char c);

/* Parte la linea en palabras sin copiarla: donde hay un espacio ponemos un '\0'.
   La primera palabra es el comando y las demas son sus argumentos.
   Si la linea esta vacia devolvemos false */
bool cmd_parse(char *line, cmd_t *cmd)
{
    const char *words[CMD_MAX_ARGS + 1U];
    uint8_t word_count = 0U;
    char *cursor = line;

    cmd->too_many_args = false;

    /* 1. Partimos la linea: cada separador lo cambiamos por '\0' */
    while (*cursor != '\0') {
        if (is_separator(*cursor)) {
            *cursor = '\0';
            cursor++;
        } else if (word_count == (CMD_MAX_ARGS + 1U)) {
            cmd->too_many_args = true;
            break;
        } else {
            words[word_count] = cursor;
            word_count++;
            while ((*cursor != '\0') && !is_separator(*cursor)) {
                cursor++;
            }
        }
    }
    if (word_count == 0U) {
        return false;                          /* no escribieron nada */
    }

    /* 2. Buscamos si la primera palabra es un comando conocido */
    cmd->name = words[0];
    cmd->id = CMD_UNKNOWN;
    for (size_t i = 0U; i < CMD_TABLE_LEN; i++) {
        if (strcmp(words[0], cmd_table[i].name) == 0) {
            cmd->id = cmd_table[i].id;
            break;
        }
    }

    /* 3. Lo que sobra son los argumentos */
    cmd->argc = (uint8_t)(word_count - 1U);
    for (uint8_t i = 0U; i < cmd->argc; i++) {
        cmd->argv[i] = words[i + 1U];
    }
    return true;
}

/* Dice si una letra separa palabras: espacio, tabulacion o fin de linea */
static bool is_separator(char c)
{
    return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n');
}
