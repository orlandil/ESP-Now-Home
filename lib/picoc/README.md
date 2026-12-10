# PicoC inside the ESP rete

🇬🇧 English · 🇮🇹 [Italiano](README.it.md)

C interpreter from PicoC v2.3.2 (https://github.com/jpoirier/picoc, BSD-3 licence, see src/LICENSE), used for the
automations that can be edited from the web page (src/rete/auto_script.c).

Changes for ESP-NOW Home (all inside `#ifdef ENH_HOST`):
- platform.h: ENH_HOST host (no readline, no console).
- include.c: only ctype.h, math.h, stdbool.h, string.h (no stdio/stdlib/time/unistd: files, processes, exit).
- parse.c: `PicocStepBudget`, a limit on instructions per run ("troppe istruzioni in un giro (ciclo infinito?)",
  i.e. "too many instructions in one run (infinite loop?)").
- cstdlib/*.c copied as src/picoc_*.c (includes fixed). stdio is used only to print errors.
- picoc_string.c: no strdup() (scripts have no free(): every call would leak memory).
- heap.c: on the ESP rete the small allocations go to PSRAM (`heap_caps_calloc`), not to the internal RAM.
- Platform layer: src/platform_enh.c.
