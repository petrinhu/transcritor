# A09 — Auditoria Arquitetural por Camada (Front / Mid / Back / Foundation)

**Data:** 2026-05-31
**Onda:** W5 (pós ID-185/229/232/186)
**Auditor:** software-architect
**Escopo:** mapear o fluxo de dependências entre camadas e identificar violações de direção (`#include` apontando para cima).
**Método:** `grep -rn` sobre `include/` e `src/` (somente leitura, sem alteração de código). Comparação `git show 773ea18` (último commit W4) vs. working tree (W5).

---

## Modelo de camadas (fluxo de dependência permitido)

```
        App (composition root)  ── conhece TODOS os concretos (legítimo)
                  │
                  ▼
            Frontend (UI)  ── pode usar portas de qualquer camada abaixo
                  │
        ┌─────────┼─────────┐
        ▼         ▼         ▼
    Middleware  Backend   Utils
        └─────────┼─────────┘
                  ▼
            Foundation (Core)  ── NÃO depende de ninguém acima (só portas próprias + utils)
```

Regra de ouro: o `#include` só pode apontar para **baixo** ou **lateral para utils**. Apontar para cima é violação de direção de dependência (Clean Arch / DIP).

---

## Tabela-resumo

| Camada | Inclui camada acima? | Violações (file:line) | Status |
|---|---|---|---|
| **Foundation** | SIM — Backend + Middleware | `src/foundation/foundation.cpp` (11 includes: 7-18) | **FAIL** (violação conhecida, mitigada por DIP em runtime) |
| **Middleware** | NÃO | — | **PASS** |
| **Backend** | NÃO | — | **PASS** |
| **Frontend → Backend concreto** | SIM (3 sites) | `doctor_lock.cpp:3`, `setup_wizard.cpp:3-4` | **WARN** (residual aceito) |
| **Frontend (janela_principal)** | SIM (2 sites) | `janela_principal.cpp:63-64` | **WARN** (residual aceito, ISP-justificado) |
| **App (app_bootstrap)** | SIM — todos os concretos | 24+ includes (`src/app/app_bootstrap.cpp`) | **PASS** (é o composition root; obrigação dele) |

---

## 1. Foundation → camadas acima — **FAIL**

### Fatos (grep)
`include/foundation/` está **limpo** (`foundation.hpp` inclui apenas portas `I*.hpp` próprias + Qt + std). A violação está somente no `.cpp`:

```
src/foundation/foundation.cpp:7   #include "backend/capturador_audio.hpp"
src/foundation/foundation.cpp:8   #include "backend/motor_whisper.hpp"
src/foundation/foundation.cpp:9   #include "backend/motor_diarizacao.hpp"
src/foundation/foundation.cpp:10  #include "backend/gerenciador_modelos.hpp"
src/foundation/foundation.cpp:12  #include "middleware/processador_vad.hpp"
src/foundation/foundation.cpp:13  #include "middleware/supressor_ruido.hpp"
src/foundation/foundation.cpp:14  #include "middleware/processador_comandos.hpp"
src/foundation/foundation.cpp:15  #include "middleware/sanitizador_medico.hpp"
src/foundation/foundation.cpp:16  #include "middleware/anonimizador_lgpd.hpp"
src/foundation/foundation.cpp:17  #include "middleware/detector_gpu.hpp"
src/foundation/foundation.cpp:18  #include "middleware/secure_buffer.hpp"
```
Total: **11 includes acima** (4 Backend + 7 Middleware).

### Diagnóstico — violação REAL, não residual cosmética
A causa é o overload **`Foundation::inicializar()` sem parâmetros** (linhas 133-217), que faz `make_unique` dos concretos como **default-factory hardcoded**:

```cpp
if (!pimpl_->capturador)  pimpl_->capturador = std::make_unique<CapturadorAudio>(this);   // L137
if (!pimpl_->motor)       pimpl_->motor      = std::make_unique<MotorWhisper>();           // L156
                          pimpl_->diarizacao = std::make_unique<MotorDiarizacao>();        // L160
                          pimpl_->comandos   = std::make_unique<ProcessadorComandos>(this);// L182
                          pimpl_->sanitizador= std::make_unique<SanitizadorMedico>();      // L183
                          pimpl_->lgpd       = std::make_unique<MascaradorPII>();          // L184
                          pimpl_->gerenciadorModelos = std::make_unique<GerenciadorModelos>(this); // L185
                          // VAD/Supressor idem (L171, L177)
```

Isto é o anti-pattern **default-factory dentro do Core**: a Foundation (camada mais baixa) constrói tipos das camadas Backend/Middleware (camadas mais altas). O `#include` apontando para cima é o sintoma; a construção dos concretos é a causa.

### Atenuante (por que NÃO é um distributed-monolith / acoplamento total)
A direção de dependência em **runtime** está invertida corretamente via DIP:
- `foundation.hpp` expõe **apenas portas** (`IMotorTranscricao`, `IAudioCaptura`, `IProcessadorVAD`, `ISupressorRuido`, `IEngineFactory`, …). Nenhum consumidor (Frontend, App) enxerga concreto via Foundation.
- Os campos do `Impl` são `unique_ptr<Porta>`, não `unique_ptr<Concreto>`.
- Os overloads **`inicializar(deps…)`** (ID-232 L221, ID-229 L247) permitem **injetar** factory/VAD/supressor — os `if (!pimpl_->x)` preservam o que foi injetado. Em testes, mocks são injetados e os concretos nunca são tocados.

Ou seja: o acoplamento é de **compilação** (o `.cpp` da Foundation linka contra Backend/Middleware), não de **design de API**. Resolver = mover a default-factory para fora (uma `EngineFactory`/`PipelineFactory` no App ou Backend que a Foundation receba sempre por injeção), deixando `inicializar()` sem fallback hardcoded.

### Impacto de W5
W5 **introduziu** o aparato de injeção (ID-232 `inicializar(deps)`, ID-229 estágios VAD/Supressor injetáveis, ID-185 AppBootstrap), reduzindo o acoplamento de *obrigatório* para *fallback default*. **Não eliminou** os 11 includes porque o overload zero-args ainda contém os `make_unique`. É melhoria parcial: o caminho de produção/teste já pode rodar 100% por injeção, mas o Core ainda compila contra as camadas de cima.

### Recomendação
Registrar como item de dívida (sugerido **ID novo**: "Foundation default-factory → extrair para `IPipelineFactory` injetada; remover 11 includes upward de foundation.cpp"). One-way? Não — **two-way door**: é refactor mecânico de construção, sem mudança de contrato público (a API por portas já existe). Prioridade média (não bloqueia release; é pureza arquitetural).

---

## 2. Middleware → Backend/Frontend — **PASS**

`grep` retornou vazio (exit 1). Nenhum `#include` de `backend/` ou `frontend/` em `include/middleware/` ou `src/middleware/` (excluindo testes). Middleware depende corretamente só de Foundation (portas) + utils. Conforme.

---

## 3. Backend → Frontend — **PASS**

`grep` retornou vazio (exit 1). Nenhum `#include` de `frontend/` em `include/backend/` ou `src/backend/` (excluindo testes). Backend não conhece a UI. Conforme.

---

## 4. Frontend → Backend concreto — **WARN (residual aceito)**

### Fatos (grep, excluindo janela_principal/app_bootstrap)
```
src/frontend/doctor_lock.cpp:3    #include "backend/resolvedor_chave_mestra.hpp"
src/frontend/setup_wizard.cpp:3   #include "backend/capturador_audio.hpp"
src/frontend/setup_wizard.cpp:4   #include "backend/gerenciador_modelos.hpp"
```

### Diagnóstico
Frontend PODE depender de camadas abaixo — a regra do projeto é "não usar Backend **concreto** diretamente" (preferir porta). Estes 3 sites usam concreto:
- **`doctor_lock.cpp`** → `ResolvedorChaveMestra` (concreto) para resolver a chave-mestra na tela de bloqueio.
- **`setup_wizard.cpp`** → `CapturadorAudio` + `GerenciadorModelos` (concretos) para testar microfone e baixar modelos durante o wizard.

São telas de **setup/bootstrap** que legitimamente exercem infraestrutura antes de a Foundation existir/estar montada (o wizard roda *antes* do app principal). Existem portas (`IAudioCaptura`, `IGerenciadorModelos`, e o resolvedor poderia ter porta) — extrair seria possível mas tem custo/benefício baixo para telas one-shot de configuração.

### Impacto de W5
Sem mudança nestes sites em W5 (ID-184 trabalhou SetupWizard via DIP no Batch2, mas os includes de teste de mic/download permaneceram). Status estável — não regrediu.

### Recomendação
Aceitar como **residual documentado**. Se houver onda de pureza, criar `IResolvedorChaveMestra` e injetar `IAudioCaptura`/`IGerenciadorModelos` no wizard via bootstrap. Two-way door.

---

## 5. Frontend (janela_principal) → Backend — **WARN (residual aceito, ISP-justificado)**

### Fatos
```
src/frontend/janela_principal.cpp:63  #include "backend/gerenciador_banco.hpp"
src/frontend/janela_principal.cpp:64  #include "backend/resolvedor_chave_mestra.hpp"
```
Total backend em janela_principal **agora: 2** (era **5** antes de W5).

### Diagnóstico
`GerenciadorBanco` concreto é usado porque `janela_principal` chama `sessaoAtualId()`, método **fora** de `IRepositorioSessao` (que está no limite ISP de 5 métodos). Comentário no código (L170-172) documenta: *"O acoplamento ao concreto já existia antes da extração; não foi introduzido aqui."* `resolvedor_chave_mestra` idem (path de desbloqueio).

### Impacto de W5 — **principal ganho da onda**
W5 (ID-185 AppBootstrap) **removeu 3 includes backend** de janela_principal, movendo-os ao composition root:

| Include | Antes W4 (773ea18) | Agora W5 | Destino |
|---|---|---|---|
| `backend/motor_whisper.hpp` | L47 ✅ | **removido** | `app_bootstrap.cpp:15` |
| `backend/motor_faster_whisper.hpp` | L48 ✅ | **removido** | `app_bootstrap.cpp:16` |
| `backend/EngineRegistry.hpp` | L49 ✅ | **removido** | `app_bootstrap.cpp:17` |
| `backend/gerenciador_banco.hpp` | L69 | L63 (mantido) | — |
| `backend/resolvedor_chave_mestra.hpp` | L70 | L64 (mantido) | — |

A construção do `EngineRegistry` + registro de engines STT migrou do construtor da JanelaPrincipal para o `AppBootstrap`. A UI deixou de ser composition root de fato.

### Recomendação
Aceitar como **residual documentado**. Para zerar: adicionar `sessaoAtualId()` a uma porta dedicada (ex.: `ISessaoAtiva`, 1 método) e injetar o resolvedor por porta. Two-way door, prioridade baixa.

---

## 6. App (app_bootstrap) → todos os concretos — **PASS**

### Fatos
`src/app/app_bootstrap.cpp`: **24+ includes**, incluindo:
`backend/motor_whisper`, `backend/motor_faster_whisper`, `backend/EngineRegistry`, `backend/gerenciador_banco`, `backend/resolvedor_chave_mestra`, `middleware/alias_map_lru_cache`, `middleware/gerenciador_dicionario`, `utils/criptografia`, 5 formatadores.

`include/app/app_bootstrap.hpp`: expõe **apenas portas** nos acessores (`IFoundation*`, `IRepositorioSessao*`, `IAliasMapCache*`, `IGerenciadorDicionario*`, `ICriptografia*`, `IFormatador`). Concretos só no `.cpp` (PIMPL).

### Diagnóstico — conforme por design
O composition root **deve** conhecer todos os concretos — é a única camada autorizada a fazer `new`/`make_unique` de tipos de qualquer camada e ligar o grafo. O header devolve abstrações (DIP correto): quem recebe os ponteiros (JanelaPrincipal) só vê portas. Esta é a localização **arquiteturalmente correta** do acoplamento que antes vazava na UI.

---

## Síntese

| Métrica | Valor |
|---|---|
| Camadas PASS limpas | Middleware, Backend, App (3) |
| Violação REAL | Foundation `.cpp` → 11 includes upward (default-factory hardcoded) |
| Violações residuais aceitas (WARN) | Frontend → Backend concreto: 5 sites (3 em setup/lock + 2 em janela_principal) |
| Violações ELIMINADAS por W5 | **3** (motor_whisper, motor_faster_whisper, EngineRegistry saíram de janela_principal → AppBootstrap) |
| Violações NOVAS introduzidas por W5 | **0** |
| header de Foundation/janela vazando concreto | **0** (apenas `.cpp`; APIs públicas 100% por portas) |

### Veredito
- **Direção de dependência das APIs públicas (headers): correta em todas as camadas.** Nenhum header expõe concreto de camada superior. Esse é o atributo que importa para acoplamento/manutenibilidade.
- **Acoplamento de compilação residual:** concentrado em 2 pontos — (a) `foundation.cpp` default-factory (violação real, two-way door, dívida média) e (b) Frontend usando 5 concretos de Backend em telas de setup/sessão (residual aceito, two-way door, baixa prioridade).
- **W5 cumpriu seu papel arquitetural:** extraiu o composition root (AppBootstrap), tirou 3 dependências concretas da UI, criou o aparato de injeção da Foundation (ID-232/229). Nenhuma regressão.

### Próximos passos sugeridos (não executados — somente leitura)
1. **ID novo (média):** extrair default-factory de `foundation.cpp` para `IPipelineFactory`/`IEngineFactory` sempre injetada → remove os 11 includes upward do Core.
2. **ID novo (baixa):** porta `ISessaoAtiva` (1 método `sessaoAtualId()`) + `IResolvedorChaveMestra` → zera os 2 includes backend de janela_principal.
3. **ID novo (baixa):** injetar `IAudioCaptura`/`IGerenciadorModelos` no SetupWizard e DoctorLock → zera os 3 includes de setup/lock.
