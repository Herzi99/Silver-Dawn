<!-- Le novità della prossima versione, per i giocatori (tools/release/whats_new.py).
-->

## Nuovo

- PC portatili da gioco: su uno Steam Deck, ROG Ally o Ally X, Legion Go o MSI Claw le impostazioni consigliate sono più leggere (3D a 2x, o 1x con una grafica debole, niente MSAA, frequenza dei fotogrammi Originale, thread di lavoro attivi, schermo intero sullo schermo del dispositivo); il registro nomina il dispositivo trovato. Le impostazioni scelte da te restano come sono.
- Quando il computer non riesce a mantenere il gioco a piena velocità per mezzo minuto (senza contare l'avanzamento veloce, le pause, i caricamenti e il primo minuto), il gioco lo dice una volta per avvio: la musica viene allora allungata. Il suo pulsante Usa impostazioni più leggere mostra quali impostazioni cambierebbe e le cambia solo dopo il tuo sì, senza riavvio (thread di lavoro al prossimo avvio). Impostazioni, Grafica, Avviso quando il gioco è lento lo disattiva. Esc o il tasto Guide di un controller mette in pausa il gioco e permette di scegliere i suoi pulsanti con le frecce o la croce direzionale (Invio o A conferma, Esc o B chiude).
- Backup del salvataggio: prima che il gioco sovrascriva il tuo salvataggio, quello vecchio viene tenuto con data e ora. Backup... nella pagina Gioca mostra gli ultimi dieci del gioco scelto (l'originale e ogni mod hanno i propri), con nome, livello e tempo di gioco, e ne ripristina uno dopo una conferma; il salvataggio di quel momento viene prima conservato. Non mentre il gioco è in esecuzione.
- Screenshot: F4 salva l'immagine della finestra così com'è mostrata, come file PNG con data e ora nel nome, nella cartella screenshots dei tuoi dati, e mostra Immagine salvata. Il tasto (o un pulsante del controller) si cambia in Impostazioni, Comandi, dove un pulsante apre anche la cartella.
- Registra un video: F8 avvia un video della finestra con l'audio del gioco, di nuovo F8 lo salva nella cartella dei video (un file WebM che Discord e i browser riproducono), e un messaggio apre la cartella. Un punto rosso indica la registrazione; qualità e durata massima (5 minuti) sono in Impostazioni, Video, e il tasto si cambia in Impostazioni, Comandi.
- Il compilatore (circa 95 MB) e, su Windows senza Python, Python vengono scaricati una volta e tenuti; la preparazione successiva non scarica nulla.
- Silver Dusk 0.2.15: con l'opzione di apertura dopo la fine attiva, la Muraglia Infinita è in pieno giorno dopo i titoli di coda, senza fulmini né incontri casuali; il mare davanti è libero dal ghiaccio.

## Migliorato

- Primo avvio: una breve pagina prima dell'installazione chiede come mostrare il gioco, in finestra o a schermo intero (la finestra è proposta su un desktop, lo schermo intero solo su un portatile da gioco), e la qualità, Bella, Bilanciata o Veloce (proposta in base alla scheda grafica e al dispositivo trovato). Un desktop non parte più a schermo intero la prima volta. Entrambi si cambiano più tardi nelle Impostazioni; un file di impostazioni esistente non viene mai modificato da questo.
- I pulsanti del controller sono mostrati come stampati sul tuo controller: A, B, X e Y su Xbox e sulla maggior parte dei controller, le quattro forme su PlayStation, la disposizione Nintendo (A a destra, B in basso) e quella dello Steam Deck, in Impostazioni, Comandi e nei suggerimenti del launcher. I simboli li disegna Silver Dawn stesso. Se l'ultimo usato è un controller, il suggerimento del launcher nomina il suo pulsante Start, che ora apre le impostazioni come Esc; con la tastiera restano i nomi dei tasti come prima.
- Sfondi levigati (Impostazioni, Grafica, attivo di serie): cieli, paesaggi lontani, terreno e sfondi delle battaglie non mostrano più grossi blocchi ad alta risoluzione 3D. Vengono resi quattro volte più grandi e lisci mentre il gioco gira, dalla tua ROM; personaggi, testo e menu restano come sono.
- Le copie dei salvataggi prima di un aggiornamento includono i nemici affrontati e i record di allenamento, prendono il nome della versione da cui si aggiorna e si tengono solo le ultime 10.
- Errori e avvisi (un salvataggio che non si può leggere o scrivere, il gioco che si ferma, la domanda prima di uscire senza aver salvato) ora compaiono nello stile di Silver Dawn, dentro la sua finestra: una scheda di pergamena sul gioco oscurato, da usare con mouse, tastiera o controller, senza uscire dallo schermo intero. Quando il gioco si ferma, la scheda offre Segnala un problema e Apri la cartella dei registri.

## Corretto

- Una nota lunga in fondo alla finestra del gioco (come quella sulle impostazioni scelte per questo computer) ora va a capo su più righe invece di uscire dal bordo della finestra.
- Una mod che cambia solo dati non condivide più il salvataggio dell'originale: ne ha uno suo, creato la prima volta come copia, e quello dell'originale resta com'è.
- Il contatore dei Djinn nella colonna laterale e il tracciamento dei Djinn del menu non contavano i Djinn che arrivano con un membro che si unisce al gruppo (quelli di Rief, Amiti, Eoleo, Sveta e Himi): ora contano tutti i Djinn del gruppo, come il menu dei Djinn del gioco, allo stesso modo con entrambe le versioni.
