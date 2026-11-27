#include "usb_cmd.h"
#include "usbd_cdc_if.h"
#include "gpio_out.h"
#include "pwm_ctrl.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

void USB_Cmd_Init(USB_Cmd_Handle_t *husb) {
    memset(husb->buffer, 0, USB_RX_BUFFER_SIZE);
    husb->indice = 0;
    husb->comando_listo = 0;
}

void USB_Cmd_EnviarRespuesta(const char *texto) {
    uint16_t len = strlen(texto);
    uint32_t inicio = HAL_GetTick();
    while (CDC_Transmit_FS((uint8_t*)texto, len) == USBD_BUSY) {
        if (HAL_GetTick() - inicio > 10) break;
    }
}

void USB_Cmd_RecibirBytes(USB_Cmd_Handle_t *husb, uint8_t *buf, uint32_t len) {
    if (husb->comando_listo) return;

    for (uint32_t i = 0; i < len; i++) {
        char c = (char)buf[i];
        if (c == '\r') continue;

        if (c == '\n') {
            if (husb->indice > 0) {
                husb->buffer[husb->indice] = '\0';
                husb->comando_listo = 1;
            }
            break;
        }

        if (husb->indice < (USB_RX_BUFFER_SIZE - 1)) {
            husb->buffer[husb->indice++] = c;
        } else {
            husb->indice = 0;
        }
    }
}

void USB_Cmd_Procesar(USB_Cmd_Handle_t *husb) {
    if (!husb->comando_listo) return;

    char *cmd = husb->buffer;
    char resp[80];

    // 1. PING
    if (strcmp(cmd, "PING") == 0) {
        USB_Cmd_EnviarRespuesta("OK PONG\n");
    }
    // 2. SALIDAS DIGITALES: "OUT 1 ON", "OUT 2 TOGGLE", "OUT 1 ?", "OUT ALL ?"
    else if (strncmp(cmd, "OUT ", 4) == 0) {
        if (strcmp(cmd, "OUT ALL ?") == 0) {
            GPIO_Out_GetEstado(0, resp, sizeof(resp));
            USB_Cmd_EnviarRespuesta(resp);
        } else {
            int canal = 0;
            char accion[16] = {0};
            if (sscanf(cmd + 4, "%d %15s", &canal, accion) == 2) {
                if (strcmp(accion, "?") == 0 && (canal == 1 || canal == 2)) {
                    GPIO_Out_GetEstado((uint8_t)canal, resp, sizeof(resp));
                    USB_Cmd_EnviarRespuesta(resp);
                } else if (GPIO_Out_Set((uint8_t)canal, accion)) {
                    USB_Cmd_EnviarRespuesta("OK\n");
                } else {
                    USB_Cmd_EnviarRespuesta("ERR Parametros OUT invalidos\n");
                }
            } else {
                USB_Cmd_EnviarRespuesta("ERR Formato: OUT <1|2> <ON|OFF|TOGGLE|?>\n");
            }
        }
    }
    // 3. PWM: "PWM 1 FREQ 1000 DUTY 50" o "PWM ?"
    else if (strncmp(cmd, "PWM", 3) == 0) {
        if (strcmp(cmd, "PWM ?") == 0) {
            PWM_Ctrl_GetEstado(resp, sizeof(resp));
            USB_Cmd_EnviarRespuesta(resp);
        } else {
            int canal = 0;
            unsigned long freq = 0;
            char duty_str[16] = {0};
            if (sscanf(cmd + 3, "%d FREQ %lu DUTY %15s", &canal, &freq, duty_str) == 3) {
                char *fin_ptr = NULL;
                float duty = strtof(duty_str, &fin_ptr);
                if (fin_ptr != duty_str && *fin_ptr == '\0' &&
                    PWM_Ctrl_Configurar((uint8_t)canal, (uint32_t)freq, duty)) {
                    USB_Cmd_EnviarRespuesta("OK\n");
                } else {
                    USB_Cmd_EnviarRespuesta("ERR Rango PWM (Ch 1-2, Freq 16-20000, Duty 0-100)\n");
                }
            } else {
                USB_Cmd_EnviarRespuesta("ERR Formato: PWM <1|2> FREQ <Hz> DUTY <0-100>\n");
            }
        }
    }
    else {
        snprintf(resp, sizeof(resp), "ERR Comando invalido: %s\n", cmd);
        USB_Cmd_EnviarRespuesta(resp);
    }

    husb->indice = 0;
    husb->comando_listo = 0;
}
