#include "usb_cmd.h"
#include "usbd_cdc_if.h"
#include <string.h>
#include <stdio.h>

// Inicializa los índices y banderas del parser USB
void USB_Cmd_Init(USB_Cmd_Handle_t *husb) {
    memset(husb->buffer, 0, USB_RX_BUFFER_SIZE);
    husb->indice = 0;
    husb->comando_listo = 0;
}

// Envía una cadena ASCII por el puerto serie virtual USB sin bloquear el sistema
void USB_Cmd_EnviarRespuesta(const char *texto) {
    uint16_t len = strlen(texto);
    uint32_t inicio = HAL_GetTick();

    // Si el endpoint USB está ocupado enviando el paquete anterior, espera máximo 10 ms
    while (CDC_Transmit_FS((uint8_t*)texto, len) == USBD_BUSY) {
        if (HAL_GetTick() - inicio > 10) {
            break;
        }
    }
}

// Se llama desde la interrupción USB (CDC_Receive_FS) cada vez que llegan datos
void USB_Cmd_RecibirBytes(USB_Cmd_Handle_t *husb, uint8_t *buf, uint32_t len) {
    // Si hay un comando anterior pendiente por procesar en el main, ignoramos ráfagas extras
    if (husb->comando_listo) return;

    for (uint32_t i = 0; i < len; i++) {
        char c = (char)buf[i];

        // Ignoramos el retorno de carro (\r) para compatibilidad con cualquier terminal
        if (c == '\r') continue;

        // El salto de línea (\n) marca el fin del comando según el protocolo
        if (c == '\n') {
            if (husb->indice > 0) {
                husb->buffer[husb->indice] = '\0'; // Cierra la cadena C
                husb->comando_listo = 1;           // Levanta la bandera para el while(1)
            }
            break;
        }

        // Guarda el carácter si hay espacio en el buffer
        if (husb->indice < (USB_RX_BUFFER_SIZE - 1)) {
            husb->buffer[husb->indice++] = c;
        } else {
            // Desbordamiento de buffer: reinicia para evitar bloqueos
            husb->indice = 0;
        }
    }
}

// Evalúa el comando recibido en el bucle principal (while)
void USB_Cmd_Procesar(USB_Cmd_Handle_t *husb) {
    if (!husb->comando_listo) return;

    char *cmd = husb->buffer;

    // 1. Comando PING -> Respuesta obligatoria OK PONG
    if (strcmp(cmd, "PING") == 0) {
        USB_Cmd_EnviarRespuesta("OK PONG\n");
    }
    // (Aquí iremos conectando OUT, PWM, I2C, PCF y ADC en las siguientes fases)
    else {
        char err_msg[64];
        snprintf(err_msg, sizeof(err_msg), "ERR Comando invalido: %s\n", cmd);
        USB_Cmd_EnviarRespuesta(err_msg);
    }

    // Limpia el buffer y baja la bandera para recibir el siguiente comando
    husb->indice = 0;
    husb->comando_listo = 0;
}
