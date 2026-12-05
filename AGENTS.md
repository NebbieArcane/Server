# Linee guida — NebbieArcane/Server (vincolanti)

## Ruolo di questo repo

Base MUD / myst per lo sviluppo sul VPS di test.
Branch di lavoro tipico: **`feature/comandi-immortali`**.

UI del portale: repo separato **`NebbieArcane/edit-portal`** (`edit-portal-refactor`).
Orchestrazione runtime: `~/scripts/nebbie-stack.sh` (non in questo repo).

## Push remoto — blocco assoluto

**Nessun** `git push` su **`NebbieArcane/Server`** (ne' altri `NebbieArcane/*`) senza autorizzazione **esplicita in chat** che nomina questo repo.

Non aprire branch nuovi senza ok esplicito.

### Portale — chiedere sempre la destinazione

Prima di push legati al portale (anche correzioni myst per cambiamenti UI), **chiedere esplicitamente**:

- `NebbieArcane/edit-portal` / `edit-portal-refactor`, oppure
- `NebbieArcane/Server` / `feature/comandi-immortali`

Se tocca entrambi, chiedere per ciascuno. Non assumere.

## Locale VPS (non committare)

- `docker-compose.override.yml` — gia' in `.gitignore` (8090, `EDIT_API_BIND`, volume MySQL, porte)
- Secret: `~/.config/nebbie/edit-api-vps.env` (test personale ≠ produzione)

## Stack

| Componente | Path |
|------------|------|
| Myst / compose | questo repo |
| UI | `~/NebbieArcane/edit-portal` |
| Comandi | `~/scripts/nebbie-stack.sh` |
