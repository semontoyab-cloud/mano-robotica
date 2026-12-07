/*
 * Proyecto 6: mano robotica con 5 servos MG90S.
 * Placa: NUCLEO-L476RG, todo por registros y SIN delays.
 *
 * Inicializaciones DESACOPLADAS (cada periferico en su archivo):
 *   reloj.c   -> Reloj_Init80MHz(), Tick_Init()  (RCC, FLASH, SysTick)
 *   servos.c  -> Servos_Init()                   (GPIOA/B/C + TIM2 y TIM3 PWM 50 Hz)
 *   consola.c -> Consola_Init()                  (PA2/PA3 + USART2)
 *   gestos.c  -> tabla de gestos y "ola" (no toca perifericos)
 *   enlace.c  -> Enlace_Init()                   (PA9/PA10 + USART1, tramas del guante)
 *
 * Conexion (senal naranja de cada servo):
 *   1 menique -> A0 (PA0)    2 anular -> A1 (PA1)    3 medio -> D6 (PB10)
 *   4 indice  -> D5 (PB4)    5 pulgar -> D9 (PC7)
 * Rojos (+5 V) a la fuente, cafes (GND) a la fuente Y al GND de la NUCLEO.
 * Guante (ESP32): su TX2 (GPIO17) -> D2 (PA10) y GND del ESP32 -> GND de la NUCLEO.
 * La fuente: 5 V con limite de 3 A (los 5 servos juntos pueden pedir ~3 A).
 */
#include "stm32l4xx.h"
#include "reloj.h"
#include "servos.h"
#include "gestos.h"
#include "consola.h"
#include "enlace.h"

int main(void)
{
    Reloj_Init80MHz();
    Tick_Init();
    Servos_Init();
    Consola_Init();
    Enlace_Init();
    Consola_Bienvenida();

    while (1)
    {
        Servos_Tarea();
        Gestos_Tarea();
        Consola_Tarea();
        Enlace_Tarea();
    }
}
