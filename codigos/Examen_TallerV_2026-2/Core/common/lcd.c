/*Core/common/lcd.h pantalla lcd con 20 columnas 4 filas con adaptador I2C PCF8574*/
/* Autor: Jeronimo Giraldo Betancur */

#include "lcd.h"
#include "i2c_bus.h"

#define LCD_BIT_RS         0x01U    /* 0 = comando, 1 = letra */
#define LCD_BIT_EN         0x04U    /* pulso de ya puedes leer */
#define LCD_BIT_LIGHT      0x08U    /* luz de fondo encendida */

#define LCD_CMD_CLEAR      0x01U
#define LCD_CMD_ENTRY      0x06U    /* el cursor avanza hacia la derecha */
#define LCD_CMD_DISPLAY_ON 0x0FU    /* pantalla, cursor y parpadeo encendidos */
#define LCD_CMD_FUNCTION   0x28U    /* 4 bits, 2 lineas letra 5x8 */

static HAL_StatusTypeDef lcd_SendNibble(uint8_t nibble);
static HAL_StatusTypeDef lcd_SendByte(uint8_t value, uint8_t rs_bit);

/* Secuencia de inicio del HD44780 para el modo de 4 bits */
HAL_StatusTypeDef lcd_Init(void)
{
        HAL_StatusTypeDef status;

        HAL_Delay(50);                       /* la pantalla necesita unos 40 ms despues de recibir energia */

        /* tres veces 0x3 para que arranque, sin importar en que estado estaba */
        status = lcd_SendNibble(0x03U);
        if (status != HAL_OK) {
                return status;                   /* si el primer envio falla, no hay pantalla */
        }
        HAL_Delay(5);
        (void)lcd_SendNibble(0x03U);
        HAL_Delay(1);
        (void)lcd_SendNibble(0x03U);
        HAL_Delay(1);
        (void)lcd_SendNibble(0x02U);         /* modo de 4 bits */
        HAL_Delay(1);

        (void)lcd_SendByte(LCD_CMD_FUNCTION, 0U);
        (void)lcd_SendByte(LCD_CMD_DISPLAY_ON, 0U);
        (void)lcd_SendByte(LCD_CMD_CLEAR, 0U);
        HAL_Delay(2);                        /* borrar toda la pantalla tarda mas que los demas comandos */
        return lcd_SendByte(LCD_CMD_ENTRY, 0U);
}

/* Manda una mitad de 4 bits con el pulso en E. Solo se usa al arrancar */
static HAL_StatusTypeDef lcd_SendNibble(uint8_t nibble)
{
        uint8_t bytes[2];

        bytes[0] = (uint8_t)((nibble << 4) | LCD_BIT_LIGHT | LCD_BIT_EN);
        bytes[1] = (uint8_t)((nibble << 4) | LCD_BIT_LIGHT);
        return HAL_I2C_Master_Transmit(&hi2c2, LCD_ADDR, bytes, 2U, I2C_TIMEOUT_MS);
}

/* Manda un byte completo sea comando o letra en una sola transferencia de 4 bytes */
static HAL_StatusTypeDef lcd_SendByte(uint8_t value, uint8_t rs_bit)
{
        uint8_t bytes[4];
        uint8_t high = (uint8_t)(value & 0xF0U);
        uint8_t low  = (uint8_t)((value << 4) & 0xF0U);
        uint8_t flags = (uint8_t)(LCD_BIT_LIGHT | rs_bit);

        bytes[0] = (uint8_t)(high | flags | LCD_BIT_EN);
        bytes[1] = (uint8_t)(high | flags);
        bytes[2] = (uint8_t)(low  | flags | LCD_BIT_EN);
        bytes[3] = (uint8_t)(low  | flags);
        return HAL_I2C_Master_Transmit(&hi2c2, LCD_ADDR, bytes, 4U, I2C_TIMEOUT_MS);
}
/* Borra la pantalla y pone el cursor arriba a la izquierda */
HAL_StatusTypeDef lcd_Clear(void)
{
        HAL_StatusTypeDef status;

        status = lcd_SendByte(LCD_CMD_CLEAR, 0U);
        HAL_Delay(2);                        /* este comando es lento */
        return status;
}

/* Mueve el cursor las filas de una pantalla de 20x4 empiezan en 0x00, 0x40, 0x14 y 0x54 */
HAL_StatusTypeDef lcd_SetCursor(uint8_t row, uint8_t col)
{
        static const uint8_t row_start[LCD_ROWS] = {0x00U, 0x40U, 0x14U, 0x54U};

        if ((row >= LCD_ROWS) || (col >= LCD_COLUMNS)) {
                return HAL_ERROR;
        }
        return lcd_SendByte((uint8_t)(0x80U | (row_start[row] + col)), 0U);
}

/* Escribe el texto desde donde esta el cursor, hasta 20 letras como maximo */
HAL_StatusTypeDef lcd_Print(const char *text)
{
        HAL_StatusTypeDef status = HAL_OK;
        uint8_t i;

        for (i = 0U; (i < LCD_COLUMNS) && (text[i] != '\0') && (status == HAL_OK); i++) {
                status = lcd_SendByte((uint8_t)text[i], LCD_BIT_RS);
        }
        return status;
}