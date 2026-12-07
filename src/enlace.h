#ifndef ENLACE_H
#define ENLACE_H
#include <stdint.h>
void     Enlace_Init(void);          /* USART1: PA10 (D2) = RX desde el guante */
void     Enlace_Tarea(void);         /* llamar en el super-loop */
void     Enlace_Activar(uint8_t on); /* 1 = el guante mueve la mano (modo espejo) */
uint8_t  Enlace_Activo(void);
uint32_t Enlace_TramasOk(void);
uint32_t Enlace_ErroresCrc(void);
uint32_t Enlace_MsDesdeUltima(void); /* ms desde la ultima trama valida */
uint8_t  Enlace_Valor(uint8_t dedo); /* ultimo % recibido para ese dedo */
#endif
