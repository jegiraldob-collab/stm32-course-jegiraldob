/* Core/common/commands.h — aqui se decide que hace cada comando */
#ifndef COMMANDS_H
#define COMMANDS_H

#include <stdbool.h>
#include <stddef.h>
#include "cmd_parser.h"

/* Hace lo que pide cmd y deja en reply lo que hay que contestar */
void commands_execute(const cmd_t *cmd, char *reply, size_t reply_size);

/* Si hay una lista (help o dump) saliendo, deja en text la siguiente linea y devuelve true */
bool commands_NextLine(char *text, size_t size);

/* true mientras queden lineas por salir: sirve para no mostrar el prompt antes de tiempo */
bool commands_StreamActive(void);

#endif