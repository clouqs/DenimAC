# DenimAC — AssaultCube 1.3.0.2 su DMA

Port DMA di [assaultCube-internal](https://github.com/clouqs/assaultCube-internal) (AssaultMe): ESP e radar, aim, modificatori, menu sul PC DMA e uscita per fuser HDMI. Il gioco gira sul PC di gioco, l'applicazione sul PC DMA (FPGA + MemProcFS / LeechCore).

**Solo partite locali e con bot.** Se il gioco è collegato a un server remoto l'applicazione non legge i giocatori e non applica niente.

## Uso

1. Sul PC di gioco avvia AssaultCube 1.3.0.2 (x86) e una partita con i bot. Altre versioni vengono rifiutate.
2. Sul PC DMA chiudi le altre applicazioni che usano la scheda, poi esegui `bin\AssaultCube-DMA.exe` (tieni accanto la cartella `runtime`).
3. **Insert** mostra o nasconde il menu. `Esc` chiude l'overlay a schermo intero.
4. All'avvio è tutto in sola lettura: aim e modificatori agiscono solo con **Allow DMA writes to the game**. Spegnendolo (o chiudendo) i valori originali vengono ripristinati.

I tasti (mira, salto) vengono letti dal gioco, quindi vanno premuti sul PC di gioco. I profili usano le stesse chiavi di `AssaultMe.ini`.

Opzioni: `--no-overlay`, `--device <dispositivo LeechCore>`, `--diagnostic <file di log>` (controllo in sola lettura).

## Compilazione

Windows, MinGW e Ninja:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build
```

La build MSVC non è stata provata.

## Test

- `core_tests` (memoria simulata, 98 controlli): superati.
- `live_test <cartella AssaultCube> <home vuota> <output>`: avvia il gioco vero su un desktop nascosto e usa `ReadProcessMemory` al posto della DMA. **Attenzione: il gioco cattura il mouse e il cursore resta inutilizzabile finché il test gira.**
  - Verificati dal vivo: riconoscimento della versione, lettura di giocatori e tasti, aim (errore 0,000°), salute, munizioni, arma, FOV, velocità di gioco, noclip, salto, ripristino dei valori, ESP disegnato.
  - La prova finale di salvataggio e ritorno alla posizione è stata riscritta e non completata. Spegnendo il noclip in alto si può restare incastrati nella mappa.
- **Mai provato con la scheda DMA**, né in lettura né in scrittura. L'overlay sul fuser e il menu non sono stati controllati a video.

## Licenze di terzi

Dear ImGui (MIT, `imgui/LICENSE.txt`), MemProcFS (AGPL-3.0), LeechCore (GPL-3.0) e le DLL in `runtime/` con le rispettive licenze.
