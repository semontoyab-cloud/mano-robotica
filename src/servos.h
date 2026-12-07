#ifndef SERVOS_H
#define SERVOS_H
#include <stdint.h>

#define NUM_DEDOS      5u
#define SERVO_US_MIN   700u     /* pulso minimo permitido (protege el servo) */
#define SERVO_US_MAX   2300u    /* pulso maximo permitido (protege el servo) */

void     Servos_Init(void);
void     Servos_Tarea(void);                        /* llamar en el super-loop */
void     Dedo_Ir(uint8_t dedo, uint32_t porcentaje); /* 0 = abierto, 100 = cerrado, con rampa en S */
void     Dedo_Pulso(uint8_t dedo, uint32_t us);      /* pulso directo, sin rampa (para calibrar) */
uint32_t Dedo_Porcentaje(uint8_t dedo);
uint32_t Dedo_PulsoActual(uint8_t dedo);
uint8_t  Dedo_Moviendo(uint8_t dedo);
const char *Dedo_Nombre(uint8_t dedo);
uint32_t Dedo_Abierto(uint8_t dedo);
uint32_t Dedo_Cerrado(uint8_t dedo);
void     Dedo_Limites(uint8_t dedo, uint32_t abierto_us, uint32_t cerrado_us); /* cambia la calibracion en vivo (comando l) */
#endif
