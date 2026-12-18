/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* Servodateien: Text im rcbench-Format, auf SD-Karte oder internem Speicher. */
#ifndef STORE_H
#define STORE_H
#include <stdbool.h>
#include "kst_file.h"
#define STORE_NAME 24
#define STORE_MAX  200

/* Wird nach jedem Schreibzugriff gerufen; darf NULL sein. */
extern void (*store_written)(void);
void store_init(const char *dir);                 /* Ordner wird angelegt */
/* Nächste freie Nummer: KST012.TXT, automatische Backups BAK013.TXT. */
bool store_save(const kst_image_t *img, bool backup, char name[STORE_NAME]);
int  store_list(char (*names)[STORE_NAME], int max);          /* neueste zuerst */
bool store_load(const char *name, kst_file_t *out);
/* Merker eines laufenden Schreibens; name = zugehöriges Backup. */
bool store_mark(const char *name);
void store_unmark(void);
bool store_marked(char name[STORE_NAME]);
bool store_get_switch(void);
bool store_set_switch(bool on);
#endif
