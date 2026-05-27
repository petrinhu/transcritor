# ADR-0002: Chave-mestra do banco no keystore do SO (não em QSettings)

- **Status:** Aceito
- **Data:** 2026-05-27
- **Decisores:** Petrus (criador do projeto)
- **Contexto técnico:** ID-169 (achado CRÍTICO da auditoria 2026-05-27)

## Contexto

A chave-mestra do banco (`SK::kBackupChave`) — chave AES de 32B aleatória usada
como senha do Argon2id que deriva a KEK — era gravada em **QSettings texto claro**
(`~/.config/.../*.conf`). Quem lê o arquivo deriva a KEK → decifra a DEK → decifra
todos os segmentos médicos. Argon2id/AES-256-GCM tornam-se teatro: o KDF só protege
senha humana de baixa entropia, não uma chave de 256 bits guardada ao lado do dado.

Threat model (single-user clínico, LGPD, Fedora 43 + KDE Plasma 6 Wayland): a ameaça
dominante é **Information Disclosure** por leitura de arquivos do usuário (sync/backup
acidental, segundo app, ferramenta de suporte, disco em repouso sem LUKS). O repo de
desenvolvimento vive em `~/IDrive` (pasta de sync de nuvem) — embora o `.conf` esteja
hoje em `/home` (LUKS), mover a chave pro keystore **descorrelaciona chave e dado**:
mesmo que um `.db` vaze pro repo/nuvem, falta a senha.

## Decisão

1. A chave-mestra passa a residir no **keystore do SO** (Secret Service / KWallet),
   destrancado pela sessão de login — **Opção A** do design. Não fazer "senha do
   usuário sem recuperação" (Opção B): perder prontuário = dano LGPD/clínico real
   (dever de guarda). O port é desenhado para evoluir a híbrido (Opção C) sem
   refatorar os call sites.
2. **Backend: QtKeychain (qt6keychain)** — abstrai Secret Service e KWallet (o
   sistema tem ambos vivos). `find_package` com fallback `FetchContent` pinado.
   Descartados: libsecret (atrito C/GObject) e KWallet-DBus-nativo (lock-in KDE).
3. **Port `IArmazenamentoSeguro`** (Foundation) — interface pura (ADR-0001 §4, pull
   síncrono), 4 métodos, `std::expected<…, ErroArmazenamento>`. O erro distingue
   **"não existe"** (`optional` vazio) de **"indisponível/bloqueado"** (`unexpected`)
   — fail-secure por tipo.
4. **Migração** (ID-169): mover o **byte-exato** da chave de QSettings → keystore
   (KEK invariante — a senha do Argon2id não pode mudar, senão o banco existente
   fica ilegível). Read-after-write antes de apagar o QSettings; idempotente; se o
   keyring está indisponível, **não gera chave nova** (usa legado somente-leitura ou
   aborta). Lógica em `ChaveMestra::resolver`.

## Consequências

**Positivas:** elimina o vetor dominante (segredo em arquivo de texto) sem mudar UX
e sem risco de perda de dados; descorrelaciona chave e `.db` (proteção mesmo se o
banco vazar pra nuvem); centraliza a leitura da chave (hoje espalhada em 4 call sites).

**Custo aceito:** dependência QtKeychain (FetchContent pinado, alinhado a build
reproduzível — ID-03); backend real exige sessão D-Bus + wallet (testes usam fake;
real é `QSKIP` headless).

**Riscos residuais (documentados):** root/kernel; malware userspace com wallet
destrancado (lê via Secret Service); cópia da chave em RAM com app ativa; resíduo do
valor antigo em blocos livres do FS pós-`QSettings::remove` (mitigado por LUKS). LUKS
permanece pré-requisito documentado.

## Alternativas consideradas

- **Senha do usuário sem chave em repouso (B).** Mais forte, mas "esqueci a senha" =
  prontuário destruído. Rejeitada sem mecanismo de recuperação robusto.
- **Híbrido (C).** Evolução futura (senha destranca + cache no keystore). O port já
  suporta; fora de escopo do ID-169.
- **Manter em QSettings (status quo).** É o bug. Rejeitada.

## Reversibilidade

A migração é one-way na prática (chave sai do QSettings). Mas o **valor** da chave é
preservado, então reverter = reler do keystore e regravar no QSettings (script
trivial). O contrato `IArmazenamentoSeguro` é two-way (trocar backend não afeta
consumidores).
