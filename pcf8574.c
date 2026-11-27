#include "pcf8574.h"
#include <stdio.h>
#include <string.h>

static I2C_HandleTypeDef *pcf_hi2c = NULL;

// Máscara 0xF0: mantiene P4-P7 en '1' (modo entrada) mientras P0-P3 actúan como salidas
#define PCF_INPUT_MASK 0xF0

void PCF8574_Init(I2C_HandleTypeDef *hi2c) {
    pcf_hi2c = hi2c;
    // Apaga las 4 salidas (P0-P3 = 0) y habilita las 4 entradas (P4-P7 = 1) en 0x20
    PCF8574_Escribir(0x20, 0x00);
}

// Escanea todo el bus I2C (0x08 a 0x77) y devuelve las direcciones encontradas (ej: "OK 0x20\n")
void PCF8574_ScanBus(char *respuesta, uint16_t max_len) {
    if (pcf_hi2c == NULL) {
        snprintf(respuesta, max_len, "ERR I2C no inicializado\n");
        return;
    }

    char temp[16];
    uint8_t encontrados = 0;
    strcpy(respuesta, "OK");

    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        // HAL espera la dirección de 7 bits desplazada 1 bit a la izquierda (addr << 1)
        if (HAL_I2C_IsDeviceReady(pcf_hi2c, (uint16_t)(addr << 1), 2, 10) == HAL_OK) {
            snprintf(temp, sizeof(temp), " 0x%02X", addr);
            if (strlen(respuesta) + strlen(temp) + 2 < max_len) {
                strcat(respuesta, temp);
            }
            encontrados++;
        }
    }

    if (encontrados == 0) {
        snprintf(respuesta, max_len, "OK NONE\n");
    } else {
        strcat(respuesta, "\n");
    }
}

// Escribe 1 byte en el PCF8574 aplicando la máscara para no bloquear las entradas P4-P7
uint8_t PCF8574_Escribir(uint8_t addr_7bit, uint8_t valor) {
    if (pcf_hi2c == NULL) return 0;
    uint8_t dato_final = (valor & 0x0F) | PCF_INPUT_MASK;
    if (HAL_I2C_Master_Transmit(pcf_hi2c, (uint16_t)(addr_7bit << 1), &dato_final, 1, 20) == HAL_OK) {
        return 1;
    }
    return 0;
}

// Lee el estado actual de los 8 pines del PCF8574
uint8_t PCF8574_Leer(uint8_t addr_7bit, uint8_t *valor_leido) {
    if (pcf_hi2c == NULL || valor_leido == NULL) return 0;
    if (HAL_I2C_Master_Receive(pcf_hi2c, (uint16_t)(addr_7bit << 1), valor_leido, 1, 20) == HAL_OK) {
        return 1;
    }
    return 0;
}
