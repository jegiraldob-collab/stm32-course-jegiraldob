/* Core/common/app.c — dos bloques para recibir, envio con DMA y comandos */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "app.h"
#include "stm32f4xx_hal_cortex.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_dma.h"
#include "stm32f4xx_hal_gpio.h"
#include "stm32f4xx_hal_gpio_ex.h"
#include "stm32f4xx_hal_rcc.h"
#include "stm32f4xx_hal_uart.h"
#include "system.h"
#include "cmd_parser.h"
#include "commands.h"
#include "servo.h"
#include "mco.h"
#include "i2c_bus.h"
#include "lcd.h"
#include "display.h"
#include "accel.h"

#define RX_BLOCK_SIZE  32U       /* pequeño a proposito, para ver como se parten los textos largos */

typedef struct {
    uint8_t data[RX_BLOCK_SIZE];             /* aqui deja el DMA lo que llega */
    volatile uint16_t size;                  /* cuantos bytes llegaron; solo vale cuando ready es true */
    volatile bool ready;                     /* true: ahora le toca usarlo a app_loop() */
} rx_block_t;

static rx_block_t rx_block[2];                   /* los dos bloques: A (0) y B (1) */
static volatile uint8_t rx_dma_index = 0U;       /* cual esta llenando el DMA en este momento */
static volatile bool rx_paused = false;          /* los dos estaban ocupados y dejamos de recibir */
static volatile uint32_t rx_pause_count = 0U;

static UART_HandleTypeDef huart2;
static DMA_HandleTypeDef hdma_usart2_rx;         /* static: el HAL guarda su direccion y la usa despues */
static volatile uint32_t rx_error_count = 0U;
static volatile uint32_t rx_last_error = 0U;

static void uart2_init(void);
static void uart2_start_rx(void);
static void uart2_send_text(const char *text);

#define TX_BUF_SIZE    512U

static DMA_HandleTypeDef hdma_usart2_tx;         /* igual que el anterior, pero para enviar */
static uint8_t tx_fill[TX_BUF_SIZE];             /* aqui juntamos el texto que falta por enviar */
static uint16_t tx_fill_len = 0U;
static uint8_t tx_dma_buf[TX_BUF_SIZE];          /* de aqui lee el DMA mientras envia: no se toca */
static volatile bool tx_busy = false;            /* true mientras todavia se esta enviando */

static void uart2_send_bytes(const uint8_t *data, uint16_t length);
static void uart2_flush(void);
#define LINE_MAX_LEN   63U      /* maximo de letras de un comando, sin contar el cero del final */

static char line[LINE_MAX_LEN + 1U];
static uint16_t line_len = 0U;
static bool line_too_long = false;

static void line_add_byte(uint8_t new_byte);
static void line_execute(void);

/* Se ejecuta una sola vez al arrancar: prepara el USART2 con su DMA, el servo,
   el MCO, los dos buses I2C, el acelerometro y la pantalla, saluda y empieza a escuchar */
    void app_init(void)
{   
    uart2_init();
    servo_init();               /* la senal del servo arranca en 90 grados */
    mco_init();                 /* sale el reloj por PA8 */
    i2c2_Init();                /* prepara el bus I2C2*/
    i2c1_Init();                /* prepara el bus I2C1 del acelerometro */
    (void)accel_Init();         /* si no esta conectadofalla sin detener el programa */
    (void)lcd_Init();           /* enciende y prepara la pantalla */
   
    uart2_send_text("\r\nExamen Taller V - escribe help para ver los comandos.\r\n> ");
    uart2_start_rx();

}
/* Se repite siempre: usa el bloque que el DMA ya termino, lo devuelve
   y vuelve a escuchar si estabamos en pausa */
void app_loop(void)
{
    static uint8_t read_index = 0U;
    static uint32_t reported_errors = 0U;
    static uint32_t reported_pauses = 0U;
    static bool list_printing = false;
    char msg[64];

    /* 1. Si el siguiente bloque ya esta listo, lo usamos */
    if (rx_block[read_index].ready) {
        bool restart_aux;
         

         for (uint16_t i = 0U; i < rx_block[read_index].size; i++) {
            line_add_byte(rx_block[read_index].data[i]);
        }

        __disable_irq();                          /* ya lo usamos, se lo devolvemos al DMA */
        rx_block[read_index].ready = false;
        restart_aux = rx_paused;
        rx_paused = false;
        __enable_irq();                           /* volvemos a permitir las interrupciones */

        if (restart_aux) {
            rx_dma_index = read_index;            /* estabamos en pausa esperando justo este bloque */
            uart2_start_rx();
        }
        read_index = (uint8_t)(1U - read_index);  /* se turnan: A, B, A... */
    }

    /* 2. Contamos los errores o pausas que vieron las interrupciones */
    if (rx_error_count != reported_errors) {
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",
                       (unsigned long)rx_last_error);
        uart2_send_text(msg);
    }
    if (rx_pause_count != reported_pauses) {
        reported_pauses = rx_pause_count;
        uart2_send_text("\r\n[reception paused: both blocks busy, data lost]\r\n");
    }

    /* La ayuda y el dump salen de a una linea, solo cuando hay sitio en la fila de envio */
    if ((TX_BUF_SIZE - tx_fill_len) >= sizeof msg) {
        if (commands_NextLine(msg, sizeof msg)) {
            uart2_send_text(msg);
            list_printing = true;
        } else if (list_printing) {
            list_printing = false;
            uart2_send_text("> ");           /* ahora si, el prompt va despues de la lista */
        }
    }


     /* 3. Mandamos el texto que quedo esperando */
    uart2_flush();
    display_Update();           /* la pantalla muestra la hora y se actualiza sola */
    servo_Update();             /* el barrido del servo avanza un paso si ya toca */
    accel_Update();             /* reintenta la lectura si quedo pendiente */

}

/* ---- Lo que pasa dentro de las interrupciones ---- */

/* Interrupcion del USART2: silencio de la linea (IDLE), errores y fin de un envio */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);

}

/* Interrupcion del DMA que recibe: avisa cuando el bloque se llena o hay un error.
   Sin ella el HAL no se entera de que el DMA termino */

void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);

}
/* HAL_UART_Init() la llama antes de configurar el UART. Escribimos la nuestra
   porque la del HAL es debil (__weak). Aqui preparamos todo lo que rodea
   al USART2: relojes, pines, DMA y NVIC */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio ={0};

    if (huart->Instance != USART2){
        return;
    }

    /* 1. Relojes del USART2, de sus pines (GPIOA) y del DMA1 */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    /* 2. Pines: PA2 envia y PA3 recibe, los dos entregados al USART2 (AF7) */

    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3 ;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA,&gpio);

    /* 3. DMA para recibir: stream 5, canal 4 es el que atiende a USART2_RX */
    hdma_usart2_rx.Instance  = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_usart2_rx.Init.PeriphInc = DMA_PINC_DISABLE; /* siempre lee del mismo registro */
    hdma_usart2_rx.Init.MemInc = DMA_MINC_ENABLE; /* avanza en el bloque */
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode = DMA_NORMAL; /* cuando se llena, se detiene */
    hdma_usart2_rx.Init.Priority = DMA_PRIORITY_HIGH;
    hdma_usart2_rx.Init.FIFOMode =DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK){
        Error_Handler();
    }

    __HAL_LINKDMA(huart, hdmarx , hdma_usart2_rx); /* le decimos al UART cual es su DMA para recibir */
     /* 3b. DMA para enviar: stream 6, canal 4 es el que atiende a USART2_TX */
    hdma_usart2_tx.Instance                 = DMA1_Stream6;
    hdma_usart2_tx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_usart2_tx.Init.PeriphInc           = DMA_PINC_DISABLE;   /* siempre escribe en el mismo registro */
    hdma_usart2_tx.Init.MemInc              = DMA_MINC_ENABLE;    /* avanza en el bufer */
    hdma_usart2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_tx.Init.Mode                = DMA_NORMAL;
    hdma_usart2_tx.Init.Priority            = DMA_PRIORITY_LOW;
    hdma_usart2_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_tx) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(huart, hdmatx, hdma_usart2_tx);


    /* 4. NVIC: dejamos pasar las interrupciones de los dos DMA y del USART2 */

    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);


}
/* Interrupcion del DMA que envia (stream 6) */
void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_tx);
}

/* El HAL la llama cuando ya salio el ultimo byte. Escribimos la nuestra porque
   la suya es debil (__weak). Marcamos libre el envio para mandar lo siguiente */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        tx_busy = false;
    }
}

/* El HAL la llama cuando llego un bloque. Se lo entregamos a app_loop()
   y seguimos recibiendo en el otro, si esta libre */

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if ((huart->Instance == USART2) &&
        (HAL_UARTEx_GetRxEventType(huart) != HAL_UART_RXEVENT_HT)) {
        uint8_t filled_index = rx_dma_index;
        uint8_t other_index = (uint8_t)(1U - filled_index);

        rx_block[filled_index].size = Size;
        rx_block[filled_index].ready = true;     /* desde ya le toca a app_loop() */
        if (!rx_block[other_index].ready) {
            rx_dma_index = other_index;          /* el otro esta libre: seguimos ahi */
            uart2_start_rx();
        } else {
            rx_paused = true;                    /* no hay donde guardar: pausa, y app_loop() arranca despues */
            rx_pause_count++;
        }
    }
}

/* El HAL la llama cuando hay un error. Con DMA cualquier error detiene
   la recepcion, por eso lo anotamos y la arrancamos otra vez */


void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_last_error = HAL_UART_GetError(huart);
        rx_error_count++;
        if (huart->gState == HAL_UART_STATE_READY) {
            tx_busy = false;        /* si el error fue enviando, el envio tambien se acabo */
        }
         if (!rx_paused) {
            uart2_start_rx();       /* volvemos a escuchar, solo si no estabamos en pausa */
        }
    }
}

/* ---- Funciones privadas ---- */

/* Llena los datos del USART2 y llama a HAL_UART_Init(), que a su vez
   llama sola a HAL_UART_MspInit() para relojes, pines, DMA y NVIC */

static void uart2_init(void)
{
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200U;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }
}

/* Pone al DMA a recibir en el bloque actual hasta que haya silencio o se llene.
   El HAL tambien activa el aviso de mitad de bloque (HT) y lo apagamos */
static void uart2_start_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_block[rx_dma_index].data,
                                     RX_BLOCK_SIZE) == HAL_OK) {
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT);
    }
}

/* Anota el texto en la fila de espera y sigue de una, sin esperar.
   Si no cabe completo, no se guarda nada */
static void uart2_send_bytes(const uint8_t *data, uint16_t length)
{
    if (length > (TX_BUF_SIZE - tx_fill_len)) {
        return;
    }
    memcpy(&tx_fill[tx_fill_len], data, length);
    tx_fill_len = (uint16_t)(tx_fill_len + length);
}

/* Lo mismo, pero para un texto terminado en cero */
static void uart2_send_text(const char *text)
{
    uart2_send_bytes((const uint8_t *)text, (uint16_t)strlen(text));
}

/* Se llama al final de app_loop(). Si el DMA esta libre y hay texto esperando,
   lo copiamos a tx_dma_buf y lo mandamos; asi se puede seguir anotando */
static void uart2_flush(void)
{
    if ((!tx_busy) && (tx_fill_len > 0U)) {
        memcpy(tx_dma_buf, tx_fill, tx_fill_len);
        tx_busy = true;                      /* lo marcamos antes, por si el envio termina muy rapido */
        if (HAL_UART_Transmit_DMA(&huart2, tx_dma_buf, tx_fill_len) == HAL_OK) {
            tx_fill_len = 0U;
        } else {
            tx_busy = false;                 /* no arranco: lo intentamos en la proxima vuelta */
        }
    }
}



/* Agrega la letra que llego a la linea y la devuelve a la pantalla (eco).
   Con Enter (\r, \n o \r\n) la linea esta completa y se ejecuta */
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U;

    if ((new_byte == '\n') && (previous_byte == '\r')) {
        previous_byte = new_byte;
        return;                                 /* es la segunda parte de "\r\n": ya la atendimos */
    }
    previous_byte = new_byte;

    if ((new_byte == '\r') || (new_byte == '\n')) {    /* llego el Enter */
        uart2_send_text("\r\n");
        line_execute();
        if (!commands_StreamActive()) {
            uart2_send_text("> ");              /* si sale una lista, el prompt va al final */
        }
    } else if ((new_byte == 0x08U) || (new_byte == 0x7FU)) {    /* Backspace (BS o DEL) */
        if ((line_len > 0U) && (!line_too_long)) {
            line_len--;                        /* la ultima letra deja de estar en la linea */
            uart2_send_text("\b \b");          /* en pantalla: retrocede, borra con un espacio y retrocede */
        }
    } else if (line_len < LINE_MAX_LEN) {
        line[line_len] = (char)new_byte;
        line_len++;
        uart2_send_bytes(&new_byte, 1U);       /* eco: queda en la fila para enviar */
    } else {
        line_too_long = true;                  /* seguimos leyendo, pero esta linea ya no sirve */
    }
}

/* Cierra la linea como texto de C, la revisa y ejecuta el comando.
   Despues la vacia para la siguiente; si estaba vacia no hace nada */
static void line_execute(void)
{
    cmd_t cmd;
   char reply[300];

    if (line_too_long) {
        uart2_send_text("error: line too long\r\n");
    } else {
        line[line_len] = '\0';                 /* sin este cero C no sabe donde terminar la linea */
        if (cmd_parse(line, &cmd)) {           /* false si no escribieron nada */
            commands_execute(&cmd, reply, sizeof reply);
            uart2_send_text(reply);
            uart2_send_text("\r\n");
        }
    }
    line_len = 0U;
    line_too_long = false;
}