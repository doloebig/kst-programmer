Übernommen aus https://github.com/subtilitas/rcbench
Stand: Commit 8cb8e75bd0df336dbaf26fa52cc6c3d77d91000a, Ordner `protocols/kst`
(ohne den RP2350-Pintreiber) und `test/host/kst_sim.h`.
Lizenz: MIT, Copyright (c) 2026 Julian Wingert (siehe LICENSE).

Eine Änderung gegenüber rcbench (18.12.2026), in `src/kst_limits.c`,
`kst_limits_edit()`: Die harte Regel KST_H_UNCONT_POS_SPAN (Uncontrolled Pos
zwischen Pulse Lower und Upper) sperrt eine Änderung nicht mehr, wenn das Servo
diesen Zustand schon mitbringt, Allow Uncont aus ist und aus bleibt und
Uncontrolled Pos nicht geändert wird. Anlass: Ein KST DS113MG V6.0 hielt 500 µs
bei 1000 bis 2000 µs, damit war jede Änderung gesperrt.
