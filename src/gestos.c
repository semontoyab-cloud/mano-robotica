/*
 * GESTOS DE LA MANO
 * Cada gesto es una fila con el porcentaje de cierre de cada dedo
 * (0 = abierto, 100 = cerrado), en orden: menique, anular, medio, indice, pulgar.
 *
 * "Ola": los dedos se cierran uno tras otro y luego se abren, en bucle.
 * Es una maquina de estados con Get_Tick, sin delays.
 */
#include "gestos.h"
#include "servos.h"
#include "reloj.h"

static const struct { const char *nombre; uint8_t pct[NUM_DEDOS]; } gestos[NUM_GESTOS] =
{
    /*               men  anu  med  ind  pul */
    { "abierta",   {   0,   0,   0,   0,   0 } },
    { "puno",      { 100, 100, 100, 100, 100 } },
    { "senalar",   { 100, 100, 100,   0, 100 } },
    { "paz",       { 100, 100,   0,   0, 100 } },
    { "rock",      {   0, 100, 100,   0, 100 } },
    { "like",      { 100, 100, 100, 100,   0 } },
    { "pistola",   { 100, 100,   0, 100,   0 } },
};

#define OLA_PASO_MS 250u
static uint8_t  ola = 0, ola_paso = 0;
static uint32_t ola_t = 0;

/* Arranque ESCALONADO: en vez de mover los 5 servos en el mismo instante
 * (pico de corriente de ~3 A que hace caer el voltaje de la fuente), cada
 * dedo arranca GESTO_DESFASE_MS despues del anterior. */
#define GESTO_DESFASE_MS 120u
static int8_t   gesto_pend = -1;     /* gesto en curso, -1 = ninguno */
static uint8_t  gesto_dedo = 0;      /* siguiente dedo por arrancar */
static uint32_t gesto_t = 0;

void Gesto_Hacer(uint8_t g)
{
    if (g >= NUM_GESTOS) return;
    ola = 0;
    gesto_pend = (int8_t)g;
    gesto_dedo = 0;
    gesto_t = Get_Tick() - GESTO_DESFASE_MS;   /* el primer dedo arranca ya */
}

static void Gesto_Tarea(void)
{
    if (gesto_pend < 0) return;
    uint32_t ahora = Get_Tick();
    if ((ahora - gesto_t) < GESTO_DESFASE_MS) return;
    gesto_t = ahora;
    Dedo_Ir(gesto_dedo, gestos[gesto_pend].pct[gesto_dedo]);
    if (++gesto_dedo >= NUM_DEDOS) gesto_pend = -1;
}

const char *Gesto_Nombre(uint8_t g) { return (g < NUM_GESTOS) ? gestos[g].nombre : "?"; }

void Ola_Activar(uint8_t on)
{
    ola = on;
    ola_paso = 0;
    if (on) gesto_pend = -1;
    ola_t = Get_Tick() - OLA_PASO_MS;   /* que arranque ya */
}

void Gestos_Tarea(void)
{
    Gesto_Tarea();
    if (!ola) return;
    uint32_t ahora = Get_Tick();
    if ((ahora - ola_t) < OLA_PASO_MS) return;
    ola_t = ahora;
    /* pasos 0..4 cierran un dedo cada uno, pasos 5..9 los abren en el mismo orden */
    uint8_t dedo = ola_paso % NUM_DEDOS;
    Dedo_Ir(dedo, (ola_paso < NUM_DEDOS) ? 100u : 0u);
    ola_paso = (uint8_t)((ola_paso + 1u) % (2u * NUM_DEDOS));
}
