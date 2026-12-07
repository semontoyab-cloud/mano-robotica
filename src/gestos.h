#ifndef GESTOS_H
#define GESTOS_H
#include <stdint.h>
#define NUM_GESTOS 7u
void        Gesto_Hacer(uint8_t gesto);   /* 0..NUM_GESTOS-1 */
const char *Gesto_Nombre(uint8_t gesto);
void        Ola_Activar(uint8_t encendido);
void        Gestos_Tarea(void);           /* llamar en el super-loop */
#endif
