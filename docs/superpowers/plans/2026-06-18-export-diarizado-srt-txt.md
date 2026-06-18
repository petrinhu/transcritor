# Export Diarizado (SRT + TXT) + Diarização Consulta Longa — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Entregar transcrição diarizada com timestamps em 2 arquivos (`.srt` padrão relativo + `.txt` com data-hora) e tornar a diarização de consulta de 1h+ rápida sem travar o stop.

**Architecture:** Reaproveita a infra de export existente (`ControladorExport` + formatadores + gate de revisão + máscara PII) e a diarização já assíncrona. Mudanças cirúrgicas: SRT auto-ancorado no 1º segmento (sem mexer na interface `IFormatador` nem no `ControladorExport`), TXT com formato novo, e diarização em CPU multi-thread.

**Tech Stack:** C++23/Qt6, sherpa-onnx v1.13.3, QtTest, CMake/ctest.

## Global Constraints

- **100% zero-Python** — nenhuma dependência Python em runtime (decisão vinculante do líder).
- **C++23** — smart pointers, RAII, `std::expected<T,E>` para retornos falíveis.
- **LGPD** — não logar PII (texto/áudio); máscara PII no export já existe no fluxo.
- **Build+ctest verde no fluxo principal antes de cada commit** (a thread principal integra e commita; agentes só editam).
- **Conventional Commits**, terminando com `Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>`.
- Identificadores e comentários em pt-br; sem em-dash em código/strings.

---

## File Structure

- `src/utils/formatador_srt.cpp` — timecode relativo auto-ancorado (Task 1).
- `tests/test_formatador_srt.cpp` — teste do timecode relativo (Task 1).
- `src/utils/formatador_txt.cpp` — formato `dd/MM/yyyy - HH:mm:ss.zzz | [falante]: texto` (Task 2).
- `tests/test_formatador_txt.cpp` — criar; teste do formato TXT (Task 2).
- `src/frontend/janela_principal.cpp` — ação "Exportar diarizado (SRT+TXT)" (Task 3) + UX progresso (Task 5).
- `include/backend/motor_diarizacao_sherpa.hpp` + `src/backend/motor_diarizacao_sherpa.cpp` — CPU multi-thread (Task 4).
- `tests/test_diarizacao_sherpa.cpp` — constante de threads (Task 4).

**`IFormatador`, `ControladorExport`, `Foundation` NÃO mudam.**

---

## ONDA W1 — Export diarizado (SP1a)

### Task 1: FormatadorSRT — timecode relativo auto-ancorado

**Files:**
- Modify: `src/utils/formatador_srt.cpp` (função `formatar`, ~linhas 24-49)
- Test: `tests/test_formatador_srt.cpp`

**Interfaces:**
- Consumes: `SegmentoTranscricao{int64_t ts_ms; QString falante_id; QString texto;}`; `FormatadorSRT::formatar(const QVector<SegmentoTranscricao>&, const QMap<QString,QString>&, const QString& titulo={}) const`.
- Produces: SRT com timecodes relativos ao 1º segmento. Assinatura inalterada.

- [ ] **Step 1: Escrever o teste que falha**

Adicionar em `tests/test_formatador_srt.cpp` (slot privado `private slots:`):
```cpp
void tdd_timecodeRelativoAoPrimeiroSegmento() {
    const int64_t base = 1750000000000LL; // ts_ms absoluto (epoch) qualquer
    QVector<SegmentoTranscricao> segs;
    segs.push_back({base,          "pessoa_0", "primeira fala", 0.9f});
    segs.push_back({base + 2000,   "pessoa_1", "segunda fala",  0.9f});
    segs.push_back({base + 5500,   "pessoa_0", "terceira fala", 0.9f});
    FormatadorSRT f;
    const QString out = f.formatar(segs, {}, {});
    // 1o cue ancora em 00:00:00,000; nao deve aparecer timecode absoluto gigante.
    QVERIFY2(out.contains("00:00:00,000 --> 00:00:02,000"),
             qPrintable("cue 1 relativo ausente; saida=\n" + out));
    QVERIFY2(out.contains("00:00:02,000 --> 00:00:05,500"),
             qPrintable("cue 2 relativo ausente; saida=\n" + out));
    QVERIFY2(!out.contains("4861"), "timecode parece absoluto (epoch nao relativizado)");
    QVERIFY(out.contains("pessoa_0: primeira fala"));
}
```

- [ ] **Step 2: Rodar e ver falhar**

Run: `cmake --build build --target tests_formatador_srt -j"$(nproc)" && ctest --test-dir build -R tests_formatador_srt --output-on-failure`
Expected: FAIL no novo caso (hoje o timecode é absoluto/epoch).

- [ ] **Step 3: Implementar — auto-âncora no 1º segmento**

Em `src/utils/formatador_srt.cpp`, dentro de `formatar`, ANTES do loop, calcular o âncora; no loop, subtrair:
```cpp
    const int64_t ancora = segs.isEmpty() ? 0 : segs.front().ts_ms;
    int contador = 1;
    for (qsizetype i = 0; i < segs.size(); ++i) {
        const auto& seg = segs[i];
        int64_t t_inicio = std::max<int64_t>(0, seg.ts_ms - ancora);
        int64_t t_fim = (i + 1 < segs.size())
                            ? std::max<int64_t>(0, segs[i + 1].ts_ms - ancora)
                            : t_inicio + 2000;
        // ... resto inalterado (nome, esc, ts << ...)
    }
```
Adicionar `#include <algorithm>` se necessário (para `std::max`). NÃO mudar a assinatura.

- [ ] **Step 4: Rodar e ver passar**

Run: `ctest --test-dir build -R tests_formatador_srt --output-on-failure`
Expected: PASS (todos os casos, incluindo os antigos).

- [ ] **Step 5: Commit**

```bash
git add src/utils/formatador_srt.cpp tests/test_formatador_srt.cpp
git commit -m "feat(SP1a): FormatadorSRT timecode relativo auto-ancorado no 1o segmento

Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>"
```

---

### Task 2: FormatadorTXT — formato data-hora com falante entre colchetes

**Files:**
- Modify: `src/utils/formatador_txt.cpp` (função `formatar`, loop dos segmentos ~linha 16-17)
- Test: `tests/test_formatador_txt.cpp` (criar)
- Modify: `tests/CMakeLists.txt` (registrar `tests_formatador_txt`)

**Interfaces:**
- Consumes: `SegmentoTranscricao{ts_ms,falante_id,texto}`; `FormatadorTXT::formatar(...) const`.
- Produces: linha `dd/MM/yyyy - HH:mm:ss.zzz | [<falante>]: <texto>`.

- [ ] **Step 1: Escrever o teste que falha**

Criar `tests/test_formatador_txt.cpp`:
```cpp
#include "utils/formatador_txt.hpp"
#include "foundation/segmento_transcricao.hpp"
#include <QtTest>
#include <QDateTime>
#include <QTimeZone>

class TestFormatadorTxt : public QObject {
    Q_OBJECT
private slots:
    void tdd_formatoDataHoraPipeColchetes() {
        const int64_t ts = 1750000000000LL;
        QVector<SegmentoTranscricao> segs;
        segs.push_back({ts, "pessoa_0", "dor abdominal", 0.9f});
        FormatadorTXT f;
        const QString out = f.formatar(segs, {{"pessoa_0", "Medico"}}, {});
        const QString carimbo =
            QDateTime::fromMSecsSinceEpoch(ts, QTimeZone::systemTimeZone())
                .toString("dd/MM/yyyy - HH:mm:ss.zzz");
        QVERIFY2(out.contains(carimbo + " | [Medico]: dor abdominal"),
                 qPrintable("linha no formato esperado ausente; saida=\n" + out));
    }
};
QTEST_MAIN(TestFormatadorTxt)
#include "test_formatador_txt.moc"
```
Em `tests/CMakeLists.txt`, ao lado de `tests_formatador_srt`, adicionar:
```cmake
add_test_exec(tests_formatador_txt test_formatador_txt.cpp)
```
(usar o MESMO helper/macro que registra `tests_formatador_srt` — copiar o padrão exato da linha vizinha).

- [ ] **Step 2: Rodar e ver falhar**

Run: `cmake --build build --target tests_formatador_txt -j"$(nproc)" && ctest --test-dir build -R tests_formatador_txt --output-on-failure`
Expected: FAIL (hoje usa `toDisplayString`, formato diferente).

- [ ] **Step 3: Implementar o formato**

Em `src/utils/formatador_txt.cpp`: adicionar `#include <QTimeZone>` no topo; no loop dos segmentos, trocar a linha que usa `seg.toDisplayString(nome)` por:
```cpp
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        const QString carimbo =
            QDateTime::fromMSecsSinceEpoch(seg.ts_ms, QTimeZone::systemTimeZone())
                .toString("dd/MM/yyyy - HH:mm:ss.zzz");
        ts << carimbo << " | [" << nome << "]: " << seg.texto << "\n";
```

- [ ] **Step 4: Rodar e ver passar**

Run: `ctest --test-dir build -R tests_formatador_txt --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/utils/formatador_txt.cpp tests/test_formatador_txt.cpp tests/CMakeLists.txt
git commit -m "feat(SP1a): FormatadorTXT formato dd/MM/yyyy - HH:mm:ss.zzz | [falante]: texto

Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>"
```

---

### Task 3: Ação "Exportar diarizado (SRT + TXT)" na JanelaPrincipal

**Files:**
- Modify: `src/frontend/janela_principal.cpp` (fluxo de export; reusar `controladorExport_`, gate de revisão, QFileDialog)

**Interfaces:**
- Consumes: `ControladorExport::exportar(segmentos, aliases, idFormato, textoFallback, pathDestino) -> std::expected<QString, ErroExport>` (idFormato: 1=SRT, 2=TXT). Assinatura inalterada.
- Produces: 2 arquivos no disco (`<base>.srt` + `<base>.txt`) a partir de UM destino escolhido.

- [ ] **Step 1: Localizar o fluxo de export atual**

Ler a função de export existente (a que usa `QFileDialog` + `controladorExport_->exportar(...)` + o gate de revisão de falantes). Identificar onde o `pathDestino` é resolvido e onde os segmentos/aliases (já revisados, PII mascarada) estão disponíveis.

- [ ] **Step 2: Implementar a ação dos 2 arquivos**

Adicionar uma ação/botão "Exportar diarizado (SRT + TXT)". Após o gate de revisão e a escolha de uma base no `QFileDialog` (ex.: salvar sem extensão, ou derivar do nome escolhido removendo a extensão), chamar `exportar` duas vezes:
```cpp
    const QString base = pathBaseSemExtensao; // ex.: QFileInfo(escolhido).path()+"/"+QFileInfo(escolhido).completeBaseName()
    const auto rSrt = pimpl_->controladorExport_->exportar(
        segmentos, aliases, /*idFormato=*/1, textoFallback, base + ".srt");
    const auto rTxt = pimpl_->controladorExport_->exportar(
        segmentos, aliases, /*idFormato=*/2, textoFallback, base + ".txt");
    if (!rSrt) { /* statusAlterado/erro como no fluxo atual */ }
    if (!rTxt) { /* idem */ }
    if (rSrt && rTxt) { /* status: "Exportado: <base>.srt + <base>.txt" */ }
```
Reusar o tratamento de `ErroExport` já existente no fluxo (mesmas mensagens/QMessageBox). NÃO duplicar o gate de revisão nem a máscara PII (rodam uma vez, antes dos dois `exportar`).

- [ ] **Step 3: Build + smoke manual**

Run: `cmake --build build -j"$(nproc)"`
Expected: compila. (Verificação funcional manual: abrir o app, gravar curto, parar, exportar diarizado → confere `<base>.srt` e `<base>.txt` no disco com timecode relativo e formato data-hora.)

- [ ] **Step 4: Commit**

```bash
git add src/frontend/janela_principal.cpp
git commit -m "feat(SP1a): acao Exportar diarizado gera .srt (relativo) + .txt (data-hora)

Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>"
```

---

## ONDA W2 — Diarização de consulta longa (SP1b)

### Task 4: MotorDiarizacaoSherpa — diarização em CPU multi-thread

**Files:**
- Modify: `include/backend/motor_diarizacao_sherpa.hpp` (constante de threads)
- Modify: `src/backend/motor_diarizacao_sherpa.cpp` (num_threads + provider cpu na diarização em lote)
- Test: `tests/test_diarizacao_sherpa.cpp` (constante + diarização segue 2 falantes)

**Interfaces:**
- Consumes: `OfflineSpeakerDiarizationConfig{segmentation.num_threads, segmentation.provider, embedding.num_threads, embedding.provider}`.
- Produces: diarização ~2x mais rápida (CPU 8-threads) e sem contenção de VRAM com o whisper.

- [ ] **Step 1: Escrever o teste que falha**

Em `tests/test_diarizacao_sherpa.cpp`, no slot `tdd_LayoutConstantes` (ou novo slot), adicionar:
```cpp
    QCOMPARE(MotorDiarizacaoSherpa::kMaxThreadsDiarizacao, 8);
```

- [ ] **Step 2: Rodar e ver falhar**

Run: `cmake --build build --target tests_diarizacao_sherpa -j"$(nproc)" && ctest --test-dir build -R tests_diarizacao_sherpa --output-on-failure`
Expected: FAIL na compilação (constante inexistente).

- [ ] **Step 3: Implementar threads + CPU**

Em `include/backend/motor_diarizacao_sherpa.hpp`, ao lado de `kThresholdClustering`:
```cpp
    // Diarização em lote roda em CPU multi-thread: MEDIDO ~2x mais rápido que CUDA
    // para estes modelos pequenos (pyannote 6MB + CAM++ 28MB) E libera a VRAM (4GB)
    // para o whisper (sem contenção). Teto de 8 threads.
    static constexpr int kMaxThreadsDiarizacao = 8;
```
Em `src/backend/motor_diarizacao_sherpa.cpp`, adicionar `#include <thread>` e `#include <algorithm>`; no `diarizar`, antes de montar a config, derivar as threads e FORÇAR cpu:
```cpp
    const int nThreads = std::clamp<int>(
        static_cast<int>(std::thread::hardware_concurrency()), 1, kMaxThreadsDiarizacao);
    const char* provider = "cpu"; // diarizacao em lote: CPU multi-thread (medido + rapido; libera VRAM)
```
e usar `config.segmentation.num_threads = nThreads;`, `config.embedding.num_threads = nThreads;`, ambos `.provider = provider;`. Remover/ignorar o uso de `forcarCpu_` para escolher o provider (a diarização em lote é sempre CPU por decisão de performance; manter o membro/`definirCpu` sem efeito no provider, documentando no comentário).

- [ ] **Step 4: Rodar e ver passar**

Run: `ctest --test-dir build -R tests_diarizacao_sherpa --output-on-failure`
Expected: PASS — `kMaxThreadsDiarizacao==8` e `atdd_separaDoisFalantes` segue verde (2 falantes).

- [ ] **Step 5: Commit**

```bash
git add include/backend/motor_diarizacao_sherpa.hpp src/backend/motor_diarizacao_sherpa.cpp tests/test_diarizacao_sherpa.cpp
git commit -m "feat(SP1b): diarizacao em lote em CPU multi-thread (~2x, libera VRAM)

Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>"
```

---

### Task 5: UX de progresso da diarização no stop

**Files:**
- Modify: `src/frontend/janela_principal.cpp` (slot de `diarizacaoEmProgresso` / estado de status)

**Interfaces:**
- Consumes: sinais existentes `Foundation::diarizacaoEmProgresso(bool)` e `Foundation::sessaoCarregada(...)`.
- Produces: indicador não-bloqueante "Identificando falantes…" enquanto a diarização roda em background; texto visível com falantes provisórios; ao concluir, rótulos `pessoa_x` + status "Pronto".

- [ ] **Step 1: Auditar o estado atual**

Ler como `diarizacaoEmProgresso(bool)` é tratado hoje na `JanelaPrincipal` (conexão + efeito na UI). Confirmar que: (a) ao parar, o texto JÁ aparece (não espera a diarização); (b) há algum indicador enquanto `true`; (c) ao `sessaoCarregada`, o status volta a "Pronto".

- [ ] **Step 2: Ajustar o indicador (se faltar)**

Garantir um indicador NÃO-modal/não-bloqueante (ex.: `statusAlterado("Identificando falantes…")` em `diarizacaoEmProgresso(true)`) e que nenhum `waitForFinished`/diálogo modal trave a UI durante a diarização. Se já estiver adequado, não mudar código — registrar no commit que foi verificado.

- [ ] **Step 3: Build + smoke manual**

Run: `cmake --build build -j"$(nproc)"`
Expected: compila. (Manual: gravar ~30s com 2 vozes, parar → texto aparece na hora, status "Identificando falantes…", e segundos depois os `pessoa_x` aparecem com status "Pronto".)

- [ ] **Step 4: Commit**

```bash
git add src/frontend/janela_principal.cpp
git commit -m "feat(SP1b): UX nao-bloqueante de progresso da diarizacao no stop

Co-Authored-By: Claude Opus 4.8 <noreply@anthropic.com>"
```

---

## ONDA W3 — Fechamento

### Task 6: Build completo + suíte + revisão

- [ ] **Step 1: Build + ctest completos**

Run: `cmake --build build -j"$(nproc)" && ctest --test-dir build -j2`
Expected: 100% verde (incl. `tests_formatador_srt`, `tests_formatador_txt`, `tests_diarizacao_sherpa`, `tests_foundation`).

- [ ] **Step 2: Verificação funcional E2E (líder)**

Abrir o app, gravar com 2 vozes, parar, renomear `pessoa_0/1` → Médico/Paciente no gate, exportar diarizado. Conferir os 2 arquivos: `.srt` com timecode relativo + falante; `.txt` com `dd/MM/yyyy - HH:mm:ss.zzz | [Médico]: ...`. Validar latência do stop (instantâneo) e da diarização background.

- [ ] **Step 3: Atualizar TODO.md**

Adicionar os IDs novos (export SRT+TXT e diarização CPU-threads) com status conforme resultado, via `/tab_pendencias`, mantendo as ondas. Rodar `scripts/sync_todo_header.sh`.

---

## Self-Review (preenchido)

**1. Spec coverage:** SP1a mudanças → Task 1 (SRT), Task 2 (TXT), Task 3 (export 2 arquivos). Mudanças 1/4 originais (interface + ControladorExport) ELIMINADAS pela auto-âncora (registrado na spec). SP1b → Task 4 (threads/CPU), Task 5 (UX). Testes → embutidos em cada task + Task 6. Cobertura completa.

**2. Placeholder scan:** sem TBD/TODO. Os passos de "auditar/verificar" (Task 3.1, 5.1) são leitura dirigida com critério explícito, não placeholders.

**3. Type consistency:** `SegmentoTranscricao{ts_ms,falante_id,texto,confianca}`, `formatar(segs,aliases,titulo)`, `exportar(...,idFormato,textoFallback,pathDestino)->expected<QString,ErroExport>`, `kMaxThreadsDiarizacao` — consistentes entre tasks.

## Ondas / Priorização

- **W1 (Tasks 1-3):** deliverable do líder (diarizado SRT+TXT); maior valor; Tasks 1 e 2 paralelizáveis (formatadores independentes), Task 3 depende das duas.
- **W2 (Tasks 4-5):** diarização 1h; independe de W1 (pode rodar em paralelo por outro agente). Task 4 (backend) e Task 5 (frontend) paralelizáveis.
- **W3 (Task 6):** fechamento; depende de W1+W2.
