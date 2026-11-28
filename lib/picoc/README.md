# PicoC dentro l'ESP rete

🇮🇹 Italiano · 🇬🇧 [English](README.en.md)

Interprete C di PicoC v2.3.2 (https://github.com/jpoirier/picoc, licenza BSD-3, vedi src/LICENSE), usato per le
automazioni modificabili dalla pagina web (src/rete/auto_script.c).

Modifiche per ESP-NOW Home (tutte dentro `#ifdef ENH_HOST`):
- platform.h: host ENH_HOST (niente readline né console).
- include.c: solo ctype.h, math.h, stdbool.h, string.h (niente stdio/stdlib/time/unistd: file, processi, uscita).
- parse.c: `PicocStepBudget`, limite di istruzioni per giro ("troppe istruzioni in un giro (ciclo infinito?)").
- cstdlib/*.c copiati come src/picoc_*.c (include sistemati). stdio serve solo per l'output degli errori.
- Strato di piattaforma: src/platform_enh.c.
