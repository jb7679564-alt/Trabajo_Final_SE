#include "usb_cmd.h"
#include "usbd_cdc_if.h"
#include "gpio_out.h"
#include "pwm_ctrl.h"
#include "pcf8574.h"
#include "adc_acq.h"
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
    // 4. ESCANEO I2C: "I2C SCAN"
        else if (strcmp(cmd, "I2C SCAN") == 0) {
            PCF8574_ScanBus(resp, sizeof(resp));
            USB_Cmd_EnviarRespuesta(resp);
        }
	// 5. ESCRIBIR PCF8574: "PCF WR 0x20 0x05" (acepta formato hex 0x.. o decimal)
	else if (strncmp(cmd, "PCF WR ", 7) == 0) {
		unsigned int addr = 0, val = 0;
		if (sscanf(cmd + 7, "%x %x", &addr, &val) == 2) {
			if (PCF8574_Escribir((uint8_t)addr, (uint8_t)val)) {
				USB_Cmd_EnviarRespuesta("OK\n");
			} else {
				USB_Cmd_EnviarRespuesta("ERR I2C NACK al escribir PCF8574\n");
			}
		} else {
			USB_Cmd_EnviarRespuesta("ERR Formato: PCF WR <0xAddr> <0xVal>\n");
		}
	}
	// 6. LEER PCF8574: "PCF RD 0x20"
	else if (strncmp(cmd, "PCF RD ", 7) == 0) {
		unsigned int addr = 0;
		uint8_t leido = 0;
		if (sscanf(cmd + 7, "%x", &addr) == 1) {
			if (PCF8574_Leer((uint8_t)addr, &leido)) {
				snprintf(resp, sizeof(resp), "OK 0x%02X\n", leido);
				USB_Cmd_EnviarRespuesta(resp);
			} else {
				USB_Cmd_EnviarRespuesta("ERR I2C NACK al leer PCF8574\n");
			}
		} else {
			USB_Cmd_EnviarRespuesta("ERR Formato: PCF RD <0xAddr>\n");
		}
	}
    // 7. LECTURA ÚNICA ADC: "ADC RD 0"
	else if (strncmp(cmd, "ADC RD ", 7) == 0) {
		int canal = -1;
		uint16_t crudo = 0;
		float volt = 0.0f;
		if (sscanf(cmd + 7, "%d", &canal) == 1 && ADC_Acq_LeerUnico((uint8_t)canal, &crudo, &volt)) {
			snprintf(resp, sizeof(resp), "OK %u %.2f\n", crudo, volt);
			USB_Cmd_EnviarRespuesta(resp);
		} else {
			USB_Cmd_EnviarRespuesta("ERR Canal ADC invalido (use 0 o 1)\n");
		}
	}
	// 8. STREAMING CONTINUO ADC: "ADC STREAM 0 100"
	else if (strncmp(cmd, "ADC STREAM ", 11) == 0) {
		int canal = -1;
		unsigned long ms = 0;
		if (sscanf(cmd + 11, "%d %lu", &canal, &ms) == 2 &&
			ADC_Acq_IniciarStream((uint8_t)canal, (uint32_t)ms)) {
			USB_Cmd_EnviarRespuesta("OK\n");
		} else {
			USB_Cmd_EnviarRespuesta("ERR Formato: ADC STREAM <0|1> <ms 10-60000>\n");
		}
	}
	// 9. DETENER STREAMING ADC: "ADC STOP"
	else if (strcmp(cmd, "ADC STOP") == 0) {
		ADC_Acq_DetenerStream();
		USB_Cmd_EnviarRespuesta("OK\n");
	}
	// 10. BLOQUE PARA FFT: "ADC BLOCK 0 512 1000"
	else if (strncmp(cmd, "ADC BLOCK ", 10) == 0) {
		int canal = -1;
		unsigned int n_muestras = 0;
		unsigned long fs = 0;
		if (sscanf(cmd + 10, "%d %u %lu", &canal, &n_muestras, &fs) == 3 &&
			ADC_Acq_IniciarBloqueFFT((uint8_t)canal, (uint16_t)n_muestras, (uint32_t)fs)) {
			// No enviamos OK aquí porque el callback enviará directamente "DATA <N> <fs> v1..."
		} else {
			USB_Cmd_EnviarRespuesta("ERR Formato: ADC BLOCK <0|1> <256|512|1024> <fs Hz>\n");
		}
	}
    else {
        snprintf(resp, sizeof(resp), "ERR Comando invalido: %s\n", cmd);
        USB_Cmd_EnviarRespuesta(resp);
    }

    husb->indice = 0;
    husb->comando_listo = 0;
}
