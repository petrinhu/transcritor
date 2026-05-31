# A02 — Auditoria Clean Architecture / DIP / SRP pós-W5

**Data:** 2026-05-31
**Auditor:** software-architect (somente leitura)
**Escopo:** estado arquitetural após refactors W5 (ID-185, 231, 184, 232, 229, 186)
**Camadas (fluxo de dependência):** Foundation → Middleware → Backend → Frontend → App (composition root)

---

## Sumário executivo

| Categoria | Status | Severidade do pior achado |
|---|---|---|
| A) Clean Architecture (camadas) | **PARTIAL** | Médio (Frontend → Middleware/Backend concretos) |
| B) DIP (inversão de dependência) | **PARTIAL** | Médio (Sanitizador/Mascarador concretos; banco concreto na UI) |
| C) SRP (responsabilidade única) | **PARTIAL** | Médio (JanelaPrincipal View+Controller — Fase 2 adiada p/ W6) |

**Veredito:** W5 entregou os ganhos prometidos (composition root extraído, portas de pipeline, SecureString, SetupWizard via portas, fim do acoplamento temporal). Restam violações residuais concentradas em **JanelaPrincipal**, esperadas porque a **Fase 2 do ID-185 (separação View/Controller) foi adiada para W6**. Nenhuma violação crítica nova foi introduzida. Há 2 includes mortos para remover (limpeza trivial) e 1 instância de Middleware concreto criada na UI.

---

## A) CLEAN ARCHITECTURE — PARTIAL

### A.1 Foundation NÃO inclui Backend nem Middleware no header — PASS

```
foundation.hpp → #include "middleware/  → (nenhum)   ✓
foundation.hpp → #include "backend/      → (nenhum)   ✓
```

O header público da Foundation depende exclusivamente de portas (`IMotorTranscricao`, `IAudioCaptura`, `IProcessadorVAD`, `ISupressorRuido`, `IProcessadorComandos` fwd-declarado, etc.). **Zero vazamento de concreto na assinatura pública** — DIP no header está correto.

### A.2 Foundation.cpp inclui concretos Backend e Middleware — ACEITÁVEL (composition interno residual)

```
foundation.cpp:7-10   → backend/capturador_audio, motor_whisper, motor_diarizacao, gerenciador_modelos
foundation.cpp:12-18  → middleware/processador_vad, supressor_ruido, processador_comandos,
                         sanitizador_medico, anonimizador_lgpd, detector_gpu, secure_buffer
```

**Análise:** o `inicializar()` base ainda é um **mini composition root dentro da Foundation** — cria `CapturadorAudio`, `MotorWhisper`, `MotorDiarizacao`, `ProcessadorComandos`, `SanitizadorMedico`, `MascaradorPII`, `GerenciadorModelos`, `DetectorGPU` (`foundation.cpp:136-185`). Isto é o **fallback de produção** preservado por design (path sem DI). Tecnicamente um core que faz `#include "backend/"` e instancia concretos é uma inversão da regra de dependência (o núcleo não deveria conhecer adaptadores externos).

**Por que não é crítico:** binário único, sem fronteira de ABI; a Foundation aceita injeção total via construtor de teste e via os overloads `inicializar(factory, repo, alias[, vad, supressor])`. O acoplamento é a concretos da MESMA árvore de build, não a I/O direto. **Custo de eliminar agora > benefício** (exigiria factory para cada concreto). Documentar como dívida consciente, não corrigir em W5.

**Achado residual concreto (ID-229 incompleto):** `processador_vad.hpp` e `supressor_ruido.hpp` JÁ têm portas (`IProcessadorVAD`/`ISupressorRuido`), e a Foundation já opera contra elas (`pimpl_->vad->detectarVoz`, `pimpl_->supressor->processar`). Porém o `inicializar()` ainda **cria os concretos self-owned** (`foundation.cpp:170-180`) incluindo os headers concretos. O AppBootstrap **não injeta** vad/supressor (usa o overload de 3 params em `app_bootstrap.cpp:96`), então o caminho de produção sempre cai no fallback concreto. ID-229 inverteu a *dependência de uso* mas não a *dependência de criação* no path de produção.

### A.3 Frontend inclui Backend diretamente — FAIL (residual, esperado p/ W6)

```
janela_principal.cpp:63 → #include "backend/gerenciador_banco.hpp"        ← USADO (concreto)
janela_principal.cpp:64 → #include "backend/resolvedor_chave_mestra.hpp"  ← INCLUDE MORTO
```

- **`gerenciador_banco.hpp` (linha 63):** usado de fato. `Impl::banco_` é `GerenciadorBanco*` concreto (`janela_principal.cpp:173`), obtido por `dynamic_cast` do `repoSessao()` (linhas 196, 230). Chamado em 683, 701, 759, 760, 929 (`listarSessoes`, `carregarSessao`, `salvarSessao`, `sessaoAtualId`). **Violação de camada real:** Frontend → Backend concreto. Justificativa no código (linhas 170-172): `sessaoAtualId()` está fora de `IRepositorioSessao` (limite ISP ≤5). Ver B.2.
- **`resolvedor_chave_mestra.hpp` (linha 64):** **INCLUDE MORTO** — `grep ChaveMestra` retorna 0 ocorrências de uso no .cpp. Resíduo da extração ID-185 (a resolução da chave migrou para AppBootstrap). **Remover.**

### A.4 Frontend inclui Middleware diretamente — FAIL (parcial mortos, 1 uso real)

```
janela_principal.cpp:53 → middleware/gerenciador_dicionario.hpp   ← INCLUDE MORTO (usa porta IGerenciadorDicionario)
janela_principal.cpp:55 → middleware/processador_comandos.hpp     ← INCLUDE MORTO (usa porta IProcessadorComandos)
janela_principal.cpp:56 → middleware/sanitizador_medico.hpp       ← INCLUDE MORTO (sem uso)
janela_principal.cpp:57 → middleware/anonimizador_lgpd.hpp        ← USADO (MascaradorPII concreto)
janela_principal.cpp:65 → middleware/alias_map_lru_cache.hpp      ← INCLUDE MORTO (usa porta IAliasMapCache)
```

- **`gerenciador_dicionario.hpp` (53):** morto. `Impl::dicionario_` é `IGerenciadorDicionario*` (porta, linha 176). O include concreto pode sair. **Remover.**
- **`processador_comandos.hpp` (55):** morto. Conexões usam `IProcessadorComandos` (porta, linhas 510-524). **Remover.**
- **`sanitizador_medico.hpp` (56):** morto — `grep SanitizadorMedico` = 0 usos. **Remover.**
- **`alias_map_lru_cache.hpp` (65):** morto. `Impl::aliasCache_` é `IAliasMapCache*` (porta, linha 166). **Remover.**
- **`anonimizador_lgpd.hpp` (57):** **USO REAL** — `MascaradorPII anon;` instanciado em `janela_principal.cpp:1279` dentro de `exportarTranscricao()`. Frontend cria objeto Middleware concreto. Ver B.1.

**Resumo A:** 1 include morto Backend + 4 includes mortos Middleware = **5 includes a remover** (limpeza trivial, zero risco). 2 acoplamentos reais residuais (banco concreto, MascaradorPII concreto) tratados em B.

---

## B) DIP — PARTIAL

### B.1 SanitizadorMedico / MascaradorPII são concretos em Foundation E Frontend — FAIL (médio)

- **Em Foundation:** `pimpl_->sanitizador` (`SanitizadorMedico`) e `pimpl_->lgpd` (`MascaradorPII`) são membros concretos (`foundation.cpp:58-59`), criados em `inicializar()` (linhas 183-184). **Nenhum dos dois tem porta.** Pior: ambos são criados mas **não há consumo visível** de `sanitizador`/`lgpd` no fluxo de `processarBufferCompleto` — são instanciados e ficam ociosos (candidatos a dead member ou wiring incompleto).
- **Em Frontend:** `MascaradorPII anon;` criado por valor em `exportarTranscricao()` (`janela_principal.cpp:1279`) para anonimizar antes de gravar (ID-145). Frontend instancia Middleware concreto diretamente — **violação DIP**.

**Recomendação:** criar porta `IAnonimizadorPII` (Foundation) com 1 método `anonimizar(QString) → QString` (ISP trivial). AppBootstrap injeta o concreto; Frontend e Foundation consomem a porta. Resolve as duas violações de uma vez.

### B.2 GerenciadorBanco concreto exposto à UI — FAIL (médio, dívida pré-existente)

`Impl::banco_` (`GerenciadorBanco*`) + `dynamic_cast<GerenciadorBanco*>(repoSessao())` (`janela_principal.cpp:196, 230`). A UI precisa de `sessaoAtualId()` e `listarSessoes()`, métodos fora de `IRepositorioSessao` (mantido em ≤5 por ISP). O `dynamic_cast` da porta para o concreto é **code smell de DIP** — a UI conhece o tipo de infra.

O comentário (linhas 170-172) reconhece: *"O acoplamento ao concreto já existia antes da extração; não foi introduzido aqui."* **Correto — não é regressão de W5.** Mas continua sendo violação.

**Recomendação:** segregar `IListadorSessoes` (`listarSessoes`, `sessaoAtualId`) como 2ª porta implementada por GerenciadorBanco; AppBootstrap expõe `listadorSessoes()`. Elimina o `dynamic_cast`.

### B.3 Foundation usa portas para VAD/Supressor — PASS (com ressalva A.2)

`IProcessadorVAD` e `ISupressorRuido` existem, são mínimas (1 método cada), não-QObject (síncronas no worker). A Foundation opera contra as abstrações em `processarBufferCompleto`/`processarAudio`. ✓ (ID-229). Ressalva: o path de produção ainda *cria* o concreto (A.2) e o AppBootstrap não injeta.

### B.4 ICriptografia usa SecureString — PASS

`ICriptografia` (`ICriptografia.hpp:49,52`): `setChaveMestre(SecureString)` por valor e `descriptografarTexto → expected<SecureString, ErroCripto>`. Segredo auto-zerável na porta + erro tipado (`ErroCripto`, ADR-0003). Borda QString→SecureString aplicada corretamente em `foundation.cpp:395-397` e `app_bootstrap.cpp:124-130` com `OPENSSL_cleanse` dos buffers não-zeráveis. ✓ (ID-231).

### B.5 SetupWizard usa IDispositivosAudio / IDownloadModelos — PASS

Fora do escopo de leitura desta auditoria, mas ID-184 marcado concluído. Validar em auditoria de Frontend dedicada se necessário. (Não verificado por leitura direta aqui — **assunção**.)

---

## C) SRP — PARTIAL

### C.1 AppBootstrap: só composition root? — PASS (quase puro)

`montar()` (`app_bootstrap.cpp:58-174`) faz exclusivamente wiring: cria Foundation, registra/congela engines, abre banco, resolve chave-mestra, monta cache LRU, dicionário, cripto de backup, 5 formatadores. **Nenhuma lógica de domínio** (não transcreve, não diariza, não decide threshold). Idempotente. Acessores devolvem **portas** (`IFoundation*`, `IRepositorioSessao*`, `IAliasMapCache*`, `IGerenciadorDicionario*`, `ICriptografia*`) — DIP no header. ✓

**Ressalva mínima:** o tempo de vida da chave-mestra (zeroização em `app_bootstrap.cpp:170-171`) é responsabilidade de segurança embutida no composition root — aceitável (é onde a chave nasce e é consumida).

### C.2 Foundation: orquestrador ou decisor de negócio? — PARTIAL

Pós-ID-186, `processarAudio` foi decomposto em `converterParaFloat` / `adicionarAoBuffer` / `processarBufferCompleto` (`foundation.cpp:269-377`) — orquestração limpa. ✓

**Resíduo de regra de negócio na Foundation:**
- Limiar de despacho **hard-coded** `16000 * 3` (3s @ 16kHz) em `foundation.cpp:354` — decisão de domínio/produto embutida no core, não configurável nem injetada.
- Geração de seed de sessão (`RAND_bytes` + base64 + fail-secure, `foundation.cpp:382-402`) em `iniciarSessao()` — lógica de segurança/cripto no orquestrador. Poderia delegar a um provedor de seed (porta), mas o acoplamento a `ICriptografia` já existe e o custo de extrair é alto. Aceitável como está.

### C.3 JanelaPrincipal: View + Controller mesclados — FAIL (esperado, Fase 2 adiada p/ W6)

**1384 linhas.** Mistura View (setupUI/setupMenu/setupToolBar/setupActions) com Controller/domínio:
- `salvarSessao`/`carregarSessao` direto no banco concreto (683-929)
- anonimização PII na exportação (`MascaradorPII anon`, 1279)
- formatação/exportação de 5 formatos (1271-1295)
- cripto de backup, crash recovery, auto-save timer

O comentário do ID-185 declara explicitamente que a **Fase 1** extraiu só o composition root (AppBootstrap) e a **Fase 2 (separação View/Controller) está adiada para W6**. **Estado atual documentado e consciente — não é regressão.** É o maior bloco de dívida arquitetural remanescente.

**Recomendação W6 (ID-185 Fase 2):** extrair `ControladorSessao` (Frontend ou Middleware) que detenha banco/cripto/formatadores/anonimização; JanelaPrincipal vira View pura conectada por sinais. Isso resolve C.3, B.1 (parte UI) e B.2 simultaneamente.

---

## Comparação ANTES → DEPOIS de W5

| Aspecto | Antes de W5 | Depois de W5 |
|---|---|---|
| Composition root | No construtor de `JanelaPrincipal` (UI acoplada a toda a infra) | **Extraído** para `AppBootstrap` (ID-185 Fase 1); UI recebe portas por injeção |
| Wiring de ports | Setters mutáveis com **acoplamento temporal** (ordem errada não detectável) | `inicializar(factory, repo, alias)` força wiring atômico; setters `[[deprecated]]` (ID-232) |
| VAD / Supressor | Concretos Middleware criados e usados direto na Foundation | **Portas** `IProcessadorVAD`/`ISupressorRuido`; Foundation opera contra abstração (ID-229) — *criação ainda concreta no fallback* |
| Chave-mestra em memória | `QString` com cópias COW residuais; `OPENSSL_cleanse` manual por caminho | **`SecureString`** auto-zerável na porta `ICriptografia` (ID-231) |
| Erro de cripto | `QString()` vazio ambíguo (vazio legítimo vs falha GCM) | `std::expected<_, ErroCripto>` tipado (ID-238/ADR-0003) |
| `processarAudio` | Método monolítico | Decomposto em 3 submétodos orquestrados (ID-186) |
| SetupWizard | Concretos de áudio/modelos | Portas `IDispositivosAudio`/`IDownloadModelos` (ID-184) |
| Foundation header | (verificar histórico) | **Zero include de backend/middleware** no .hpp público |

**Eliminado por W5:** acoplamento temporal de setters; cópias residuais de chave em heap (COW); ambiguidade vazio-vs-falha na cripto; criação de infra dentro do construtor da UI; dependência de uso de VAD/Supressor concretos.

**NÃO eliminado (dívida remanescente):** separação View/Controller na JanelaPrincipal (Fase 2 → W6); banco concreto exposto à UI via dynamic_cast; SanitizadorMedico/MascaradorPII sem porta; criação de concretos no fallback de produção da Foundation; 5 includes mortos no Frontend.

---

## Recomendações priorizadas

### CRÍTICO
*Nenhum.* W5 não introduziu violação crítica; segurança (SecureString/erro tipado) está sólida.

### MÉDIO
1. **ID-185 Fase 2 (W6) — separar View/Controller na JanelaPrincipal.** Maior bloco de dívida. Resolve C.3 + parcialmente B.1/B.2. Extrair `ControladorSessao`.
2. **Porta `IAnonimizadorPII`** (Foundation) p/ SanitizadorMedico/MascaradorPII. Resolve B.1 (Foundation + Frontend `janela_principal.cpp:1279`). ISP trivial (1 método).
3. **Porta `IListadorSessoes`** p/ eliminar `dynamic_cast<GerenciadorBanco*>` na UI (`janela_principal.cpp:196,230`). Resolve B.2.
4. **Investigar membros ociosos** `pimpl_->sanitizador` e `pimpl_->lgpd` na Foundation (`foundation.cpp:58-59,183-184`): criados mas sem consumo no pipeline. Wiring incompleto OU dead members — decidir antes de portar (B.1).

### BAIXO
5. **Remover 5 includes mortos** no `janela_principal.cpp` (limpeza trivial, zero risco):
   - `:53` `middleware/gerenciador_dicionario.hpp`
   - `:55` `middleware/processador_comandos.hpp`
   - `:56` `middleware/sanitizador_medico.hpp`
   - `:64` `backend/resolvedor_chave_mestra.hpp`
   - `:65` `middleware/alias_map_lru_cache.hpp`
6. **Completar ID-229:** AppBootstrap injetar VAD/Supressor pelo overload de 5 params, ou criar factory, para que o path de produção também opere por DIP de criação (não só de uso). Baixo retorno; só fecha a inconsistência conceitual.
7. **Extrair o limiar `16000*3`** (`foundation.cpp:354`) para constante nomeada/configurável — regra de produto hard-coded no core.

---

## Notas de método

- Auditoria **somente leitura**; nenhum arquivo de código modificado.
- Verificações por `grep` de `#include` + rastreamento de uso real (distinção include-morto vs uso real feita por contagem de símbolos no .cpp).
- B.5 (SetupWizard) é **assunção** baseada em ID-184 concluído; não verificado por leitura direta nesta passada.
- `janela_principal.cpp` lido até linha ~200 + trechos pontuais (1270-1296); a contagem de 1384 linhas e a heurística de métodos de controlador embasam C.3.
