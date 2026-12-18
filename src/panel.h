/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* Display und Touch. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
esp_err_t panel_init(uint16_t **canvas);  /* auf Kern 0 aufrufen */
void panel_flush(void);                   /* geänderte Zeilen anzeigen */
void panel_backlight(void);
void panel_watch(void);                   /* zyklisch: versetztes Bild erkennen und richten */
void panel_resync(void);                  /* nach Schreiben in den internen Flash */
bool panel_touch(int *x, int *y);
/* Drehgeber an den Pins (ENCODER_DIREKT) oder am I2C-Bus, falls beim Start vorhanden. Rasten seit dem letzten Aufruf. */
int panel_knob(bool *pressed);
