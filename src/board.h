/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
/* Pinbelegung der unterstützten Display-Boards (alle 800 x 480, GT911). */
#pragma once
#include "driver/gpio.h"

#if defined(BOARD_WAVESHARE)
/* Waveshare ESP32-S3-Touch-LCD-4.3 / -LCD-7. Werte wie in rcbench 0.22. */
#define PIN_SERVO     6          /* Stecker "Sensor": 3V3, GND, GPIO6 */
#define PIN_POWER     (-1)       /* kein freier Pin für den Schalter */
#define LCD_PCLK_HZ   (16 * 1000 * 1000)
#define LCD_HFP 8
#define LCD_HPW 4
#define LCD_HBP 8
#define LCD_VFP 8
#define LCD_VPW 4
#define LCD_VBP 8
#define LCD_DE 5
#define LCD_VSYNC 3
#define LCD_HSYNC 46
#define LCD_PCLK 7
#define LCD_DATA {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40}
#define PIN_BACKLIGHT (-1)       /* über den Portbaustein CH422G */
#define PIN_SDA 8
#define PIN_SCL 9
#define PIN_TOUCH_RST (-1)
#define HAS_CH422G 1
#define SD_CS   (-1)
#else
/* Freenove FNK0115Q (5 Zoll) und FNK0115L (4,3 Zoll), ESP32-8048S043C: gleiche Pins. */
#define PIN_SERVO     17
#if defined(BOARD_FREENOVE)
/* Stecker P6: GND, 3,3V, IO17, IO18. Zeiten und Takt aus den Beispielen von Freenove.
 * R16 (0 Ohm) verbindet GPIO 18 mit dem Interrupt-AUSGANG des Touch-Bausteins.
 * Nur wenn R16 ausgelötet ist, darf GPIO 18 den Schalter steuern. */
#if defined(R16_ENTFERNT)
#define PIN_POWER     18
#else
#define PIN_POWER     (-1)
#endif
#define LCD_PCLK_HZ   (13 * 1000 * 1000)
#define LCD_HFP 4
#define LCD_VFP 4
#else
/* ESP32-8048S043C ("Sunton", "Jingcai"). Stecker P4: IO18, IO17, 3,3V, GND. */
#define PIN_POWER     18         /* High = Servostrom ein */
#define LCD_PCLK_HZ   (14 * 1000 * 1000)
#define LCD_HFP 8
#define LCD_VFP 8
#endif
#define LCD_HPW 4
#define LCD_HBP 8
#define LCD_VPW 4
#define LCD_VBP 8
#define LCD_DE 40
#define LCD_VSYNC 41
#define LCD_HSYNC 39
#define LCD_PCLK 42
#define LCD_DATA {8, 3, 46, 9, 1, 5, 6, 7, 15, 16, 4, 45, 48, 47, 21, 14}
#define PIN_BACKLIGHT 2
#define PIN_SDA 19
#define PIN_SCL 20
#define PIN_TOUCH_RST 38
#define HAS_CH422G 0
#define SD_CS   10
#endif

/* Drehgeber direkt an den Pins des Kartenlesers (Freenove: Stecker P3). Die
 * SD-Karte ist dann abgeschaltet, die Dateien liegen im internen Speicher. */
#if defined(ENCODER_DIREKT)
#if defined(BOARD_WAVESHARE)
#error "Die Waveshare-Boards führen GPIO 11 bis 13 nicht heraus."
#endif
#define PIN_KNOB_A   11          /* CLK */
#define PIN_KNOB_B   12          /* DT */
#define PIN_KNOB_SW  13          /* SW */
#endif

#define SD_MOSI 11
#define SD_CLK  12
#define SD_MISO 13
