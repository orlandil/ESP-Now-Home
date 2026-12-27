# Misure delle basette dei relè ESP-01S (da completare)

Misura con il calibro e scrivi i valori nella colonna **Misurato**: in millimetri, con una cifra decimale. La colonna
**Stimato** contiene i valori che ho ricavato dalle foto: se un valore stimato è giusto, puoi lasciare vuota la casella.

Come tenere la basetta: guardala dall'alto, componenti in su, con **i morsetti verdi verso di te**. Le misure in
orizzontale (x) partono dal **bordo sinistro del circuito**, quelle in profondità (y) dal **bordo davanti**, cioè quello
dei morsetti. Le misure in altezza partono dalla **faccia di sopra del circuito**.

Se un pezzo sporge oltre il bordo (per esempio l'ESP-01S, o un morsetto che esce a sinistra), scrivi il numero
negativo oppure "sporge N mm".

---

## Basetta "ESP-01S Relay" (quella delle foto, con i morsetti a vite)

![](misure_esp01s.png)

| Lettera | Cosa misurare | Stimato | Misurato |
|---|---|---|---|
| A | lunghezza del circuito (bordo sinistro → bordo destro) | 37 |36,5 |
| B | larghezza del circuito (bordo davanti → bordo dietro) | 25,5 | 25|
| — | spessore del circuito | 1,6 |1 |
| — | quanto sporgono sotto le punte delle saldature | 2,5 | 1,5|
| C1 | dal bordo sinistro all'inizio del morsetto a 3 poli (230 V) | 0,6 |0,5 |
| C2 | dal bordo sinistro alla fine del morsetto a 3 poli | 13,5 | 11|
| D1 | dal bordo sinistro all'inizio del morsetto a 2 poli (5 V) | 14,1 |13,5 |
| D2 | dal bordo sinistro alla fine del morsetto a 2 poli | 24,2 | 21|
| — | altezza dei morsetti | 10 |10 |
| — | quanto sporgono i morsetti oltre il bordo davanti | 0,5 | 0|
| — | altezza dei fori dei fili nei morsetti (centro del foro) | 3,8 |4 |
| E1 | dal bordo sinistro alla fine del relè | 19 | 20|
| E2 | dal bordo davanti all'inizio del relè | 7,5 | 8,5|
| — | altezza del relè | 15,3 |16 |
| F1 | dal bordo sinistro all'inizio dell'ESP-01S | 21 | 21 |
| F2 | dal bordo sinistro alla fine dell'ESP-01S (se esce dal circuito, è più di A) | 43,7 | 36,5|
| F3 | dal bordo davanti al lato dell'ESP-01S più vicino (negativo se sporge davanti) | 6 | 0|
| F4 | dal bordo davanti al lato dell'ESP-01S più lontano | 20,5 | 25|
| — | altezza della faccia di sotto dell'ESP-01S (sullo zoccolo) | 14,5 |12,5 |
| — | altezza della faccia di sopra dell'ESP-01S (antenna compresa) | 17,5 |17 |
| G1 | tasto RST: su quale lato sporge (sinistra, destra, dietro) | destra |destra |
| G2 | tasto RST: dal bordo davanti al centro del tasto | 7 |12 |
| G3 | tasto RST: altezza del centro del tasto | 1,8 |3 |
| — | fori di fissaggio nel circuito: ci sono? diametro e centro (x, y) | nessuno | diametro 4,3 x30 y21|

## Basetta lunga con il chip STC (solo se ce l'hai)

![](misure_lc.png)

| Lettera | Cosa misurare | Stimato | Misurato |
|---|---|---|---|
| A | lunghezza del circuito | 44 | 48|
| B | larghezza del circuito | 27 | 27,7|
| C1 | inizio del morsetto a 3 poli (negativo se esce a sinistra) | −1,2 | +1|
| C2 | fine del morsetto a 3 poli | 15,7 | 16|
| D1 | inizio del morsetto a 2 poli | 32,8 |34,5 |
| D2 | fine del morsetto a 2 poli | 43,6 | 44|
| E1 | fine del relè | 16 |15,5 |
| E2 | dal bordo davanti all'inizio del relè | 8 | 9|
| — | altezza del relè | 15,3 | 17|
| F1 | inizio dell'ESP-01S | 17,5 | 16|
| F2 | fine dell'ESP-01S | 43 |40,5 |
| F3 | dal bordo davanti al lato dell'ESP-01S più vicino | 9 | 11|
| F4 | dal bordo davanti al lato dell'ESP-01S più lontano | 23,5 | 25,4|
| — | altezza della faccia di sotto / di sopra dell'ESP-01S | 9,5 / 12,5 | 13/15|
| — | pettine a 4 pin: inizio e fine in x, altezza | 21,5–31,5, 11,5 | 20,5-30 10|
| — | fori di fissaggio: ci sono? diametro e centro (x, y) |no | |

---

Quando hai finito, salva il file e dimmelo: aggiorno il disegno, controllo che non ci siano urti e rigenero i
file di stampa. Va bene anche scrivermi le misure in chat, con le lettere (per esempio "A 37,2 · B 25,8 · C1 0,5…").
