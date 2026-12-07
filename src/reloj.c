/*
 * RELOJ DEL SISTEMA Y BASE DE TIEMPO
 *
 *  "¿A que velocidad trabaja el micro, por que y como se sabe?"
 *  - Al reset el L476 arranca con el MSI a 4 MHz.
 *  - Aqui lo subimos a 80 MHz (el maximo del L476) con el PLL:
 *        MSI 4 MHz / PLLM(1) = 4 MHz  ->  x PLLN(40) = 160 MHz (VCO)
 *        160 MHz / PLLR(2) = 80 MHz = SYSCLK
 *  - Por que 80 MHz: mas resolucion para el PWM, la UART y el ADC, y tiempo
 *    de sobra para el control de los 5 dedos.
 *  - Como se sabe:
 *      1) leyendo los bits SWS de RCC->CFGR (comando 'r' de la consola), y
 *      2) sacando SYSCLK/16 = 5 MHz por el pin MCO (PA8 = D7) y midiendolo
 *         con el analizador logico (comando 'm').
 */
#include "stm32l4xx.h"
#include "reloj.h"

static volatile uint32_t ms_ticks = 0;

void SysTick_Handler(void) { ms_ticks++; }
uint32_t Get_Tick(void)    { return ms_ticks; }

void Reloj_Init80MHz(void)
{
    /* 1. La flash necesita 4 estados de espera para leer a 80 MHz (rango 1) */
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_4WS
               | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_4WS) { }

    /* 2. Configurar el PLL con el MSI (4 MHz) como entrada */
    RCC->CR &= ~RCC_CR_PLLON;
    while (RCC->CR & RCC_CR_PLLRDY) { }
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_MSI
                 | (0u  << RCC_PLLCFGR_PLLM_Pos)    /* PLLM = 1 */
                 | (40u << RCC_PLLCFGR_PLLN_Pos)    /* PLLN = 40 */
                 | (0u  << RCC_PLLCFGR_PLLR_Pos)    /* PLLR = 2 */
                 | RCC_PLLCFGR_PLLREN;              /* habilita la salida R */
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }          /* espera de arranque, solo una vez */

    /* 3. Cambiar SYSCLK al PLL y confirmar con SWS */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) { }

    SystemCoreClockUpdate();                        /* SystemCoreClock = 80000000 */
}

uint32_t Reloj_FuenteActual(void)
{
    return (RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos;
}

/* MCO en PA8 (D7): SYSCLK / 16 = 5 MHz para medir con el analizador */
void Reloj_MCO(uint8_t encendido)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    (void)RCC->AHB2ENR;
    if (encendido)
    {
        GPIOA->MODER   = (GPIOA->MODER & ~(3u << 16)) | (2u << 16);  /* PA8 alterna */
        GPIOA->OSPEEDR |= (3u << 16);
        GPIOA->AFR[1]  &= ~(0xFu << 0);                              /* AF0 = MCO */
        RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_MCOSEL | RCC_CFGR_MCOPRE))
                  | (1u << RCC_CFGR_MCOSEL_Pos)                      /* SYSCLK */
                  | (4u << RCC_CFGR_MCOPRE_Pos);                     /* / 16 */
    }
    else
    {
        RCC->CFGR &= ~RCC_CFGR_MCOSEL;
        GPIOA->MODER &= ~(3u << 16);                                 /* PA8 entrada */
    }
}

void Tick_Init(void)
{
    SysTick_Config(SystemCoreClock / 1000u);        /* interrupcion cada 1 ms */
}
