/*
 * ENLACE GUANTE -> MANO por USART1 (solo recepcion, polling, sin delays)
 *   PA10 = D2 = USART1_RX (AF7)  <- TX2 (GPIO17) del ESP32
 *   PA9  = D8 = USART1_TX (AF7)  (configurado, por ahora no se usa)
 *   GND del ESP32 unido al GND de la NUCLEO. Ambos son de 3,3 V: no hace falta divisor.
 *   115200 8N1, USART1 cuelga de APB2 = 80 MHz -> BRR = 80 000 000 / 115 200 = 694.
 *
 * Trama del guante (9 bytes, cada 50 ms o cuando cambia un dedo):
 *   [0xAA][0x55][N=5][d1][d2][d3][d4][d5][CRC8]
 *   d = % de cierre 0..100 (1 menique ... 5 pulgar)
 *   CRC-8 polinomio 0x07 calculado sobre N y los 5 datos. Si no coincide, se descarta.
 *
 * Para no pedirle de golpe toda la corriente a la fuente (lo que reiniciaba la placa),
 * los dedos que cambian se arrancan de a uno cada ENLACE_DESFASE_MS.
 */
#include "stm32l4xx.h"
#include "enlace.h"
#include "servos.h"
#include "reloj.h"

#define ENLACE_N           5u
#define ENLACE_DESFASE_MS  60u

typedef enum { ESP_AA, ESP_55, ESP_N, ESP_DATOS, ESP_CRC } estado_t;

static estado_t est = ESP_AA;
static uint8_t  buf[ENLACE_N];
static uint8_t  idx = 0;
static uint8_t  valor[NUM_DEDOS];       /* ultimo valor valido recibido */
static uint8_t  aplicado[NUM_DEDOS];    /* ultimo valor que se mando a Dedo_Ir */
static uint8_t  activo = 1;
static uint32_t ok = 0, err_crc = 0, t_ultima = 0, t_mov = 0;

static uint8_t Crc8(const uint8_t *d, uint8_t n, uint8_t crc)
{
    for (uint8_t i = 0; i < n; i++)
    {
        crc ^= d[i];
        for (uint8_t b = 0; b < 8u; b++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x07u) : (uint8_t)(crc << 1);
    }
    return crc;
}

void Enlace_Init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    /* PA9 y PA10 en funcion alterna AF7 = USART1; pull-up en RX para que no flote sin guante */
    GPIOA->MODER  = (GPIOA->MODER & ~((3u << 18) | (3u << 20))) | (2u << 18) | (2u << 20);
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~((0xFu << 4) | (0xFu << 8))) | (7u << 4) | (7u << 8);
    GPIOA->PUPDR  = (GPIOA->PUPDR & ~(3u << 20)) | (1u << 20);

    USART1->CR1 = 0;
    USART1->BRR = (SystemCoreClock + 57600u) / 115200u;   /* 694 */
    USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    for (uint8_t i = 0; i < NUM_DEDOS; i++) { valor[i] = 0; aplicado[i] = 0; }
}

/* Maquina de estados: procesa UN byte recibido */
static void Procesar(uint8_t b)
{
    switch (est)
    {
    case ESP_AA:    if (b == 0xAAu) est = ESP_55; break;
    case ESP_55:    est = (b == 0x55u) ? ESP_N : ((b == 0xAAu) ? ESP_55 : ESP_AA); break;
    case ESP_N:     if (b == ENLACE_N) { idx = 0; est = ESP_DATOS; } else est = ESP_AA; break;
    case ESP_DATOS: buf[idx++] = b; if (idx >= ENLACE_N) est = ESP_CRC; break;
    case ESP_CRC:
    {
        uint8_t n = ENLACE_N;
        uint8_t crc = Crc8(&n, 1u, 0u);
        crc = Crc8(buf, ENLACE_N, crc);
        if (crc == b)
        {
            for (uint8_t i = 0; i < NUM_DEDOS; i++) valor[i] = (buf[i] > 100u) ? 100u : buf[i];
            ok++;
            t_ultima = Get_Tick();
        }
        else err_crc++;
        est = ESP_AA;
        break;
    }
    }
}

void Enlace_Tarea(void)
{
    /* 1) Recepcion por polling: si hay overrun se limpia para no quedar trabado */
    if (USART1->ISR & USART_ISR_ORE) USART1->ICR = USART_ICR_ORECF;
    while (USART1->ISR & USART_ISR_RXNE) Procesar((uint8_t)USART1->RDR);

    /* 2) Modo espejo: mueve de a un dedo por vez, cada ENLACE_DESFASE_MS */
    if (!activo) return;
    uint32_t ahora = Get_Tick();
    if ((ahora - t_mov) < ENLACE_DESFASE_MS) return;
    for (uint8_t i = 0; i < NUM_DEDOS; i++)
    {
        if (valor[i] != aplicado[i])
        {
            aplicado[i] = valor[i];
            Dedo_Ir(i, valor[i]);
            t_mov = ahora;
            return;          /* solo uno por turno */
        }
    }
}

void Enlace_Activar(uint8_t on)
{
    activo = on ? 1u : 0u;
    /* al reactivar, fuerza a copiar otra vez el estado del guante */
    if (activo) for (uint8_t i = 0; i < NUM_DEDOS; i++) aplicado[i] = 255u;
}
uint8_t  Enlace_Activo(void)       { return activo; }
uint32_t Enlace_TramasOk(void)     { return ok; }
uint32_t Enlace_ErroresCrc(void)   { return err_crc; }
uint32_t Enlace_MsDesdeUltima(void){ return Get_Tick() - t_ultima; }
uint8_t  Enlace_Valor(uint8_t i)   { return (i < NUM_DEDOS) ? valor[i] : 0u; }
