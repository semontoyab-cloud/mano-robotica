# Mano robótica de 5 dedos (etapa actuador)

Proyecto final de Estructuras Computacionales (UNAL, 2026-2) — Sebastián Montoya Bedoya.
Firmware para NUCLEO-L476RG que mueve 5 servos MG90S de una mano impresa en 3D. Programado **por registros y sin delays** (PlatformIO, framework stm32cube).

## Arquitectura
| Archivo | Qué hace |
|---|---|
| `main.c` | Inicializaciones desacopladas y super-loop con 4 tareas |
| `reloj.c` | PLL a 80 MHz (MSI 4 MHz × 40 ÷ 2), SysTick 1 ms, MCO en PA8 |
| `servos.c` | TIM2 y TIM3: PWM 50 Hz, 1 µs por cuenta (PSC 79, ARR 19999), rampa en S, calibración |
| `gestos.c` | 7 gestos y la "ola", con arranque escalonado de 120 ms |
| `consola.c` | CLI por USART2 (115200, polling, buffer circular) |
| `enlace.c` | Trama del guante ESP32 por USART1 `[AA 55 05 d1..d5 CRC8]` |

## Pines
Meñique PA0 (A0) · Anular PA1 (A1) · Medio PB10 (D6) · Índice PB4 (D5) · Pulgar PC7 (D9) · Guante RX PA10 (D2).
Servos alimentados con fuente aparte de 5 V (límite 3 A), GND común.

## Comandos de la consola
`d <dedo> <0-100>` mover dedo · `a`/`c` abrir/cerrar · `g <0-6>` gesto · `o` ola · `p <dedo> <us>` pulso directo · `l <dedo> <ab> <ce>` límites · `s` estado · `r` reloj y timers · `m` MCO · `e [0|1]` guante.

## Tareas (super-loop cooperativo)
```c
while (1) {
    Servos_Tarea();   // cada 5 ms: rampa en S
    Gestos_Tarea();   // cada 120 ms: siguiente dedo del gesto
    Consola_Tarea();  // cada vuelta: RXNE / TXE
    Enlace_Tarea();   // trama del guante; 1 dedo cada 60 ms
}
```
