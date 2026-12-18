# Danksagung

## Julian Wingert und rcbench

Das Herzstück dieses Geräts ist die Arbeit von **Julian Wingert**.
Sein Projekt [rcbench](https://github.com/subtilitas/rcbench) enthält das
KST-Programmierprotokoll, und genau das steckt hier in `components/kst`.

Was von Julian kommt:

- **Das Protokoll selbst:** Aufbau der Frames, Antwortzeiten, die Register mit
  ihren Grenzen, die Reihenfolge beim Schreiben
- **Die Messungen** an einem Chaservo und an der KST-Programmierkarte, auf
  denen das Protokoll beruht
- **Die Sicherheitsregeln**, die verhindern, dass unsinnige Werte ins Servo
  geschrieben werden
- **Das simulierte Servo** (`test/kst_sim.h`), mit dem dieses Projekt am PC
  rund 60.000 Prüfungen durchläuft
- **Das Dateiformat** für gespeicherte Servowerte. Dateien lassen sich
  zwischen rcbench und diesem Gerät austauschen
- **Das Timing beim Einschalten** des Servos (1 s aus, 1 s warten)
- **Die Pinbelegung** der Waveshare-Boards aus rcbench 0.22

Julians Code steht unter der MIT-Lizenz (© 2026 Julian Wingert). Sein
Lizenztext liegt unverändert in [components/kst/LICENSE](components/kst/LICENSE)
und [LICENSE-rcbench.txt](LICENSE-rcbench.txt) und muss bei jeder Weitergabe
dabeibleiben.

Übernommen wurde der Stand von Commit
`8cb8e75bd0df336dbaf26fa52cc6c3d77d91000a`. Die einzige Änderung daran
ist in [components/kst/HERKUNFT.md](components/kst/HERKUNFT.md) beschrieben.
Julian weiß Bescheid.

**Danke, Julian!** Wer dieses Gerät nützlich findet, schaut bitte auch bei
[rcbench](https://github.com/subtilitas/rcbench) vorbei und gibt dem Projekt
einen Stern.

## Weitere

- **DejaVu-Schriften**, siehe [components/app/FONT-LIZENZ.txt](components/app/FONT-LIZENZ.txt)
- **Espressif** für ESP-IDF, **PlatformIO** für die Build-Umgebung
- **Freenove** für die offen gelegten Schaltpläne der Display-Boards
