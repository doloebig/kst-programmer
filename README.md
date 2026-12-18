# KST-Servo-Programmer

Eigenständiges Gerät zum Auslesen und Einstellen von KST- und Chaservo-Servos:
ein ESP32-S3-Board mit Touchdisplay, ein paar Bauteile, eine Servobuchse.
Kein PC und keine Herstellersoftware nötig.

> **Ohne Julian Wingert gäbe es dieses Gerät nicht.**
> Das komplette KST-Protokoll stammt aus seinem Projekt
> [rcbench](https://github.com/subtilitas/rcbench) (MIT-Lizenz, © 2026 Julian Wingert).
> Er hat das Protokoll entschlüsselt, an einem Chaservo und an der
> KST-Programmierkarte gemessen und mit einem simulierten Servo getestet.
> Dieses Projekt baut darauf auf: Pintreiber, Ablauf und Bedienung für das
> Display-Board sind neu. Mehr dazu in [DANKSAGUNG.md](DANKSAGUNG.md).

![Bildschirme](bilder/bildschirme.png)

## Stand

- **Läuft an einem echten Servo:** Ein KST DS113MG V6.0 wurde am 18.12.2026
  ausgelesen und beschrieben (Softstart und Tempo geändert, nach dem
  Neuverbinden nachgeprüft, Wirkung am Servo beobachtet). Board: Freenove FNK0115Q, Firmware `freenove_encoder`.
- Übersetzt mit PlatformIO (ESP-IDF 5.5).
- Protokoll, Ablauf, Bedienung und Dateien laufen am PC gegen das simulierte
  Servo aus rcbench von Julian Wingert (`test/run.sh`, rund 60.000 Prüfungen).
- **Noch nicht erprobt:** Chaservo am Gerät, der Drehgeber, Schalter S1 und die
  Versorgung über P1 mit überbrücktem R12. Nimm für die ersten Versuche ein Servo,
  das nicht im Flugmodell sitzt.
- Am Protokollcode von Julian gibt es genau eine Änderung, damit das DS113MG
  nicht gesperrt bleibt. Sie ist in
  [components/kst/HERKUNFT.md](components/kst/HERKUNFT.md) beschrieben.

## Teile

| Teil | Wert |
| --- | --- |
| Display-Board | **Freenove FNK0115Q**, 5,0" IPS, 800 x 480, kapazitiver Touch. Nicht die TN-Version mit resistivem Touch |
| R1 | 1 kΩ |
| R2 | 10 kΩ |
| D1, D2 | BAT85, Schottky-Dioden mit Drahtanschluss |
| C1 | Elko 1000 µF, 10 V oder mehr |
| Netzteil | 5 V, mindestens 3 A |
| Servobuchse | 3-polig, JR/Futaba |
| S1, empfohlen | Pololu 2810 (Mini MOSFET Slide Switch LV) |
| Kabel | zwei 4-polige liegen laut Freenove beim Board |
| Drehgeber, auf Wunsch | einfacher Drehgeber mit Taster (EC11 oder KY-040), dazu ein drittes 4-poliges Kabel für P3 und ein Drehknopf |

Weitere Boards: Freenove FNK0115L (4,3 Zoll IPS, Umgebung `freenove`) und
ESP32-8048S043C (Umgebung `sunton43`; das Signal liegt auf P4, GPIO 18 ist dort
frei). Vorgesehen ist die Firmware auch für das Waveshare ESP32-S3-Touch-LCD-4.3 und dem
7-Zoll-Modell ESP32-S3-Touch-LCD-7, dem alten Panel von rcbench bis 0.22. Das
Signal liegt dort auf GPIO 6 (Stecker „Sensor“), einen Pin für S1 gibt es nicht.

## Verdrahtung

![Verdrahtung](bilder/verdrahtung.png)

- **R1, D1 und D2 nicht weglassen.** Die Pins des ESP32-S3 vertragen keine 5 V, und
  der Pegel der Servoantwort ist nicht gemessen. Der Ring von D1 zeigt
  zu 3,3 V, der Ring von D2 zu GPIO 17.
- S1: VIN an +5 V, VOUT an die Servobuchse, GND an GND, ON siehe unten. Ohne S1
  geht +5 V direkt zur Servobuchse.
- Nach der Beschriftung der Platine gehen, nicht nach den Kabelfarben.
- Den Lautsprecher nicht anstecken: der Verstärker hängt mit an GPIO 17 und 18.
- GND, 3,3 V und GPIO 17 kommen an P6.
- **Strom für das Board:** P1 nimmt beim FNK0115Q keine 5 V an. Dort liegt R12
  (10 kΩ) in Reihe, das Display bleibt dunkel. Es gibt zwei Wege:
  - **USB (erprobt):** Board über USB versorgen, das Netzteil nur für das Servo.
    +5 V dann **nicht** mit dem Board verbinden, GND schon. Erst USB, dann
    Netzteil einschalten, ausschalten umgekehrt.
  - **R12 überbrücken (nach Schaltplan, nicht erprobt):** dann gehen +5 V und
    GND an P1. RX und TX an P1 bleiben frei.
- Der Servostrom kommt direkt vom Netzteil, nicht durch das Display-Board.
- **Mit +5 V an P1 nie Netzteil und USB gleichzeitig anschließen**, sonst speist
  das eine das andere. Zum Aufspielen: Netzteil ab, Servo ab, nur USB.
- Das Servo bekommt 5 V. HV-Servos müssen dafür ab 5 V laufen.

### Drehgeber

![Drehgeber](bilder/drehgeber.png)

Ein einfacher Drehgeber mit Taster (EC11, oder als Modul KY-040) kommt direkt an
P3. Er belegt die Pins des Kartenlesers: **Eine SD-Karte geht dann nicht.** Die
Dateien liegen im internen Speicher.

- Umgebung `freenove_encoder`, mit ausgelötetem R16 `freenove_encoder_schalter`.
- Erst diese Firmware aufspielen, dann den Drehgeber anstecken. Eine Firmware
  mit SD-Karte, auch die von Freenove vorinstallierte, nutzt diese Pins als
  Ausgänge, und der Drehgeber schließt sie nach GND kurz.
- Läuft der Wert beim Rechtsdrehen abwärts: die Drähte an IO11 und IO12 tauschen.
- Ändert sich der Wert nur bei jeder zweiten Raste: `KNOB_EDGES` in
  `components/app/knob.h` von 4 auf 2 setzen.

**Alternative, wenn die SD-Karte bleiben soll:** Adafruit 5880, oder Adafruit
4991 mit eingelötetem Drehgeber der Bauform PEC11, nach
[diesem Plan](bilder/drehgeber_adafruit.png) an P4. Das Modul läuft mit der
Umgebung `freenove` oder `freenove_schalter` und wird beim Einschalten erkannt.
Reagiert der Touch danach nicht mehr, sind meist SDA und SCL vertauscht oder das
Kabel ist zu lang (höchstens etwa 20 cm). Verkehrte Drehrichtung: in
`src/panel.c` bei `KNOB_SIGN` das Minus entfernen. Auf den Waveshare-Boards geht
kein Drehgeber.

### Mit oder ohne Schalter S1

Ein Servo geht nur kurz nach dem Einschalten in den Programmiermodus.

| Aufbau | Umgebung | Ablauf |
| --- | --- | --- |
| ohne S1 | `freenove` | VERBINDEN tippen, dann das Servo einstecken. Das Gerät versucht es 60 s lang |
| S1, ON bleibt frei | `freenove` | Servo einstecken, Schieber von S1 auf AUS. VERBINDEN tippen, dann Schieber auf EIN |
| S1, ON an GPIO 18 | `freenove_schalter` | Servo einstecken, VERBINDEN tippen. Das Gerät schaltet selbst. Schieber immer auf AUS, am Startbild „Servostrom: Schalter“ wählen |

**Für die dritte Variante muss R16 auf dem Freenove-Board weg.** Dieser
0-Ohm-Widerstand sitzt auf der Rückseite links, direkt unter R15. Er verbindet
GPIO 18 mit einem Ausgang des Touch-Bausteins; beide würden gegeneinander
arbeiten. Solange R16 sitzt, ON **nicht** mit GPIO 18 verbinden und nur
`freenove` aufspielen. Der Touch läuft auch ohne R16, die Firmware fragt ihn
über I2C ab.

Mit der dritten Variante ist das Timing so, wie rcbench es am Servo erprobt hat: 1 s aus, 1 s
warten, dann der Einstieg. Das wiederholte Versuchen beim Einstecken ist neu und
nicht erprobt.

## Aufspielen

1. VS Code mit der Erweiterung PlatformIO öffnen, dann diesen Ordner. Der Pfad
   sollte kurz sein, ohne Leerzeichen und Umlaute, etwa `C:\kst`.
2. Board per USB anschließen und **Upload** drücken. Der erste Lauf lädt
   ESP-IDF und dauert deutlich länger als die folgenden.
3. Voreingestellt ist `freenove_encoder` (Drehgeber an P3, ohne SD-Karte). Andere Umgebungen unten in der Leiste wählen.

| Meldung unter Windows | Abhilfe |
| --- | --- |
| „Connecting...“ ohne Ende | BOOT halten, RESET kurz drücken |
| „Cannot configure port ... PermissionError(13 ... 31)“ | CH340-Treiber 3.5 installieren, er liegt im Freenove-Repository unter `CH340/Windows` |
| Abbruch nach einer Sekunde | Leerzeichen im Projektpfad |
| „No module named venv“ | in `.platformio` die Ordner `penv` und `python3` löschen, VS Code neu starten |
| „No module named intelhex“ | in `.platformio\packages` den Ordner `tool-esptoolpy` löschen, neu übersetzen |

## Erste Inbetriebnahme

1. Ohne Servo starten. Das Startbild muss erscheinen und auf Tippen reagieren.
2. Messen: am Plus der Servobuchse 5 V (mit S1 auf AUS 0 V), am Signal 0 V.
3. Ohne Servo VERBINDEN tippen. Von Hand kommt nach 60 s „Kein Servo“, mit
   Schalter nach wenigen Sekunden. Das heißt: Das Gerät sendet und hört sein
   eigenes Signal richtig. Kommt „Leitung gestört“, stimmt der Pin nicht oder
   R2, eine Diode oder ein Kurzschluss hält die Leitung fest.
4. Ein Testservo verbinden und nur lesen. Die Werte sollten plausibel sein.
5. SPEICHERN, dann einen Winkel um 1 ändern, schreiben, trennen, neu verbinden
   und nachsehen, ob der Wert geblieben ist. Erst danach mehr.

## Bedienung

- Wert antippen, mit − und + ändern (gehalten läuft er weiter), ÜBERNEHMEN.
  Geänderte Werte sind gelb. Bis hier ist nichts im Servo.
- Mit Drehgeber: Wert antippen, drehen, drücken = ÜBERNEHMEN. Langsam gedreht
  ist es der kleine Schritt je Raste, schnell gedreht das Fünffache. Hinweise
  bestätigen und Schreiben geht nur über den Touchscreen.
- SCHREIBEN zeigt alt und neu. Erst 2 s Halten schreibt. Jeder Wert wird
  zurückgelesen.
- Vor dem ersten Schreiben speichert das Gerät den alten Stand als `BAKnnn`.
  Klappt das nicht, schreibt es nicht.
- Neue Werte gelten erst ab dem nächsten Einschalten des Servos.
- Menü: SPEICHERN, LADEN, PRÜFEN (Servo mit den gelesenen Werten vergleichen),
  ALTE WERTE (Stand vom Verbinden zurück), VERWERFEN, TRENNEN.
- Ein unbekanntes Servo wird nur gelesen, nicht beschrieben.
- „Gesperrt“ nennt den Grund. Ein KST DS113MG V6.0 hatte die FS-Position auf
  500 µs, außerhalb von Puls min. Solange Failsafe AUS bleibt, stört das nicht.
  Vor dem Einschalten von Failsafe muss die Position stimmen; das Gerät schlägt
  die Mitte vor.
- **Softstart braucht ein Tempo:** Wer Softstart EIN schaltet, muss auch
  **Tempo** auf 1 bis 2 % stellen. Mit Tempo 0 bleibt das Servo nach dem
  Einschalten stehen, bis sich das Signal ändert. **Tempolimit** bleibt AUS.
  (Am DS113MG V6.0 so beobachtet.)
- Was ein Register am Servo bewirkt, hat Julians rcbench nicht gemessen. Namen und
  Grenzen sind die des Hersteller-Tools. Die Winkel sind Rohwerte ohne Einheit.

Dateien liegen auf der SD-Karte im Ordner `KST`, ohne Karte im internen
Speicher. Beim Speichern im internen Speicher flackert das Bild kurz. Das
Textformat ist das von rcbench, Dateien lassen sich austauschen. Die Karte vor
dem Einschalten einstecken.

## Schriftgrößen

| Text | 5 Zoll | 4,3 Zoll |
| --- | --- | --- |
| Wert beim Einstellen | 19 mm | 17 mm |
| Werte in der Übersicht | 9 mm | 8 mm |
| Tasten und Meldungen | 4,5 bis 6 mm | 4 bis 5 mm |
| kleinste Schrift | 4,5 mm | 4 mm |

## Aufbau des Quelltexts

| Ordner | Inhalt |
| --- | --- |
| `components/kst` | Protokoll aus rcbench von Julian Wingert, eine Änderung (siehe `HERKUNFT.md`) |
| `components/app` | Ablauf, Bedienung, Zeichnen, Dateien; läuft auch am PC |
| `src` | ESP32-S3: Signalleitung (RMT), Display, Touch, SD |
| `test` | Tests: `test/run.sh [Ordner für Bildschirmfotos]` |

## Lizenz und Dank

- Eigener Code: MIT, siehe [LICENSE](LICENSE).
- `components/kst` und `test/kst_sim.h`: aus [rcbench](https://github.com/subtilitas/rcbench),
  MIT, © 2026 **Julian Wingert**, siehe [components/kst/LICENSE](components/kst/LICENSE)
  und [LICENSE-rcbench.txt](LICENSE-rcbench.txt).
- Schrift: DejaVu Sans, siehe [components/app/FONT-LIZENZ.txt](components/app/FONT-LIZENZ.txt).
- Danke an Julian Wingert für rcbench und dafür, dass er den Code frei
  weitergibt. Details in [DANKSAGUNG.md](DANKSAGUNG.md).

KST und Chaservo sind Marken ihrer Inhaber. Dieses Projekt ist mit ihnen nicht
verbunden. Nutzung auf eigene Gefahr.
