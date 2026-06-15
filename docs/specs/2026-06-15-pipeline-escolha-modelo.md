# Design — Pipeline de escolha de modelo STT (GPU-first, distribuível)

- **Data:** 2026-06-15
- **Status:** Proposta (DESIGN — não implementado). Aguardando decisões do líder (secao 8).
- **Autor:** caetano-cto (arquiteto)
- **Fonte da verdade de requisito:** memória `feedback_gpu_first_modelo.md` (política do líder, NÃO-negociável).
- **Cross-ref:** ADR-0001/0003 (portas), ID-135 (recomendador Wizard), ID-306 (gate de gravação), IDs 307/309/310/311 (becos relatados no teste prático).
- **Escopo:** algoritmo de recomendação + UX dos 3 cenários de VRAM + acesso ao download em todo ponto + acomodação do faster-whisper futuro + plano faseado. NÃO cobre a investigação de captura de áudio (ID-309/311).

---

## 1. Princípio e diagnóstico do estado atual

**Política (líder):** GPU é o recurso desejado; CPU é o último recurso. O app mede a VRAM **livre real** em runtime, recomenda o **maior modelo que roda bem na GPU**, **oferece baixar** se ausente (download acessível em qualquer ponto), e só cai pra CPU quando não há nenhuma forma de usar a GPU. App é **distribuível** — lógica genérica, sem hardcode da RTX 3050 do dev.

**Estado atual confirmado no código:**

| Componente | Hoje | Lacuna p/ a política |
|---|---|---|
| `DetectorGPU::getVramDisponivel()` | retorna VRAM **livre** (budget−usage−headroom, via `VK_EXT_memory_budget`) | NÃO expõe VRAM **total** separada → impossível distinguir o cenário "cabe-no-total-mas-não-na-livre" |
| `MotorWhisper::avaliarModeloNaGpu(modelo_mb, vram_mb)` | `{GpuOk, PrecisaCpu, NaoCabe}` com `OVERHEAD_INFERENCIA_MB=1500` **FIXO** | overhead fixo penaliza tiny/base (que precisam de ~100MB) e subestima large (que precisa de mais que 1500 em alguns casos). Tem que ser **proporcional** |
| Recomendador do Wizard (`setup_wizard.cpp` ID-135) | usa `getVramDisponivel()` + `avaliarModeloNaGpu` (regra canônica) | usa só a livre; não distingue os 3 cenários; lógica embutida na UI (não-testável pura) |
| Gate de gravação (`DialogoModeloGpu` ID-306) | diálogo [Usar CPU / Trocar menor / Cancelar] quando `!= GpuOk` | "Trocar menor" abre Configurações **sem caminho de download** (beco — ID-307); não trata "liberar VRAM e tentar de novo" |
| `PainelConfiguracoes` | combo lista **só baixados**; sem download; sem toggle CPU/GPU | becos ID-307/310 |
| `engines.json` | `sizeMB` por modelo presente; `vramMinMB` por engine | base de dados OK; falta campo de overhead por-engine p/ proporcionalidade engine-aware |

**Raiz arquitetural (líder, lição causa-raiz):** o overhead fixo + medir total em vez de livre eram sintomas; a causa é (a) engine FP16 (whisper.cpp/Vulkan) menos eficiente em VRAM que CTranslate2 INT8, e (b) política de medição. Este design corrige (b) já e prepara o terreno pra (a) via abstração engine-aware.

---

## 2. Algoritmo de recomendação (puro, testável, engine-aware)

### 2.1 Onde mora

Componente novo **`RecomendadorModelo`** (middleware, lógica pura — sem Qt widgets, sem Vulkan). Recebe um snapshot de hardware + catálogo + um *perfil de engine*, devolve uma recomendação. Substitui a lógica embutida no `setup_wizard.cpp` e é reusado pelo gate e pelas Configurações (uma fonte de verdade, testável com faixas de VRAM variadas — atende "distribuível").

### 2.2 Tipos de entrada/saída

```
struct PerfilEngine {            // engine-aware: cada engine tem custo de VRAM próprio
    QString id;                   // "whisper" | "faster-whisper" | ...
    double  fatorVram;            // multiplicador do tamanho-em-disco → VRAM de pesos
                                  //   whisper.cpp FP16 ≈ 1.0; faster-whisper INT8 ≈ 0.30
    int     overheadBaseMb;       // buffers fixos independentes do modelo (contexto, alocador)
    double  overheadPorMbModelo;  // parcela proporcional ao tamanho (kv-cache/compute escala c/ params)
    int     vramMinMb;            // piso absoluto do engine (já existe em engines.json)
};

struct SnapshotHardware {
    bool   temGpu;
    qint64 vramTotalMb;          // NOVO — heap device-local total
    qint64 vramLivreMb;          // já existe (getVramDisponivel)
    qint64 ramTotalMb;
};

struct ModeloCatalogo { QString id; int sizeMb; int qualidadeIdx; bool presente; };

enum class EstadoModelo { GpuLivre, GpuSeLiberar, SoCpu, Inviavel };

struct AvaliacaoModelo {
    QString      id;
    EstadoModelo estado;
    int          vramNecessariaMb;   // pesos + overhead proporcional p/ este engine
    bool         presente;
};

struct Recomendacao {
    QString               modeloRecomendado;
    EstadoModelo          estadoDoRecomendado;
    bool                  precisaBaixar;       // recomendado não está presente
    std::vector<AvaliacaoModelo> todos;        // p/ a UI montar a lista decorada
    // diagnóstico p/ a UX dos 3 cenários:
    qint64 vramTotalMb, vramLivreMb;
};
```

### 2.3 Overhead PROPORCIONAL (substitui `OVERHEAD_INFERENCIA_MB` fixo)

A VRAM necessária para rodar um modelo num engine:

```
vramNecessaria(modelo, engine) =
      modelo.sizeMb * engine.fatorVram        // pesos na precisão do engine
    + engine.overheadBaseMb                    // buffers fixos (contexto/alocador)
    + modelo.sizeMb * engine.overheadPorMbModelo   // kv-cache + compute, escala c/ o modelo
```

Calibração inicial (whisper.cpp/Vulkan FP16), derivada dos números já documentados no header (`OVERHEAD_INFERENCIA_MB` ≈ 1500 era para large-v3 de 3094MB):

```
fatorVram          = 1.0
overheadBaseMb     = 350     // conv/encode buffers ~independentes do tamanho
overheadPorMbModelo = 0.37   // 3094 * 0.37 ≈ 1145; +350 ≈ 1495 ≈ o 1500 antigo p/ large
```

Consequência (o ponto que o líder quer): **tiny (75MB)** → overhead ≈ 350 + 28 = 378MB (não 1500); **large-v3 (3094MB)** → ≈ 350 + 1145 = 1495MB. O overhead agora acompanha o modelo. `OVERHEAD_INFERENCIA_MB` fixo é **deprecado** (mantido só como `overheadBaseMb` default até a migração fechar).

> Os números exatos (`overheadBaseMb`, `overheadPorMbModelo`, `fatorVram`) viram **constantes nomeadas no `PerfilEngine`**, calibráveis sem recompilar a lógica (idealmente lidas do `engines.json` — ver fase B). Não são hardcode de hardware; são propriedade do **engine**, válida em qualquer GPU.

### 2.4 Classificação de cada modelo (a função núcleo)

```
EstadoModelo classificar(modelo, engine, hw):
    need = vramNecessaria(modelo, engine)
    need = max(need, engine.vramMinMb)          // respeita piso do engine

    se hw.temGpu:
        se need <= hw.vramLivreMb:   return GpuLivre      // cabe AGORA na GPU
        se need <= hw.vramTotalMb:   return GpuSeLiberar   // cabe se liberar VRAM ocupada
    // não cabe na GPU (ou sem GPU) → pode rodar em RAM?
    ramNecessaria = modelo.sizeMb * 2            // peso em RAM + buffers CPU (heurística atual)
    se hw.ramTotalMb >= ramNecessaria: return SoCpu
    return Inviavel                              // nem CPU aguenta (RAM insuficiente)
```

### 2.5 Escolha do recomendado (GPU-first, "maior que roda bem")

```
Recomendacao recomendar(catalogo, engine, hw):
    avals = [ {m.id, classificar(m,engine,hw), vramNecessaria(m,engine), m.presente}
              para m em catalogo, ordenado por qualidadeIdx ASC ]

    // Preferência estrita (maior qualidade dentro de cada faixa, GPU-first):
    cand = maiorQualidade(avals, estado == GpuLivre)
    se cand vazio: cand = maiorQualidade(avals, estado == GpuSeLiberar)   // warning na UX
    se cand vazio: cand = maiorQualidade(avals, estado == SoCpu)          // último recurso
    se cand vazio: cand = menorModelo(avals)   // nada roda bem → menor, mas NUNCA beco:
                                               // a UX oferece baixar/CPU mesmo aqui

    return { cand.id, cand.estado, precisaBaixar = !cand.presente, avals, hw.vram* }
```

**Regra "roda bem":** preferir sempre a melhor faixa disponível na ordem `GpuLivre > GpuSeLiberar > SoCpu`. Dentro da faixa, o **maior** modelo (maior `qualidadeIdx`). Isso é exatamente "recomendar o maior modelo que roda bem", com GPU-first estrito. O quão agressivo (recomendar `GpuSeLiberar` por default ou parar em `GpuLivre`) é **decisão D2** (secao 8).

**`presente` não filtra a recomendação** — um modelo ausente ainda pode ser o recomendado, com `precisaBaixar=true`. É isso que materializa "recomendar o melhor e oferecer baixar", em vez de recomendar só o que já está no disco (o beco do ID-307).

---

## 3. Os 3 cenários de VRAM e a árvore de decisão (nunca beco sem saída)

O estado do **modelo recomendado** (ou do modelo que o usuário escolheu no gate) determina o cenário:

```
                       ┌─────────────────────────────────────────────┐
                       │ recomendar() → estadoDoRecomendado +         │
                       │ precisaBaixar                                │
                       └───────────────┬─────────────────────────────┘
                                       │
        ┌──────────────────────────────┼───────────────────────────────┐
        │                              │                               │
   [GpuLivre]                    [GpuSeLiberar]                   [SoCpu / Inviavel]
   cabe na livre               cabe no total, não na livre        não cabe na VRAM
        │                              │                               │
   precisaBaixar?               WARNING (VRAM ocupada):           há modelo GPU menor?
   ├ não → USAR (GPU) ✅         "GPU tem {total}, só {livre}      ├ sim → sugerir o maior
   └ sim → [Baixar agora]        livre ({usado} em uso por            GpuLivre/GpuSeLiberar
           → ao concluir, USAR   outros apps)". Opções:               como alternativa
                                 ├ [Liberar e tentar de novo] ──┐  │
                                 │   (fecha apps, re-mede) ◄────┘  └ não → CPU:
                                 ├ [Usar modelo menor que cabe        ├ precisaBaixar?
                                 │   na GPU agora] → vai p/ o            │  └ sim → [Baixar]
                                 │   maior GpuLivre (baixar se          ├ [Usar na CPU
                                 │   preciso)                           │   (mais lento)]
                                 ├ [Baixar] (se ausente)                └ [Cancelar]
                                 └ [Usar na CPU (mais lento)]
```

**Invariante "nunca beco sem saída":** toda folha da árvore termina numa ação possível — usar, baixar (e depois usar), liberar-e-remedir, ou CPU. Mesmo `Inviavel` (RAM insuficiente pro modelo) cai no menor modelo disponível + opção de baixar um menor; só se NADA couber nem em CPU é que se exibe erro explicativo (e ainda assim com link pra baixar o `tiny`). Não existe caminho que pare sem oferecer próximo passo.

**"Liberar e tentar de novo"** é o ponto novo central do cenário 2: o botão re-invoca `DetectorGPU` (nova medição de `getVramDisponivel`) e re-roda `recomendar()`. Se o usuário fechou o Speech Note, o modelo passa de `GpuSeLiberar` → `GpuLivre` e o caminho vira o cenário 1.

---

## 4. Pontos de interação (UI) e acesso ao download em todos

Três pontos consomem o **mesmo** `RecomendadorModelo` e o **mesmo** componente de download. O download deixa de ser exclusivo do Wizard (resolve ID-307).

| Ponto | Quando | O que mostra | Download acessível? |
|---|---|---|---|
| **Wizard (1º uso)** `setup_wizard.cpp` ID-135 | onboarding | lista decorada (★ recomendado + tag de estado por modelo) + botão "Baixar selecionado" | **Sim** (já tem) — passa a usar `RecomendadorModelo` em vez da lógica embutida |
| **Gate de gravação** `DialogoModeloGpu` ID-306 | ao clicar Gravar com modelo `!= GpuLivre` | a árvore da secao 3 conforme o cenário | **Sim** (NOVO): botão "Baixar" no diálogo quando o caminho escolhido precisa de um modelo ausente; ao concluir, retoma a gravação |
| **Configurações** `PainelConfiguracoes` IDs 307/310 | a qualquer momento | combo de modelo (todos do catálogo, com estado/tag, não só baixados) + **toggle CPU/GPU** + **botão "Baixar modelos"** | **Sim** (NOVO): resolve o beco — abre a página de download (reusada do Wizard) embutida ou em diálogo |

**Componente de download reutilizável (resolve ID-307):** extrair a `ModelDownloadPage` do Wizard num widget standalone **`PainelDownloadModelos`** (mesma porta `IDownloadModelos`), embutível em (a) Wizard, (b) diálogo do gate, (c) aba de Configurações. Uma implementação, três hosts. O "Trocar por modelo menor" do gate e o combo das Configurações passam a abrir esse painel em vez de listas read-only.

**Toggle CPU/GPU nas Configurações (ID-310):** rádio/switch [Automático (GPU-first) | Forçar GPU | Forçar CPU], persistido em `QSettings`, ligado ao `forcarCpu`/`forcarCpuNaProximaCarga` que já existem. "Forçar GPU" com modelo que não cabe → mostra o mesmo warning da secao 3 (não silencia).

---

## 5. Onde o faster-whisper entra (futuro, sem reescrever)

O algoritmo já é **engine-aware** por construção: o requisito de VRAM vem do `PerfilEngine`, não de constantes globais. Acomodar o 2º engine é **dados, não código**:

```
PerfilEngine whisper       { fatorVram=1.00, overheadBase=350, overheadPorMb=0.37, vramMin=0 }
PerfilEngine fasterWhisper { fatorVram=0.30, overheadBase=300, overheadPorMb=0.25, vramMin=0 }
```

Efeito concreto (o que o líder observou no Speech Note): large-v3 (3094MB) em whisper.cpp precisa ≈ 1.0·3094 + 350 + 1145 ≈ **4589MB** → não cabe em 4GB. No faster-whisper INT8: 0.30·3094 + 300 + 774 ≈ **2002MB** → **cabe** em 4GB. Sem mudar uma linha do recomendador: trocar o `PerfilEngine` muda o veredito. É exatamente assim que o pipeline "acomoda um engine GPU-eficiente": o mesmo modelo migra de `GpuSeLiberar`/`SoCpu` para `GpuLivre` quando o engine eficiente é selecionado.

**Pré-condição (já existe):** `engines.json` lista os engines e `installed`. Quando `WITH_FASTER_WHISPER=ON` + CUDA/CTranslate2-GPU, basta o perfil acima e marcar `installed:true`. O recomendador pode até sugerir **trocar de engine** ("large-v3 não cabe no whisper.cpp em 4GB, mas cabe no faster-whisper") — extensão natural da secao 3, fora do escopo de implementação imediata.

**One-way door sinalizado:** ativar CTranslate2-GPU exige CUDA toolkit (acopla build a NVIDIA) e mantém o mandato zero-Python. Decisão de stack do líder ("ambos") já registrada; este design só garante que o recomendador não precisa de retrabalho quando isso entrar.

---

## 6. Plano de implementação faseado (com IDs sugeridos)

Ordem: backend puro primeiro (testável sem hardware/UI), depois frontend nos 3 pontos. Cada fase fecha com build+ctest verdes.

### Fase A — Backend: medição + overhead proporcional + recomendador puro

| ID sug. | Camada | Item | Dep |
|---|---|---|---|
| **ID-312** | middleware | `DetectorGPU::getVramTotal()` — expor o heap device-local total (já calculado em `detectarVramVulkan`, hoje descartado). Snapshot passa a ter total **e** livre | — |
| **ID-313** | backend | Overhead **proporcional**: `PerfilEngine{fatorVram, overheadBaseMb, overheadPorMbModelo, vramMinMb}`; `avaliarModeloNaGpu` reescrito sobre a fórmula da secao 2.3; deprecar `OVERHEAD_INFERENCIA_MB` fixo. Manter compat do enum `{GpuOk,PrecisaCpu,NaoCabe}` ou migrar p/ `EstadoModelo` (D3) | — |
| **ID-314** | middleware | `RecomendadorModelo` (puro): `classificar()` + `recomendar()` da secao 2; `EstadoModelo{GpuLivre,GpuSeLiberar,SoCpu,Inviavel}`. Testes com faixas de VRAM (2/4/8/12GB, integrada, sem GPU) — cobre "distribuível" | ID-312, ID-313 |
| **ID-315** | backend | `PerfilEngine` lido do `engines.json` (campos `fatorVram`/`overheadBaseMb`/`overheadPorMbModelo`); fallback embarcado. Prepara o faster-whisper (secao 5) | ID-313 |

### Fase B — Frontend: recomendação + 3 cenários + download nos 3 pontos

| ID sug. | Camada | Item | Dep |
|---|---|---|---|
| **ID-316** | frontend | `PainelDownloadModelos` standalone (extrai `ModelDownloadPage` do Wizard, porta `IDownloadModelos`) — embutível em Wizard/gate/Configurações. **Resolve ID-307** | ID-314 |
| **ID-317** | frontend | Wizard (ID-135) passa a consumir `RecomendadorModelo`; lista com tag por `EstadoModelo`; ★ recomendado pré-selecionado; "Baixar" via `PainelDownloadModelos` | ID-314, ID-316 |
| **ID-318** | frontend | Gate de gravação (ID-306): `DialogoModeloGpu` implementa a árvore da secao 3 — incluindo "Liberar e tentar de novo" (re-mede) e "Baixar" inline. Substitui o diálogo de 3 botões fixos | ID-314, ID-316 |
| **ID-319** | frontend | Configurações: combo com todos os modelos+estado; botão "Baixar modelos" (→ `PainelDownloadModelos`); **toggle CPU/GPU** (**ID-310**). Resolve becos 307/310 nas Configurações | ID-314, ID-316 |

### Fase C — Futuro (fora do escopo imediato, depende de decisão de stack)

| ID sug. | Item |
|---|---|
| ID-131 (existente) | Ativar `WITH_FASTER_WHISPER=ON` + CUDA/CTranslate2-GPU; perfil INT8 da secao 5; recomendador sugere troca de engine quando vantajoso |

> Sequência crítica: **ID-312/313 → ID-314 → ID-316 → (317/318/319 em paralelo)**. A Fase A inteira é testável sem GPU/UI (lógica pura) — risco baixo. A Fase B é onde mora o trabalho de UX. Convém **um ID de mock/calibração** dos coeficientes de overhead contra medições reais (bancada), mas isso é refinamento, não bloqueio.

---

## 7. Riscos e trade-offs aceitos

- **Calibração do overhead proporcional:** os coeficientes (0.37, 350) são derivados de um ponto (large-v3). Risco de imprecisão em modelos intermediários. Mitigação: coeficientes em `engines.json` (ID-315), ajustáveis sem recompilar + conservadorismo (errar pra mais → recomenda GPU menos agressivamente, nunca crasha). Aceito: pode subrecomendar GPU em casos de borda — alinhado com "fail-secure".
- **VRAM livre flutua entre medir e carregar:** já mitigado pelo `HEADROOM_VRAM_MB=512`. "Liberar e tentar de novo" re-mede, então a flutuação vira ação do usuário, não crash silencioso.
- **`GpuSeLiberar` depende de o usuário fechar apps:** não controlamos outros processos. A UX só **informa e oferece**; não promete. Aceito.
- **Engine-aware adiciona uma indireção (`PerfilEngine`)** vs. constante fixa: custo de complexidade pequeno, paga-se sozinho quando o faster-whisper entra (secao 5). Recuso manter o overhead fixo — é a causa-raiz que o líder apontou.

---

## 8. Decisões que precisam do líder (alternativas + recomendação)

### D1 — Recomendar automático vs. sempre perguntar
- **D1-a (recomendado):** **Recomendar + pré-selecionar**, usuário pode trocar. O app sugere o melhor (★) e segue, mas a lista mostra todos os estados pra override. Menos fricção, respeita autonomia.
- **D1-b:** **Sempre perguntar** (nenhum default), usuário escolhe do zero toda vez. Mais controle, mais fricção — ruim pro uso clínico repetido.
- **D1-c:** **Automático silencioso** (usa o recomendado sem UI, só avisa se cair pra CPU). Menos fricção, mas esconde a escolha — conflita com "dar opções".
- **Recomendação:** **D1-a**. Equilibra GPU-first automático com a regra do líder de "sempre dar opções".

### D2 — Quão agressivo é o GPU-first (qual estado o default recomenda)
- **D2-a:** Recomendar até **`GpuSeLiberar`** (sugere o maior que cabe no total, com warning pra liberar VRAM). Mais agressivo — empurra o usuário a usar a GPU ao máximo.
- **D2-b (recomendado):** Recomendar **`GpuLivre`** como default (o maior que cabe AGORA, sem pedir pra fechar apps); `GpuSeLiberar` aparece como **alternativa explícita** com warning, não como recomendado. Menos atrito, "roda bem agora".
- **D2-c:** Conservador — recomendar um degrau **abaixo** do limite de `GpuLivre` (folga extra). Mais seguro contra flutuação, sacrifica qualidade.
- **Recomendação:** **D2-b**. "Maior que roda BEM" = o maior que cabe na livre sem depender de o usuário mexer no sistema; o caminho `GpuSeLiberar` fica oferecido (cenário 2), não imposto. Alinha com "roda bem" da política.

### D3 — Unificar o enum de estado (`AjusteModelo` → `EstadoModelo`)
- **D3-a (recomendado):** Migrar `MotorWhisper::AjusteModelo{GpuOk,PrecisaCpu,NaoCabe}` para o `EstadoModelo{GpuLivre,GpuSeLiberar,SoCpu,Inviavel}` de 4 estados — um vocabulário único em backend+UI. O estado `GpuSeLiberar` (cenário 2) **não existe hoje** e é requisito do líder; o enum de 3 não o expressa.
- **D3-b:** Manter os dois enums (mapear na fronteira). Menos churn de call-sites (ID-306 já usa `AjusteModelo`), mas dois vocabulários pro mesmo conceito = dívida.
- **Recomendação:** **D3-a**. O 4º estado é requisito, não refinamento; melhor um vocabulário só. Custo: tocar os call-sites de ID-306 (contido, faseável).

---

## 9. Resumo executivo (pra levar ao líder)

1. **Overhead proporcional** (`PerfilEngine`) substitui o `OVERHEAD_INFERENCIA_MB=1500` fixo — tiny deixa de carregar penalidade de large.
2. **`getVramTotal()`** novo + a `getVramDisponivel()` livre existente → distinguem os **3 cenários** (livre / livre<total / não cabe).
3. **`RecomendadorModelo`** puro e engine-aware: classifica cada modelo em `{GpuLivre, GpuSeLiberar, SoCpu, Inviavel}`, recomenda o maior que roda bem (GPU-first), **oferece baixar** mesmo se ausente.
4. **Árvore "nunca beco sem saída"** nos 3 cenários, com "Liberar e tentar de novo" no cenário 2.
5. **Download acessível nos 3 pontos** (Wizard/gate/Configurações) via `PainelDownloadModelos` reusável → resolve ID-307; **toggle CPU/GPU** resolve ID-310.
6. **Faster-whisper** entra como **dado** (`PerfilEngine` INT8), zero reescrita do recomendador.
7. **Plano:** Fase A backend puro (ID-312/313/314/315) → Fase B frontend (ID-316/317/318/319) → Fase C futuro (faster-whisper).
8. **3 decisões pro líder:** D1 (recomendar vs perguntar → D1-a), D2 (agressividade GPU-first → D2-b), D3 (unificar enum → D3-a).
