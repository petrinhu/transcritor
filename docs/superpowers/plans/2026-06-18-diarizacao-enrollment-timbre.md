# Diarização por Timbre (Enrollment + Nº Limitado) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Diarização determinística: nº de falantes limitado (2-4, configurável) + médico auto-rotulado por timbre (enrollment), acabando com os 87 falantes medidos.

**Architecture:** Resgate de infra existente (DoctorLock, registrarMedico/embeddingMedico, GerenciadorEmbeddings, gate_revisao_falantes, MotorDiarizacaoSherpa) + sherpa SpeakerEmbeddingExtractor/Manager. Spec: `docs/superpowers/specs/2026-06-18-diarizacao-enrollment-timbre-design.md`.

**Tech Stack:** C++23/Qt6, sherpa-onnx v1.13.3 (OfflineSpeakerDiarization, CAM++ 192-dim), AES-256-GCM, QSettings.

## Global Constraints

- **100% zero-Python**. C++23, RAII, `std::expected`.
- Embedding de voz do médico = biométrico → cifrado em repouso (AES-256-GCM, padrão `nome_medico_enc`); zerar memória (SecureVec/OPENSSL_cleanse). NÃO logar PII.
- Invariante: médico identificado por TIMBRE registrado (enrollment), NUNCA por ordem de fala.
- Diarização sempre CPU multi-thread (ID-352, já feito). Sem em-dash; pt-br.
- Build+ctest verde antes de cada commit; thread principal integra+commita (agentes só editam, NÃO commitam).

---

## ONDA W1 — Núcleo determinístico (mata os 87)

### Task 1: num_clusters configurável (2-4)
**Files:**
- Modify: `include/backend/motor_diarizacao_sherpa.hpp` (constantes)
- Modify: `src/backend/motor_diarizacao_sherpa.cpp` (lê `n_falantes` do QSettings; `config.clustering.num_clusters`)
- Test: `tests/test_diarizacao_sherpa.cpp`

**Interfaces:**
- Produces: diarização com nº de falantes limitado ao valor configurado; `kFalantesDefault=2`.

- [ ] **Step 1: Teste que falha** — em `tests/test_diarizacao_sherpa.cpp`, no `tdd_LayoutConstantes`, adicionar `QCOMPARE(MotorDiarizacaoSherpa::kFalantesDefault, 2);`. E um teste `tdd_respeitaNFalantesConfigurado`: setar `QSettings["diarizacao/n_falantes"]=2`, diarizar a fixture `diar_2vozes_16k.wav` (gated em modelos presentes, como `atdd_separaDoisFalantes`), assertir `distintos.size() == 2`.
- [ ] **Step 2: Rodar e ver falhar** — `cmake --build build --target tests_diarizacao_sherpa -j"$(nproc)"` (falha de compilação na constante).
- [ ] **Step 3: Implementar** — header: `static constexpr int kFalantesDefault = 2;`. No `.cpp`, ler em runtime (padrão ID-17, QSettings no adapter):
```cpp
    const int nFalantes = QSettings().value("diarizacao/n_falantes", kFalantesDefault).toInt();
    config.clustering.num_clusters = (nFalantes >= 2 && nFalantes <= 4) ? nFalantes : 0;
```
Manter `threshold`/`min_duration` como estão (servem de fallback quando num_clusters=0). Comentar que num_clusters>0 torna a diarização determinística (anti over-cluster, ID-355).
- [ ] **Step 4: Rodar e ver passar** — `ctest --test-dir build -R tests_diarizacao_sherpa --output-on-failure`.
- [ ] **Step 5: Commit** — `feat(ID-355): num_clusters configuravel (2-4) na diarizacao` (a thread principal commita).

### Task 2: Configurações — "Pessoas na consulta"
**Files:**
- Modify: `src/frontend/painel_configuracoes.cpp` (+ .hpp se preciso)
- Test: manual (UI) + persistência QSettings

**Interfaces:**
- Consumes: `QSettings["diarizacao/n_falantes"]` (lido pela Task 1).
- Produces: combo/spinner que grava `n_falantes` ∈ {2,3,4}.

- [ ] **Step 1: Ler o painel atual** — `src/frontend/painel_configuracoes.cpp`: como outros campos persistem em QSettings (padrão de save/load).
- [ ] **Step 2: Implementar** — campo "Pessoas na consulta": Médico + Paciente (fixos) + combo Acompanhantes {0,1,2}; grava `diarizacao/n_falantes = 2 + acompanhantes`. Default 2. Seguir o estilo do painel.
- [ ] **Step 3: Build** — `cmake --build build -j"$(nproc)"` limpo.
- [ ] **Step 4: Commit** — `feat(ID-355): Configuracoes - pessoas na consulta (n_falantes 2-4)`.

---

## ONDA W2 — Enrollment do médico

### Task 3: DoctorLock → embedding cifrado + boot + ação de menu
**Files:**
- Read/Modify: `src/frontend/doctor_lock.cpp`, `include/frontend/doctor_lock.hpp`
- Modify: `src/foundation/foundation.cpp` (registrarMedico/carregarEmbeddingMedico — verificar estado)
- Modify: `src/frontend/janela_principal.cpp` (ação de menu "Calibrar minha voz")
- Modify: composition root (`src/app/app_bootstrap.cpp` ou `main.cpp`) — `carregarEmbeddingMedico()` no boot
- Test: round-trip cifra/decifra do embedding

**Interfaces:**
- Consumes: `GerenciadorEmbeddings`/sherpa `SpeakerEmbeddingExtractor` para extrair CAM++ 192-dim; `ICriptografia` para cifrar.
- Produces: `embeddingMedico` (vector<float> 192) carregado no boot; persistido cifrado (chave `doctor/embedding_medico_enc`).

- [ ] **Step 1: Auditar o existente** — ler `doctor_lock.cpp`, `Foundation::registrarMedico`/`carregarEmbeddingMedico`, e `GerenciadorEmbeddings`. Mapear o que JÁ extrai/persiste o embedding e o que falta (R2-T1 desativou o uso; a extração/persistência pode estar parcial).
- [ ] **Step 2: Completar a extração+persistência** — ao finalizar a calibração no DoctorLock: extrair embedding CAM++ do PCM gravado; cifrar (AES-256-GCM, padrão `nome_medico_enc`) e gravar em `doctor/embedding_medico_enc`. Zerar PCM/plaintext (OPENSSL_cleanse). NÃO logar o vetor.
- [ ] **Step 3: Carregar no boot** — no composition root, após abrir o banco/cripto, chamar `carregarEmbeddingMedico()` → popular `embeddingMedico`.
- [ ] **Step 4: Ação de menu** — "Calibrar minha voz" (menu/Configurações) abre o `DoctorLock`.
- [ ] **Step 5: Teste** — em `tests/` (test do GerenciadorEmbeddings ou novo): plantar um embedding, cifrar→persistir→carregar→decifrar, assertir igualdade vetorial e que nada vaza em plaintext no log.
- [ ] **Step 6: Build + ctest + Commit** — `feat(ID-356): enrollment do medico (DoctorLock embedding CAM++ cifrado + boot)`.

---

## ONDA W3 — Auto-rótulo + robustez + UX

### Task 4: Auto-rótulo do médico por timbre
**Files:**
- Modify: `src/backend/motor_diarizacao_sherpa.cpp` (rotular cluster mais próximo do embeddingMedico)
- Modify: `src/foundation/foundation.cpp` (passar embeddingMedico ao diarizador, se necessário)
- Test: função pura de escolha do cluster

**Interfaces:**
- Consumes: `embeddingMedico` (192-dim); embeddings representativos dos clusters; `THRESHOLD_MEDICO` (reusar de motor_diarizacao_pyannote se existir, ~0.5).
- Produces: cluster mais próximo do médico rotulado `pessoa_id="MEDICO"`; demais `pessoa_0/1/2`.

- [ ] **Step 1: Teste puro que falha** — função `static int escolherClusterMedico(const std::vector<std::vector<float>>& reprPorCluster, const std::vector<float>& embMedico, float threshold)` → índice do cluster de maior cosseno acima do threshold, ou -1. Teste com vetores manuais (médico = {1,0,0}; clusters {0.99,...} e {0,1,0}) → retorna o índice certo; sem médico (vetor vazio) → -1.
- [ ] **Step 2: Rodar e ver falhar** — compila/falha.
- [ ] **Step 3: Implementar** — a função pura (cosseno) + integrar no `diarizar`: após obter os clusters, computar embedding representativo por cluster (média dos embeddings dos segmentos, ou re-extrair), chamar `escolherClusterMedico`; se >=0, esse cluster vira "MEDICO" no mapeamento `pessoa_x`. Se embMedico vazio → comportamento atual (pessoa_x). Reusar similaridade de cosseno já existente em `motor_diarizacao_pyannote`/`GerenciadorEmbeddings` (não duplicar).
- [ ] **Step 4: Rodar e ver passar** — `ctest --test-dir build -R tests_diarizacao_sherpa --output-on-failure`.
- [ ] **Step 5: Commit** — `feat(ID-357): auto-rotulo do medico por timbre (cluster + cosseno)`.

### Task 5: Melhora de áudio suave (AGC + high-pass) no caminho de diarização
**Files:**
- Modify: `src/backend/motor_diarizacao_sherpa.cpp` (pré-processa PCM antes de Process) OU um helper em utils
- Test: função pura (normalização + HPF)

**Interfaces:**
- Consumes: PCM 16k mono (float).
- Produces: PCM normalizado (target RMS/peak) + HPF ~80Hz; aplicado SÓ na diarização (não no whisper).

- [ ] **Step 1: Teste puro que falha** — `static void normalizarParaDiarizacao(std::vector<float>& pcm)` (AGC p/ peak ~0.9 sem clip + HPF 1-pole ~80Hz). Teste: sinal com offset DC + nível baixo → saída sem DC e com pico ~alvo; sinal vazio → no-op.
- [ ] **Step 2: Rodar e ver falhar**.
- [ ] **Step 3: Implementar** — AGC (ganho = alvo/peak, clamp) + HPF 1-pole (`y[n]=a*(y[n-1]+x[n]-x[n-1])`, a~0.99 p/ 80Hz@16k). Aplicar no PCM da diarização ANTES da extração. Comentar: SUAVE (sem denoise espectral — pesquisa: distorce timbre).
- [ ] **Step 4: Rodar e ver passar**.
- [ ] **Step 5: Commit** — `feat(ID-358): AGC+HPF suave no caminho de diarizacao (estabiliza embedding)`.

### Task 6: UX fixes (gate sem renomear + menu hover + falante pendente)
**Files:**
- Modify: `src/frontend/gate_revisao_falantes.cpp` (permitir prosseguir sem renomear)
- Modify: QSS/tema (`src/frontend/...` onde o QMenu é estilizado) — hover
- Modify: `src/utils/formatador_srt.cpp` + `src/utils/formatador_txt.cpp` (falante pendente/vazio → placeholder)
- Test: formatador com falante vazio → placeholder

**Interfaces:**
- Produces: gate exporta sem exigir nomes; menu com `:hover`; SRT/TXT sem linha `: texto` (usa `pessoa_0`).

- [ ] **Step 1: Teste que falha (formatador)** — em test_formatador_srt/txt: segmento com `falante_id=""` → saída usa `pessoa_0` (ou placeholder), não vazio antes do `:`.
- [ ] **Step 2: Rodar e ver falhar**.
- [ ] **Step 3: Implementar** — (a) `gate_revisao_falantes`: ler o código; garantir que "Exportar/OK" prossegue com os `pessoa_x` atuais (não bloquear por nomes vazios). (b) QSS do QMenu/QMenuBar: estados `:hover`/`:selected` com cor de destaque (tema Breeze claro/escuro). (c) formatadores: se `nome.isEmpty()`, usar `seg.falante_id` ou `"pessoa_0"`.
- [ ] **Step 4: Build + ctest** — formatadores verdes; UI compila.
- [ ] **Step 5: Commit** — `fix(ID-359): gate exporta sem renomear + menu hover + falante pendente no export`.

---

## ONDA W4 — Fechamento

### Task 7: Build + suíte + E2E + TODO
- [ ] **Step 1:** `cmake --build build -j"$(nproc)" && ctest --test-dir build -j2` → 100% verde.
- [ ] **Step 2 (líder):** E2E na sala real — calibrar voz; config 2 pessoas; gravar médico+paciente; parar; conferir **exatamente 2 falantes** com "MEDICO" auto-rotulado; exportar SRT+TXT sem renomear.
- [ ] **Step 3:** atualizar TODO (ID-355..359 status) + memória; commit.

## Self-Review
- **Spec coverage:** C1→Task 3; C2→Task 1+2; C3→Task 4; C4→Task 5; C5→Task 6. Completo.
- **Placeholders:** tasks 3/6 têm passos "auditar/ler existente" (dirigidos, com contrato), não placeholders — justificado por ser resgate de código existente.
- **Type consistency:** `embeddingMedico` (vector<float> 192), `n_falantes` (int 2-4), `kFalantesDefault=2`, `escolherClusterMedico(...)->int`, `normalizarParaDiarizacao(vector<float>&)`. Consistentes.

## Ondas
- **W1 (Task 1-2):** num_clusters limitado — mata os 87 sozinho (valor imediato).
- **W2 (Task 3):** enrollment — habilita o auto-rótulo.
- **W3 (Task 4-6):** auto-rótulo + AGC/HPF + UX.
- **W4 (Task 7):** fechamento + E2E do líder.
