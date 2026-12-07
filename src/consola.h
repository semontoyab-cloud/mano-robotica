#ifndef CONSOLA_H
#define CONSOLA_H
#include <stdint.h>
void Consola_Init(void);
void Consola_Tarea(void);   /* llamar en el super-loop */
void Consola_Print(const char *s);
void Consola_PrintNum(uint32_t n);
void Consola_Bienvenida(void);
#endif
