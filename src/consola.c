/*
 * CONSOLA (CLI) POR USART2: PA2 = TX, PA3 = RX, por el ST-LINK (puerto COM)
 * 115200 baudios, 8N1. BRR = 80 MHz / 115200 = 694.
 * RX y TX por polling NO bloqueante (RXNE / TXE + buffer circular).
 *
 * Comandos (terminan con Enter). Dedos: 1 menique, 2 anular, 3 medio, 4 indice, 5 pulgar.
 *   d <dedo> <0-100>   mueve un dedo (0 = abierto, 100 = cerrado) con rampa en S
 *   a                  abre todos
 *   c                  cierra todos (puno)
 *   g <0-6>            gesto: 0 abierta, 1 puno, 2 senalar, 3 paz, 4 rock, 5 like, 6 pistola
 *   o                  ola (dedos uno tras otro); otra 'o' o cualquier movimiento la para
 *   p <dedo> <us>      pulso directo a un dedo (700-2300), para recalibrar
 *   l <dedo> <ab> <ce> cambia en vivo los limites abierto / cerrado de un dedo (us)
 *   s                  estado de los 5 dedos
 *   r                  reloj del sistema y registros de TIM2 / TIM3
 *   m                  SYSCLK/16 por PA8 (D7) para medirlo con el analizador
 *   e [0|1]            estado del enlace con el guante; e 1 / e 0 prende / apaga el modo espejo
 *   ?                  ayuda
 */
#include <stdint.h>
#include "stm32l4xx.h"
#include "consola.h"
#include "servos.h"
#include "gestos.h"
#include "reloj.h"
#include "enlace.h"

#define TX_TAM 1024u
static char     tx_buf[TX_TAM];
static uint16_t tx_ini = 0, tx_fin = 0;
static char     linea[32];
static uint8_t  largo = 0;

void Consola_Init(void)
{
    RCC->AHB2ENR  |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;
    (void)RCC->APB1ENR1;
    /* PA2 y PA3 en funcion alterna AF7 = USART2 */
    GPIOA->MODER  = (GPIOA->MODER & ~((3u << 4) | (3u << 6))) | (2u << 4) | (2u << 6);
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFu << 8) | (0xFu << 12))) | (7u << 8) | (7u << 12);

    USART2->CR1 = 0;
    USART2->BRR = (SystemCoreClock + 57600u) / 115200u;   /* 694, redondeado */
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

void Consola_Print(const char *s)
{
    while (*s)
    {
        uint16_t sig = (uint16_t)((tx_fin + 1u) % TX_TAM);
        if (sig == tx_ini) return;          /* buffer lleno: se descarta, no se bloquea */
        tx_buf[tx_fin] = *s++;
        tx_fin = sig;
    }
}

void Consola_PrintNum(uint32_t n)
{
    char t[11];
    int i = 10;
    t[i] = '\0';
    do { t[--i] = (char)('0' + n % 10u); n /= 10u; } while (n && i > 0);
    Consola_Print(&t[i]);
}

/* Lee un numero y deja *s apuntando despues de el */
static uint32_t Leer_Numero(const char **s, uint8_t *ok)
{
    uint32_t n = 0;
    *ok = 0;
    while (**s == ' ') (*s)++;
    while (**s >= '0' && **s <= '9') { n = n * 10u + (uint32_t)(**s - '0'); (*s)++; *ok = 1; }
    return n;
}

static void Duty(uint32_t ccr, uint32_t arr)
{
    uint32_t d = ccr * 1000u / (arr + 1u);   /* en decimas de % */
    Consola_PrintNum(d / 10u); Consola_Print("."); Consola_PrintNum(d % 10u); Consola_Print(" %");
}

static void Mostrar_Reloj(void)
{
    static const char *fuentes[] = { "MSI", "HSI16", "HSE", "PLL" };
    Consola_Print("SYSCLK = ");   Consola_PrintNum(SystemCoreClock);
    Consola_Print(" Hz, fuente (RCC->CFGR SWS) = ");
    Consola_Print(fuentes[Reloj_FuenteActual() & 3u]);
    Consola_Print("\r\nTIM2 y TIM3: conteo ascendente, PSC = "); Consola_PrintNum(TIM2->PSC);
    Consola_Print(", ARR = "); Consola_PrintNum(TIM2->ARR);
    Consola_Print(", PWM = "); Consola_PrintNum(SystemCoreClock / (TIM2->PSC + 1u) / (TIM2->ARR + 1u));
    Consola_Print(" Hz\r\n");
    Consola_Print(" TIM2 CCR1 = "); Consola_PrintNum(TIM2->CCR1); Consola_Print(" us, duty "); Duty(TIM2->CCR1, TIM2->ARR);
    Consola_Print("\r\n TIM2 CCR2 = "); Consola_PrintNum(TIM2->CCR2); Consola_Print(" us, duty "); Duty(TIM2->CCR2, TIM2->ARR);
    Consola_Print("\r\n TIM2 CCR3 = "); Consola_PrintNum(TIM2->CCR3); Consola_Print(" us, duty "); Duty(TIM2->CCR3, TIM2->ARR);
    Consola_Print("\r\n TIM3 CCR1 = "); Consola_PrintNum(TIM3->CCR1); Consola_Print(" us, duty "); Duty(TIM3->CCR1, TIM3->ARR);
    Consola_Print("\r\n TIM3 CCR2 = "); Consola_PrintNum(TIM3->CCR2); Consola_Print(" us, duty "); Duty(TIM3->CCR2, TIM3->ARR);
    Consola_Print("\r\n");
}

static void Mostrar_Estado(void)
{
    for (uint8_t i = 0; i < NUM_DEDOS; i++)
    {
        Consola_PrintNum(i + 1u); Consola_Print(" "); Consola_Print(Dedo_Nombre(i));
        Consola_Print(": "); Consola_PrintNum(Dedo_Porcentaje(i));
        Consola_Print(" % cerrado, pulso "); Consola_PrintNum(Dedo_PulsoActual(i));
        Consola_Print(" us (abierto "); Consola_PrintNum(Dedo_Abierto(i));
        Consola_Print(", cerrado "); Consola_PrintNum(Dedo_Cerrado(i)); Consola_Print(")");
        if (Dedo_Moviendo(i)) Consola_Print(" moviendo");
        Consola_Print("\r\n");
    }
}

static void Ayuda(void)
{
    Consola_Print("\r\n=== Mano robotica: 5 servos MG90S ===\r\n"
                  " Dedos: 1 menique, 2 anular, 3 medio, 4 indice, 5 pulgar\r\n"
                  " d <dedo> <0-100>  mover un dedo (0 abierto, 100 cerrado)\r\n"
                  " a                 abrir todos\r\n"
                  " c                 cerrar todos\r\n"
                  " g <0-6>           gesto: 0 abierta 1 puno 2 senalar 3 paz 4 rock 5 like 6 pistola\r\n"
                  " o                 ola on/off\r\n"
                  " p <dedo> <us>     pulso directo (700-2300)\r\n"
                  " l <dedo> <ab> <ce> limites en vivo (us)\r\n"
                  " s                 estado de los dedos\r\n"
                  " r                 reloj y registros de los timers\r\n"
                  " m                 SYSCLK/16 por PA8 (D7)\r\n"
                  " e [0|1]           estado del guante / modo espejo on-off\r\n"
                  " ?                 esta ayuda\r\n> ");
}

static void Ejecutar(void)
{
    static uint8_t mco = 0, ola = 0;
    uint8_t ok1, ok2, ok3;
    uint32_t n1, n2, n3;

    linea[largo] = '\0';
    Consola_Print("\r\n");
    const char *cmd = linea;
    while (*cmd == ' ') cmd++;
    char letra = cmd[0];
    const char *arg = (letra != '\0') ? cmd + 1 : cmd;

    /* cualquier comando de movimiento apaga la ola */
    if (letra == 'd' || letra == 'a' || letra == 'c' || letra == 'g' || letra == 'p')
    { ola = 0; Ola_Activar(0); }

    switch (letra)
    {
    case 'd':
        n1 = Leer_Numero(&arg, &ok1);
        n2 = Leer_Numero(&arg, &ok2);
        if (ok1 && ok2 && n1 >= 1u && n1 <= NUM_DEDOS && n2 <= 100u)
        {
            Dedo_Ir((uint8_t)(n1 - 1u), n2);
            Consola_Print(Dedo_Nombre((uint8_t)(n1 - 1u))); Consola_Print(" -> ");
            Consola_PrintNum(n2); Consola_Print(" % cerrado\r\n");
        }
        else Consola_Print("Uso: d <1-5> <0-100>   ej: d 4 100\r\n");
        break;
    case 'a':
        Gesto_Hacer(0u); Consola_Print("Abriendo todos\r\n");
        break;
    case 'c':
        Gesto_Hacer(1u); Consola_Print("Cerrando todos\r\n");
        break;
    case 'g':
        n1 = Leer_Numero(&arg, &ok1);
        if (ok1 && n1 < NUM_GESTOS) { Gesto_Hacer((uint8_t)n1); Consola_Print("Gesto: "); Consola_Print(Gesto_Nombre((uint8_t)n1)); Consola_Print("\r\n"); }
        else Consola_Print("Uso: g 0..6 (0 abierta 1 puno 2 senalar 3 paz 4 rock 5 like 6 pistola)\r\n");
        break;
    case 'o':
        ola = !ola; Ola_Activar(ola);
        Consola_Print(ola ? "Ola ON\r\n" : "Ola OFF\r\n");
        break;
    case 'p':
        n1 = Leer_Numero(&arg, &ok1);
        n2 = Leer_Numero(&arg, &ok2);
        if (ok1 && ok2 && n1 >= 1u && n1 <= NUM_DEDOS && n2 >= SERVO_US_MIN && n2 <= SERVO_US_MAX)
        {
            Dedo_Pulso((uint8_t)(n1 - 1u), n2);
            Consola_Print(Dedo_Nombre((uint8_t)(n1 - 1u))); Consola_Print(": pulso = ");
            Consola_PrintNum(n2); Consola_Print(" us\r\n");
        }
        else Consola_Print("Uso: p <1-5> <700-2300>   ej: p 1 1500\r\n");
        break;
    case 'l':
        n1 = Leer_Numero(&arg, &ok1);
        n2 = Leer_Numero(&arg, &ok2);
        n3 = Leer_Numero(&arg, &ok3);
        if (ok1 && ok2 && ok3 && n1 >= 1u && n1 <= NUM_DEDOS &&
            n2 >= SERVO_US_MIN && n2 <= SERVO_US_MAX && n3 >= SERVO_US_MIN && n3 <= SERVO_US_MAX)
        {
            Dedo_Limites((uint8_t)(n1 - 1u), n2, n3);
            Consola_Print(Dedo_Nombre((uint8_t)(n1 - 1u))); Consola_Print(": abierto = ");
            Consola_PrintNum(n2); Consola_Print(" us, cerrado = "); Consola_PrintNum(n3);
            Consola_Print(" us (hasta reiniciar)\r\n");
        }
        else Consola_Print("Uso: l <1-5> <abierto 700-2300> <cerrado 700-2300>   ej: l 1 2000 850\r\n");
        break;
    case 's':
        Mostrar_Estado();
        break;
    case 'r':
        Mostrar_Reloj();
        break;
    case 'm':
        mco = !mco; Reloj_MCO(mco);
        Consola_Print(mco ? "MCO ON: mide PA8 (D7), deben ser 5 MHz\r\n" : "MCO OFF\r\n");
        break;
    case 'e':
        n1 = Leer_Numero(&arg, &ok1);          /* 'e' solo muestra; 'e 1' / 'e 0' prende / apaga */
        if (ok1) Enlace_Activar(n1 != 0u);
        Consola_Print(Enlace_Activo() ? "Guante ON (modo espejo)\r\n" : "Guante OFF\r\n");
        Consola_Print(" tramas ok: "); Consola_PrintNum(Enlace_TramasOk());
        Consola_Print("  errores CRC: "); Consola_PrintNum(Enlace_ErroresCrc());
        Consola_Print("\r\n ultima trama hace "); Consola_PrintNum(Enlace_MsDesdeUltima());
        Consola_Print(" ms. Dedos recibidos: ");
        for (uint8_t i = 0; i < NUM_DEDOS; i++) { Consola_PrintNum(Enlace_Valor(i)); Consola_Print(" "); }
        Consola_Print("\r\n");
        break;
    case '\0':
        break;
    default:
        Ayuda();
        return;
    }
    Consola_Print("> ");
}

void Consola_Tarea(void)
{
    if (USART2->ISR & USART_ISR_ORE) USART2->ICR = USART_ICR_ORECF;
    if (USART2->ISR & USART_ISR_RXNE)
    {
        char ch = (char)USART2->RDR;
        if (ch == '\r' || ch == '\n') { if (largo || ch == '\r') Ejecutar(); largo = 0; }
        else if ((ch == '\b' || ch == 0x7F) && largo > 0u) largo--;   /* borrar */
        else if (ch >= ' ' && ch <= '~' && largo < sizeof(linea) - 1u) linea[largo++] = ch;
    }
    if ((tx_ini != tx_fin) && (USART2->ISR & USART_ISR_TXE))
    {
        USART2->TDR = (uint8_t)tx_buf[tx_ini];
        tx_ini = (uint16_t)((tx_ini + 1u) % TX_TAM);
    }
}

void Consola_Bienvenida(void) { Ayuda(); }
