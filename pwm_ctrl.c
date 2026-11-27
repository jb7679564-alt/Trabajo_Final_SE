#include "pwm_ctrl.h"
#include <stdio.h>

static TIM_HandleTypeDef *pwm_htim = NULL;
static uint32_t freq_actual = 50;
static float duty_actual[2] = {0.0f, 0.0f};

// Arranca ambos canales PWM (PA6 y PA7) con duty 0%
void PWM_Ctrl_Init(TIM_HandleTypeDef *htim) {
    pwm_htim = htim;
    __HAL_TIM_SET_COMPARE(pwm_htim, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(pwm_htim, TIM_CHANNEL_2, 0);
    HAL_TIM_PWM_Start(pwm_htim, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(pwm_htim, TIM_CHANNEL_2);
}

// Ajusta frecuencia (16 Hz a 20000 Hz) y ciclo de trabajo (0.0% a 100.0%)
uint8_t PWM_Ctrl_Configurar(uint8_t canal, uint32_t freq_hz, float duty_pct) {
    if (pwm_htim == NULL) return 0;
    if (canal != 1 && canal != 2) return 0;
    if (freq_hz < 16 || freq_hz > 20000) return 0; // Límite de 16 bits del TIM3 con PSC=83
    if (duty_pct < 0.0f || duty_pct > 100.0f) return 0;

    // 1. Calcular nuevo periodo ARR (reloj de contador = 1 MHz)
    uint32_t arr = (1000000UL / freq_hz) - 1;
    __HAL_TIM_SET_AUTORELOAD(pwm_htim, arr);
    freq_actual = freq_hz;
    duty_actual[canal - 1] = duty_pct;

    // 2. Recalcular el ancho de pulso (CCR) para AMBOS canales para mantener su % al cambiar frecuencia
    uint32_t ccr1 = (uint32_t)(((float)(arr + 1) * duty_actual[0]) / 100.0f);
    uint32_t ccr2 = (uint32_t)(((float)(arr + 1) * duty_actual[1]) / 100.0f);

    __HAL_TIM_SET_COMPARE(pwm_htim, TIM_CHANNEL_1, ccr1);
    __HAL_TIM_SET_COMPARE(pwm_htim, TIM_CHANNEL_2, ccr2);

    return 1;
}

// Devuelve la frecuencia y ambos ciclos de trabajo actuales
void PWM_Ctrl_GetEstado(char *respuesta, uint16_t max_len) {
    snprintf(respuesta, max_len, "OK PWM FREQ %lu CH1 %.1f CH2 %.1f\n",
             freq_actual, duty_actual[0], duty_actual[1]);
}
