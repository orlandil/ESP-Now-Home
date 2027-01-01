// Versione di ESP-NOW Home (quella delle release su GitHub, senza la "v"). La stessa in tutti i firmware: l'ESP rete la
// confronta con l'ultima release per proporre "Aggiorna tutto" (src/rete/aggiorna.h), i dispositivi WiFi la dicono in
// /enh.json ("rilascio"). Si cambia solo per fare una release (tools/rilascio.py la controlla).
#pragma once
#define ENH_VERSIONE "2.4.11"
