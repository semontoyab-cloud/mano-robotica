/*
 * 5 SERVOS MG90S DE LA MANO
 *
 * Como TIM2 solo tiene 4 canales, usamos DOS timers configurados igual:
 *
 *   Dedo           Pin         Timer / canal    AF
 *   1 menique      PA0  (A0)   TIM2_CH1         AF1
 *   2 anular       PA1  (A1)   TIM2_CH2         AF1
 *   3 medio        PB10 (D6)   TIM2_CH3         AF1
 *   4 indice       PB4  (D5)   TIM3_CH1         AF2
 *   5 pulgar       PC7  (D9)   TIM3_CH2         AF2
 *
 * Preguntas del profe sobre los timers:
 *  - Modo de conteo: ASCENDENTE (DIR = 0, CMS = 00).
 *  - Reloj de TIM2 y TIM3: APB1 = 80 MHz.
 *  - PSC = 79    -> 80 MHz / 80 = 1 MHz -> 1 cuenta = 1 us
 *  - ARR = 19999 -> 20 ms -> 50 Hz (lo que pide el servo)
 *  - PWM modo 1: el pin esta en alto mientras CNT < CCRx, asi que CCRx = ancho del pulso en us.
 *  - Duty = CCRx / 20000  (ej. 1500 us -> 7.5 %)
 *
 * Calibracion por corriente (30-nov y 2-dic-2026): cada dedo tiene su pulso de ABIERTO y de CERRADO.
 * Los dedos 3, 4 y 5 quedaron "al reves" (numero bajo = abierto). No hace falta
 * nada especial: se interpola de abierto a cerrado y el signo sale solo.
 *
 * Movimiento NO lineal: cada dedo va a su destino con una rampa en S (smoothstep),
 * calculada cada 5 ms sin delays (con Get_Tick).
 */
#include "stm32l4xx.h"
#include "servos.h"
#include "reloj.h"

#define MS_POR_GRADO   3u       /* velocidad de la rampa */
#define RAMPA_MIN_MS   150u
#define TAREA_PERIODO  5u

typedef struct
{
    const char        *nombre;
    volatile uint32_t *ccr;          /* registro de comparacion del canal */
    uint16_t           abierto_us;   /* calibrado */
    uint16_t           cerrado_us;   /* calibrado */
    uint32_t pulso_actual, pulso_inicio, pulso_fin;
    uint32_t t_inicio, duracion;
    uint8_t  moviendo;
    uint8_t  porcentaje;
} Dedo_t;

static Dedo_t dedos[NUM_DEDOS] =
{
    { .nombre = "menique", .ccr = &TIM2->CCR1, .abierto_us = 1950u, .cerrado_us = 1225u },
    { .nombre = "anular", .ccr = &TIM2->CCR2, .abierto_us = 2080u, .cerrado_us = 1075u },
    { .nombre = "medio", .ccr = &TIM2->CCR3, .abierto_us = 850u, .cerrado_us = 1850u },
    { .nombre = "indice", .ccr = &TIM3->CCR1, .abierto_us = 850u, .cerrado_us = 2000u },
    { .nombre = "pulgar", .ccr = &TIM3->CCR2, .abierto_us = 1300u, .cerrado_us = 2200u },
};

static uint32_t Limitar(uint32_t us)
{
    if (us < SERVO_US_MIN) return SERVO_US_MIN;
    if (us > SERVO_US_MAX) return SERVO_US_MAX;
    return us;
}

/* porcentaje 0..100 -> pulso en us, entre abierto y cerrado de ESE dedo */
static uint32_t Porcentaje_a_us(const Dedo_t *d, uint32_t pct)
{
    int32_t ab = (int32_t)d->abierto_us;
    int32_t ce = (int32_t)d->cerrado_us;
    return (uint32_t)(ab + (ce - ab) * (int32_t)pct / 100);
}

/* ---------- inicializaciones desacopladas ---------- */

static void Pin_AF(GPIO_TypeDef *puerto, uint32_t pin, uint32_t af)
{
    puerto->MODER = (puerto->MODER & ~(3u << (pin * 2u))) | (2u << (pin * 2u));  /* alterna */
    if (pin < 8u)
        puerto->AFR[0] = (puerto->AFR[0] & ~(0xFu << (pin * 4u))) | (af << (pin * 4u));
    else
        puerto->AFR[1] = (puerto->AFR[1] & ~(0xFu << ((pin - 8u) * 4u))) | (af << ((pin - 8u) * 4u));
}

static void Servos_Pines_Init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;
    Pin_AF(GPIOA, 0u,  1u);   /* PA0  TIM2_CH1 */
    Pin_AF(GPIOA, 1u,  1u);   /* PA1  TIM2_CH2 */
    Pin_AF(GPIOB, 10u, 1u);   /* PB10 TIM2_CH3 */
    GPIOB->PUPDR &= ~(3u << (4u * 2u));   /* PB4 trae pull-up de fabrica (NJTRST): se quita */
    Pin_AF(GPIOB, 4u,  2u);   /* PB4  TIM3_CH1 */
    Pin_AF(GPIOC, 7u,  2u);   /* PC7  TIM3_CH2 */
}

/* Configura un timer a 50 Hz con 1 us por cuenta */
static void Timer_50Hz(TIM_TypeDef *tim)
{
    tim->CR1 = 0;                                   /* ascendente, alineado al borde */
    tim->PSC = (SystemCoreClock / 1000000u) - 1u;   /* = 79 -> 1 us */
    tim->ARR = 20000u - 1u;                         /* 20 ms -> 50 Hz */
    tim->CR1 |= TIM_CR1_ARPE;
}

static void Servos_Timers_Init(void)
{
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN | RCC_APB1ENR1_TIM3EN;
    (void)RCC->APB1ENR1;
    Timer_50Hz(TIM2);
    Timer_50Hz(TIM3);

    /* todos los dedos arrancan ABIERTOS */
    for (uint8_t i = 0; i < NUM_DEDOS; i++)
    {
        dedos[i].pulso_actual = dedos[i].abierto_us;
        dedos[i].porcentaje   = 0u;
        *dedos[i].ccr = dedos[i].pulso_actual;
    }

    /* PWM modo 1 (OCxM = 110) con precarga (OCxPE) */
    TIM2->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE
                | (6u << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM2->CCMR2 = (6u << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE;
    TIM2->CCER  = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E;

    TIM3->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE
                | (6u << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM3->CCER  = TIM_CCER_CC1E | TIM_CCER_CC2E;

    TIM2->EGR = TIM_EGR_UG;  TIM3->EGR = TIM_EGR_UG;
    TIM2->CR1 |= TIM_CR1_CEN; TIM3->CR1 |= TIM_CR1_CEN;
}

void Servos_Init(void)
{
    Servos_Timers_Init();   /* primero los CCR con el pulso de "abierto"... */
    Servos_Pines_Init();    /* ...y luego se conectan los pines: sin saltos al arrancar */
}

/* ---------- movimiento ---------- */

void Dedo_Ir(uint8_t dedo, uint32_t pct)
{
    if (dedo >= NUM_DEDOS) return;
    if (pct > 100u) pct = 100u;
    Dedo_t *d = &dedos[dedo];
    uint32_t destino = Porcentaje_a_us(d, pct);
    uint32_t dist = (destino > d->pulso_actual) ? destino - d->pulso_actual
                                                : d->pulso_actual - destino;
    d->pulso_inicio = d->pulso_actual;
    d->pulso_fin    = destino;
    d->duracion     = (dist * 180u / 1000u) * MS_POR_GRADO;   /* 1000 us = 180 grados */
    if (d->duracion < RAMPA_MIN_MS) d->duracion = RAMPA_MIN_MS;
    d->t_inicio     = Get_Tick();
    d->porcentaje   = (uint8_t)pct;
    d->moviendo     = 1u;
}

void Dedo_Pulso(uint8_t dedo, uint32_t us)
{
    if (dedo >= NUM_DEDOS) return;
    Dedo_t *d = &dedos[dedo];
    d->moviendo = 0u;
    d->pulso_actual = Limitar(us);
    *d->ccr = d->pulso_actual;
}

void Servos_Tarea(void)
{
    static uint32_t t_ultimo = 0;
    uint32_t ahora = Get_Tick();
    if ((ahora - t_ultimo) < TAREA_PERIODO) return;
    t_ultimo = ahora;

    for (uint8_t i = 0; i < NUM_DEDOS; i++)
    {
        Dedo_t *d = &dedos[i];
        if (!d->moviendo) continue;
        uint32_t t = ahora - d->t_inicio;
        if (t >= d->duracion)
        {
            d->pulso_actual = d->pulso_fin;
            d->moviendo = 0u;
        }
        else
        {
            /* curva en S: s = 3x^2 - 2x^3, x = t/duracion (en milesimas) */
            int64_t x = (int64_t)t * 1000 / d->duracion;
            int64_t s = (3 * x * x * 1000 - 2 * x * x * x) / 1000000;   /* 0..1000 */
            int64_t delta = (int64_t)d->pulso_fin - (int64_t)d->pulso_inicio;
            d->pulso_actual = (uint32_t)((int64_t)d->pulso_inicio + delta * s / 1000);
        }
        *d->ccr = Limitar(d->pulso_actual);
    }
}

uint32_t Dedo_Porcentaje(uint8_t i)  { return (i < NUM_DEDOS) ? dedos[i].porcentaje : 0u; }
uint32_t Dedo_PulsoActual(uint8_t i) { return (i < NUM_DEDOS) ? dedos[i].pulso_actual : 0u; }
uint8_t  Dedo_Moviendo(uint8_t i)    { return (i < NUM_DEDOS) ? dedos[i].moviendo : 0u; }
const char *Dedo_Nombre(uint8_t i)   { return (i < NUM_DEDOS) ? dedos[i].nombre : "?"; }
uint32_t Dedo_Abierto(uint8_t i)     { return (i < NUM_DEDOS) ? dedos[i].abierto_us : 0u; }
uint32_t Dedo_Cerrado(uint8_t i)     { return (i < NUM_DEDOS) ? dedos[i].cerrado_us : 0u; }

/* Calibracion en vivo: cambia los limites de un dedo sin volver a programar.
 * Se pierden al reiniciar; los valores buenos se copian a la tabla dedos[]. */
void Dedo_Limites(uint8_t i, uint32_t abierto_us, uint32_t cerrado_us)
{
    if (i >= NUM_DEDOS) return;
    dedos[i].abierto_us = (uint16_t)Limitar(abierto_us);
    dedos[i].cerrado_us = (uint16_t)Limitar(cerrado_us);
}
