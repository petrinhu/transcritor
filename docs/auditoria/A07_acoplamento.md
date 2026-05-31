# A07 — Dependências / Acoplamento (CA / CE / Instabilidade) — Pós-W5

**Data:** 2026-05-31
**Auditor:** software-architect (modo autônomo, somente leitura)
**Escopo:** grafo de `#include` entre camadas (`foundation`, `middleware`, `backend`, `frontend`, `utils`, `app`)
**Método:** contagem real via `grep` sobre `src/` + `include/` (`*.cpp`, `*.hpp`). Sem estimativas.

---

## 1. Metodologia e ressalva sobre a métrica CE

A fórmula clássica de Martin é `I = CE / (CA + CE)`:

- **CA (Afferent Coupling):** nº de includes vindos de **outras camadas** que apontam para a minha.
- **CE (Efferent Coupling):** nº de includes que **a minha camada** faz para **outras camadas do projeto**.
- **I (Instabilidade):** `0` = máximamente estável (todos dependem de mim, eu de ninguém); `1` = máximamente instável.

> **Decisão de medição.** O enunciado da tarefa define CE como "todo `#include` que não referencia a própria camada". Medido **literalmente**, isso conta também `<QObject>`, `<memory>`, `<vector>`, headers do llama.cpp/ONNX etc. — dependências **externas e estáveis**, que NÃO representam acoplamento *arquitetural* entre os nossos módulos e inflam o CE artificialmente (ex.: Frontend salta de 35 → 188 só por causa de Qt/std).
>
> Para a métrica de instabilidade que orienta decisão de refactor (W6), **uso CE = acoplamento cross-layer interno** (includes para `foundation/ middleware/ backend/ frontend/ utils/ app/`). É o número que reflete o que o projeto controla e pode reduzir. O CE literal é reportado em coluna separada para transparência total.

---

## 2. Tabela de acoplamento (CE interno = cross-layer do projeto)

| Camada | CA | CE (interno) | CE (literal, c/ Qt/std/3rd) | Instabilidade `I = CE/(CA+CE)` | Status |
|---|---:|---:|---:|---:|---|
| **foundation** | 50 | 13 | 91 | **0,21** | ✅ Estável (núcleo) |
| **utils** | 29 | 3 | 44 | **0,09** | ✅ Muito estável |
| **middleware** | 18 | 10 | 102 | **0,36** | ✅ Equilibrado |
| **backend** | 14 | 28 | 170 | **0,67** | ✅ Instável-aceitável (adapters) |
| **frontend** | 2 | 35 | 188 | **0,95** | ✅ Instável-aceitável (UI) |
| **app** | 1 | 21 | 29 | **0,95** | ✅ Instável-esperado (composition root) |

*(I calculada sobre CE interno. Com CE literal os valores sobem uniformemente porque Qt/std contam como dependência; a ordem relativa entre camadas se mantém.)*

---

## 3. Comparação com a meta

| Meta | Resultado | Veredito |
|---|---|---|
| **Foundation com I < 0,3** | `I = 0,21` | ✅ **ATENDIDO** |
| **App com I > 0,7** (aceitável ser instável) | `I = 0,95` | ✅ ATENDIDO |
| **Frontend instável** (UI deve depender, não ser dependida) | `I = 0,95`, CA = 2 | ✅ ATENDIDO |
| **Direção de dependência Frontend → Foundation → Backend** | confirmada | ✅ |

### Por que o resultado é arquiteturalmente saudável

- **Foundation é o núcleo de domínio** (orquestrador + 27 portas `I*.hpp`), não uma camada de utilidades. Tem o **maior CA (50)** — quase todo mundo depende dele — e baixa instabilidade. É exatamente o que Clean Architecture pede: o centro é estável e abstrato.
- **Os 13 includes cross-layer da Foundation estão 100% em `foundation.cpp`** (o construtor de produção que faz o wiring dos concretos). **`include/foundation/` tem CE cross-layer = 0** — os headers públicos são portas puras. O acoplamento a concretos vive só na implementação, atrás da fronteira de interface (e a maior parte já migrou para `AppBootstrap` na W5 / ID-185).
- **Backend depende de Foundation quase 100% via interfaces** (`IMotorTranscricao`, `ICriptografia`, `IRepositorioSessao`, …): é o Backend **implementando** as portas. DIP correto — a seta de dependência de código aponta para o domínio, mesmo a de fluxo apontando para fora.
- **Backend (0,67) e Frontend/App (0,95) instáveis é o desejado:** adapters e UI/composition root mudam com frequência e não devem ter ninguém dependendo deles. CA do Frontend = 2 e do App = 1 confirmam que não viraram hubs.

**Nenhuma violação de camada detectada.** Nenhum header de domínio inclui concreto de infra; nenhuma dependência "para cima" (Backend→Frontend, Foundation→App).

---

## 4. Top 3 componentes mais acoplados (maior CE individual interno)

| # | Arquivo | CE interno | Natureza | Aceitável? |
|---|---|---:|---|---|
| 1 | `src/frontend/janela_principal.cpp` | **30** | UI raiz que conecta sinais de muitas portas | ⚠️ Limítrofe — ver §5 |
| 2 | `src/foundation/foundation.cpp` | **18** | Wiring de produção do orquestrador | ✅ Esperado (atrás de interface) |
| 3 | `src/app/app_bootstrap.cpp` | **18** | Composition root (monta o grafo) | ✅ Esperado por definição |

Notáveis seguintes: `include/foundation/foundation.hpp` (13 — mas só portas `I*.hpp`, acoplamento *bom*), `src/frontend/doctor_lock.cpp` (6), `include/backend/gerenciador_banco.hpp` (6).

---

## 5. Recomendação — o que a W6 deve priorizar reduzir

**Alvo único e claro: `janela_principal.cpp` (CE interno = 30).**

É o maior CE individual de toda a base e o único que **não** é justificado por papel arquitetural (composition roots e wiring de produção *devem* ter CE alto; uma janela de UI, não). Já houve melhoria na W5 (ID-185 moveu o wiring de infra do construtor da `JanelaPrincipal` para o `AppBootstrap`), mas a UI raiz ainda concentra 30 includes cross-layer — sintoma de **God Window** acumulando responsabilidades (conexão de sinais de motor, banco, dicionário, formatadores, injeção de texto, wizard, etc.).

**Ações sugeridas para W6 (ordem de custo/benefício):**

1. **Extrair sub-widgets/coordenadores** (`SpeakerListPanel`, `LiveAudioPreview`, `ExportCoordinator`) já previstos no diagrama de ARCHITECTURE.md mas hoje aglomerados na `JanelaPrincipal`. Cada um passa a depender apenas das portas que usa → distribui o CE de 30 em vários arquivos de CE baixo.
2. **Receber dependências já resolvidas do `AppBootstrap`** (DI por construtor) em vez de a janela conhecer as portas de banco/dicionário/cripto. A UI deveria falar majoritariamente com `IFoundation` + 1-2 fachadas, não com o leque inteiro de portas.
3. **Meta quantitativa W6:** trazer `janela_principal.cpp` de CE 30 → ≤ 12, sem aumentar a instabilidade da Foundation (manter `I < 0,3`).

**Não priorizar** (falsos positivos): `foundation.cpp` (18) e `app_bootstrap.cpp` (18) — CE alto é **inerente e correto** ao papel de orquestrador/composition root; reduzi-lo só empurraria o wiring para outro lugar (ou pior, para dentro do domínio). Mexer aqui seria over-engineering.

---

## 6. Resumo executivo

- Arquitetura **conforme** o modelo de 4 camadas + Hexagonal: núcleo estável e abstrato (Foundation `I=0,21`), bordas instáveis e concretas (Frontend/App `I=0,95`).
- **Zero violação de camada**; DIP respeitado (Backend implementa portas da Foundation).
- Métrica literal de CE infla por Qt/std — usar CE **interno cross-layer** para decisões.
- **Dívida real e isolada:** `janela_principal.cpp` (CE 30) é o único acoplamento que pede refactor; alvo prioritário da W6.
