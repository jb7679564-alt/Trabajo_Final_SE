#include "adc_acq.h"
#include "usb_cmd.h"
#include <stdio.h>
#include <string.h>

static ADC_HandleTypeDef *adc_handle = NULL;
static TIM_HandleTypeDef *fft_htim = NULL;

// Variables de control para ADC STREAM
static volatile uint8_t stream_activo = 0;
static uint8_t stream_canal = 0;
static uint32_t stream_periodo_ms = 100;
static uint32_t stream_ultimo_tick = 0;

// Variables de control para ADC BLOCK (FFT por interrupción de TIM2)
static uint16_t fft_buffer[ADC_MAX_BLOCK_SAMPLES];
static volatile uint16_t fft_objetivo_n = 0;
static volatile uint16_t fft_indice = 0;
static volatile uint8_t fft_capturando = 0;
static volatile uint8_t fft_bloque_listo = 0;
static uint32_t fft_fs_actual = 1000;

// Selecciona dinámicamente el canal (IN0 = PA0, IN1 = PA1) y realiza una conversión
static uint16_t ADC_LeerCanalHardware(uint8_t canal) {
    ADC_ChannelConfTypeDef sConfig = {0};
    sConfig.Channel = (canal == 1) ? ADC_CHANNEL_1 : ADC_CHANNEL_0;
    sConfig.Rank = 1;
    sConfig.SamplingTime = ADC_SAMPLETIME_28CYCLES;

    if (HAL_ADC_ConfigChannel(adc_handle, &sConfig) != HAL_OK) {
        return 0;
    }

    HAL_ADC_Start(adc_handle);
    if (HAL_ADC_PollForConversion(adc_handle, 5) == HAL_OK) {
        uint16_t val = (uint16_t)HAL_ADC_GetValue(adc_handle);
        HAL_ADC_Stop(adc_handle);
        return val;
    }
    HAL_ADC_Stop(adc_handle);
    return 0;
}

void ADC_Acq_Init(ADC_HandleTypeDef *hadc, TIM_HandleTypeDef *htim_fft) {
    adc_handle = hadc;
    fft_htim = htim_fft;
    stream_activo = 0;
    fft_capturando = 0;
    fft_bloque_listo = 0;
}

uint8_t ADC_Acq_LeerUnico(uint8_t canal, uint16_t *crudo, float *voltios) {
    if (adc_handle == NULL || (canal != 0 && canal != 1)) return 0;
    uint16_t val = ADC_LeerCanalHardware(canal);
    *crudo = val;
    *voltios = ((float)val * 3.3f) / 4095.0f;
    return 1;
}

uint8_t ADC_Acq_IniciarStream(uint8_t canal, uint32_t periodo_ms) {
    if (canal != 0 && canal != 1) return 0;
    if (periodo_ms < 10 || periodo_ms > 60000) return 0;
    if (fft_capturando) return 0; // Evita colisión si hay una captura FFT en curso

    stream_canal = canal;
    stream_periodo_ms = periodo_ms;
    stream_ultimo_tick = HAL_GetTick();
    stream_activo = 1;
    return 1;
}

void ADC_Acq_DetenerStream(void) {
    stream_activo = 0;
}

// Configura TIM2 (reloj APB1 Timer = 84 MHz) a la frecuencia fs_hz exacta y arranca la captura
uint8_t ADC_Acq_IniciarBloqueFFT(uint8_t canal, uint16_t n_muestras, uint32_t fs_hz) {
    if (adc_handle == NULL || fft_htim == NULL) return 0;
    if (canal != 0 && canal != 1) return 0;
    if (n_muestras != 256 && n_muestras != 512 && n_muestras != 1024) return 0;
    if (fs_hz < 10 || fs_hz > 20000) return 0;

    // Detiene streaming continuo si estaba activo para no interferir con la FFT
    stream_activo = 0;

    // Preconfigura el canal una sola vez antes de arrancar el timer rápido
    ADC_ChannelConfTypeDef sConfig = {0};
    sConfig.Channel = (canal == 1) ? ADC_CHANNEL_1 : ADC_CHANNEL_0;
    sConfig.Rank = 1;
    sConfig.SamplingTime = ADC_SAMPLETIME_28CYCLES;
    if (HAL_ADC_ConfigChannel(adc_handle, &sConfig) != HAL_OK) return 0;

    // Reloj de TIM2 = 84 MHz. Con PSC = 83 -> 1 MHz (1 us por tick)
    uint32_t arr = (1000000UL / fs_hz) - 1;
    __HAL_TIM_SET_PRESCALER(fft_htim, 83);
    __HAL_TIM_SET_AUTORELOAD(fft_htim, arr);
    __HAL_TIM_SET_COUNTER(fft_htim, 0);

    fft_objetivo_n = n_muestras;
    fft_indice = 0;
    fft_fs_actual = fs_hz;
    fft_bloque_listo = 0;
    fft_capturando = 1;

    HAL_TIM_Base_Start_IT(fft_htim);
    return 1;
}

// Llamar dentro de HAL_TIM_PeriodElapsedCallback en main.c
void ADC_Acq_TimerCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM2 && fft_capturando) {
        HAL_ADC_Start(adc_handle);
        if (HAL_ADC_PollForConversion(adc_handle, 1) == HAL_OK) {
            fft_buffer[fft_indice++] = (uint16_t)HAL_ADC_GetValue(adc_handle);
        }
        HAL_ADC_Stop(adc_handle);

        if (fft_indice >= fft_objetivo_n) {
            fft_capturando = 0;
            HAL_TIM_Base_Stop_IT(fft_htim);
            fft_bloque_listo = 1; // Avisa al while(1) que envíe la trama DATA por USB
        }
    }
}

// Atiende el envío periódico (STREAM) y la transmisión de ráfagas (DATA) en el while(1)
void ADC_Acq_Procesar(void) {
    // 1. Streaming periódico
    if (stream_activo && !fft_capturando) {
        if (HAL_GetTick() - stream_ultimo_tick >= stream_periodo_ms) {
            stream_ultimo_tick = HAL_GetTick();
            uint16_t crudo = 0;
            float volt = 0.0f;
            if (ADC_Acq_LeerUnico(stream_canal, &crudo, &volt)) {
                char msg[48];
                snprintf(msg, sizeof(msg), "ADC %u %u %.2f\n", stream_canal, crudo, volt);
                USB_Cmd_EnviarRespuesta(msg);
            }
        }
    }

    // 2. Transmisión del bloque completo para FFT: "DATA <N> <fs> v1 v2 ... vN\n"
    if (fft_bloque_listo) {
        fft_bloque_listo = 0;
        char chunk[128];
        snprintf(chunk, sizeof(chunk), "DATA %u %lu", fft_objetivo_n, fft_fs_actual);
        USB_Cmd_EnviarRespuesta(chunk);

        uint16_t pos = 0;
        for (uint16_t i = 0; i < fft_objetivo_n; i++) {
            pos += snprintf(chunk + pos, sizeof(chunk) - pos, " %u", fft_buffer[i]);
            if (pos >= sizeof(chunk) - 12) {
                USB_Cmd_EnviarRespuesta(chunk);
                pos = 0;
            }
        }
        if (pos > 0) {
            USB_Cmd_EnviarRespuesta(chunk);
        }
        USB_Cmd_EnviarRespuesta("\n");
    }
}
