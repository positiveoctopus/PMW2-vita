# Come caricare questo progetto sul tuo GitHub

Questo archivio (`PMW2-vita-github-export.zip`) contiene già l'intero repository Git pulito, con tutta la cronologia dei commit, il branch `claude/pmw2-port` aggiornato fino alla **Build 5** e **nessun file commerciale** del gioco.

## Opzione A — Da terminale (Windows PowerShell, macOS o Linux)

1. Crea un nuovo repository **vuoto** sul tuo account GitHub (senza README, senza `.gitignore`, senza licenza), ad esempio `PMW2-vita`.
2. Estrai `PMW2-vita-github-export.zip` in una cartella (es. `PMW2-vita`).
3. Apri il terminale dentro quella cartella ed esegui questi 3 comandi (sostituendo `TUO-UTENTE` col tuo username GitHub):

```bash
git remote set-url origin https://github.com/TUO-UTENTE/PMW2-vita.git
git push -u origin claude/pmw2-port
```

## Opzione B — Con GitHub Desktop (senza terminale)

1. Estrai `PMW2-vita-github-export.zip` sul tuo PC.
2. Apri **GitHub Desktop** -> **File** -> **Add local repository...** -> seleziona la cartella estratta.
3. Cambia il remote su un tuo nuovo repository GitHub (menu **Repository** -> **Repository settings** -> **Remote**) e clicca **Publish branch** / **Push origin**.

## Come continuare il lavoro con un altro agente IA

1. Apri la repository su **Claude Code**, **Codex**, **Cursor**, **Gemini CLI** o **GitHub Copilot** (oppure collegala direttamente dal tuo repository GitHub).
2. Apri il file `AGENT_HANDOFF_PROMPT.md` presente nella cartella principale, copia il prompt dentro il blocco di testo e incollalo come primo messaggio all'agente.
3. Ricorda che sul PC/ambiente dove compili ti serviranno VitaSDK e i file originali della tua copia PC di Pac-Man World 2 messi nella cartella locale `game/data/` (ignorata da Git).
