#ifndef RELOJ_H
#define RELOJ_H
#include <stdint.h>
void     Reloj_Init80MHz(void);
uint32_t Reloj_FuenteActual(void);   /* 0=MSI 1=HSI16 2=HSE 3=PLL (bits SWS) */
void     Reloj_MCO(uint8_t encendido);
void     Tick_Init(void);
uint32_t Get_Tick(void);
#endif
