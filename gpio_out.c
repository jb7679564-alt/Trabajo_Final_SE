/*
 * gpio_out.c
 *
 *  Created on: 27/11/2026
 *      Author: josee
 */

#include "gpio_out.h"
#include <string.h>
#include <stdio.h>

// Asegura que ambas salidas arranquen apagadas (0 lógico)
void GPIO_Out_Init(void) {
    HAL_GPIO_WritePin(OUT_1_GPIO_Port, OUT_1_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(OUT_2_GPIO_Port, OUT_2_Pin, GPIO_PIN_RESET);
}

// Ejecuta ON, OFF o TOGGLE sobre el canal 1 (PB0) o canal 2 (PB1). Retorna 1 si es válido.
uint8_t GPIO_Out_Set(uint8_t canal, const char *accion) {
    GPIO_TypeDef *puerto;
    uint16_t pin;

    if (canal == 1) {
        puerto = OUT_1_GPIO_Port;
        pin = OUT_1_Pin;
    } else if (canal == 2) {
        puerto = OUT_2_GPIO_Port;
        pin = OUT_2_Pin;
    } else {
        return 0; // Canal inválido
    }

    if (strcmp(accion, "ON") == 0) {
        HAL_GPIO_WritePin(puerto, pin, GPIO_PIN_SET);
    } else if (strcmp(accion, "OFF") == 0) {
        HAL_GPIO_WritePin(puerto, pin, GPIO_PIN_RESET);
    } else if (strcmp(accion, "TOGGLE") == 0) {
        HAL_GPIO_TogglePin(puerto, pin);
    } else {
        return 0; // Acción inválida
    }

    return 1;
}

// Reporta el estado actual (0 o 1) del canal solicitado
void GPIO_Out_GetEstado(uint8_t canal, char *respuesta, uint16_t max_len) {
    if (canal == 1) {
        uint8_t est = (HAL_GPIO_ReadPin(OUT_1_GPIO_Port, OUT_1_Pin) == GPIO_PIN_SET) ? 1 : 0;
        snprintf(respuesta, max_len, "OK OUT 1 %u\n", est);
    } else if (canal == 2) {
        uint8_t est = (HAL_GPIO_ReadPin(OUT_2_GPIO_Port, OUT_2_Pin) == GPIO_PIN_SET) ? 1 : 0;
        snprintf(respuesta, max_len, "OK OUT 2 %u\n", est);
    } else {
        uint8_t est1 = (HAL_GPIO_ReadPin(OUT_1_GPIO_Port, OUT_1_Pin) == GPIO_PIN_SET) ? 1 : 0;
        uint8_t est2 = (HAL_GPIO_ReadPin(OUT_2_GPIO_Port, OUT_2_Pin) == GPIO_PIN_SET) ? 1 : 0;
        snprintf(respuesta, max_len, "OK OUT %u %u\n", est1, est2);
    }
}
