/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* KST-Signalleitung an einem Pin des ESP32-S3, über die RMT-Einheit. */
#pragma once
#include "esp_err.h"
#include "kst_session.h"
/* Aus der Task aufrufen, die später kst_session_step() bedient. */
esp_err_t kst_rmt_open(int pin, kst_driver_t *out);
/* true: Das eigene Signal kam zuletzt nicht sauber zurück (Kurzschluss, falscher Pin). */
extern bool kst_rmt_line_bad;
