# Arquitetura

> **Tipo:** Explicação · **Público:** desenvolvedores

Esta página resume **como o sistema é organizado** e por quê. O detalhe completo
(threading, pipeline, sincronização, modelo de criptografia) está em
[`docs/ARCHITECTURE.md`](../src/branch/main/docs/ARCHITECTURE.md); as regras de código
em [`docs/CONTRACT.md`](../src/branch/main/docs/CONTRACT.md); as decisões em
[`docs/adr/`](../src/branch/main/docs/adr).

[← Voltar ao Home](Home)

---

## Modelo mental: Clean Architecture + Hexagonal

O Transcritor Médico segue **Clean Architecture com 4 camadas**, isoladas por
**portas e adaptadores** (Hexagonal). A regra de ouro é a **direção de dependência**:
as camadas externas dependem de **abstrações** (interfaces) da camada central, nunca
de implementações concretas.

```mermaid
flowchart TD
    FE["FRONTEND (Qt6 Widgets)\nJanelaPrincipal, SetupWizard, PainelConfiguracoes,\nDialogoSessao, ListaFalantes, MiniPainel, JanelaAjuda"]
    FN["FOUNDATION (Orquestrador - QObject)\nDomínio: SegmentoTranscricao, AliasMap\nPortas: IMotorTranscricao, IMotorDiarizacao,\nICriptografia, IRepositorioSessao, IAudioCaptura, ..."]
    MW["MIDDLEWARE (Processamento)\nVAD, NormalizadorAudio,\nProcessadorComandos, SanitizadorMedico,\nAnonimizadorLGPD, AliasMapLRUCache, DetectorGPU"]
    BE["BACKEND (Infraestrutura)\nCapturadorAudio, MotorSherpaOnnx (Whisper large-v3),\nMotorDiarizacao (pyannote/CAM++ via sherpa-onnx),\nGerenciadorBanco (SQLite), GerenciadorModelos/Download,\nCriptografia, InjetorTexto"]

    FE -->|portas| FN
    FN -->|portas| MW
    MW -->|portas| BE
    BE -.implementa portas.-> FN
```

> Diagrama de camadas do Transcritor Médico: o Frontend depende da Foundation, que
> coordena Middleware e Backend; o Backend implementa as portas declaradas na
> Foundation (inversão de dependência).

### As 4 camadas

| Camada | Pode | Não pode |
|---|---|---|
| **Frontend** (Qt6 Widgets) | Renderizar, tratar eventos do usuário, conectar sinais das portas. | Acessar banco, chamar infraestrutura direto, conter regra de negócio. |
| **Foundation** (orquestrador) | Definir o domínio e as **portas**; coordenar o pipeline; emitir sinais para a UI. | Conhecer detalhes de SQL/ONNX/DBus concretos. |
| **Middleware** (processamento) | VAD, normalização, comandos de voz, sanitização, anonimização. | Renderizar UI; conhecer protocolo de SQL/HTTP. |
| **Backend** (infraestrutura) | Implementar as portas: áudio, STT, diarização, persistência, cripto, download. | Conter regra de negócio. |

**Direção de dependência:** Frontend → Foundation → Middleware → Backend, com o
Backend implementando as portas da Foundation.

---

## Portas e adaptadores

As portas vivem na Foundation (`include/foundation/`). Exemplos:
`IMotorTranscricao`, `IMotorDiarizacao`, `ICriptografia`, `IRepositorioSessao`,
`IRepositorioSegmentos`, `IAudioCaptura`, `IDispositivosAudio`, `IWhisperPool`,
`IAliasMapCache`, `IRepositorioAliasMap`, `IGerenciadorDicionario`,
`IDownloadModelos`, `IArmazenamentoSeguro`, `IFoundation`, `IProcessadorComandos`.

Há **duas naturezas de porta** (ADR-0001):

- **Portas síncronas (pull):** interfaces C++ puras, sem QObject. Mantêm o limite
  **ISP ≤ 5 métodos** por interface coesa.
- **Portas de runtime (push):** precisam **emitir sinais Qt** para a UI reagir a
  eventos do pipeline (ex.: `IDownloadModelos` → progresso/conclusão/erro;
  `IFoundation` → `novaTranscricao`, `falanteAtivoAlterado`, `sessaoCarregada`). Como
  o Qt proíbe herança múltipla de QObject, essas portas são **QObject abstratos** e o
  concreto herda da porta (não de QObject), com um `.cpp` âncora para a vtable/moc.

Detalhe e justificativa:
[`docs/adr/0001-portas-runtime-qobject-vs-interfaces-puras.md`](../src/branch/main/docs/adr/0001-portas-runtime-qobject-vs-interfaces-puras.md).

---

## SOLID na prática

| Princípio | Como aparece no projeto |
|---|---|
| **SRP** | `ProcessadorComandos` só trata voz; `InjetorTexto` só escreve no sistema; `GerenciadorBanco` só persiste. |
| **OCP** | Família de `IFormatador` (txt/md/json/srt/pdf) e de motores STT (`IMotorTranscricao`) - novos formatos/engines sem editar o núcleo. |
| **LSP** | Substituibilidade das implementações de porta; Null Object explícito em vez de override silencioso. |
| **ISP** | Interfaces segregadas, ≤ 5 métodos (ex.: `IRepositorioSegmentos` separada de `IRepositorioSessao`). |
| **DIP** | Frontend e Middleware dependem das portas da Foundation; concretos injetados (construtor/factory). |

---

## Tratamento de erros: `std::expected<T, E>`

Portas que **podem falhar** não retornam `bool` opaco - retornam
`std::expected<T, ErroX>` com **enum de erro por domínio** (ADR-0003):

- `ErroDb` - persistência SQLite (ex.: `SenhaIncorreta`, `BancoCorrompido`, `IoFalhou`).
- `ErroCripto` - cifra/decifra/KDF (ex.: `AutenticacaoFalhou`, `ChaveInvalida`, `EntropiaIndisponivel`).
- `ErroModelo` - download/validação (ex.: `RedeFalhou`, `ChecksumInvalido`, `Cancelado`).
- `ErroArmazenamento` - keystore (ex.: `Indisponivel`, `Bloqueado`).

Isso permite que o chamador **distinga a causa** e reaja (senha errada → re-pedir;
banco corrompido → restaurar backup) - crítico em contexto médico, onde confundir
"indisponível" com "não existe" pode destruir o acesso ao prontuário. Predicados
sim/não (ex.: `estaCapturando()`) continuam `bool` por serem consultas, não operações
falíveis. Detalhe:
[`docs/adr/0003-error-handling-std-expected-portas-falíveis.md`](../src/branch/main/docs/adr/0003-error-handling-std-expected-portas-falíveis.md).

---

## Pipeline de dados (visão de alto nível)

O fluxo de transcrição é paralelo e cifra cada segmento antes de persistir:

```
Microfone (16 kHz PCM)
  → fila lock-free (moodycamel::ConcurrentQueue)
  → pré-processo (normalização + VAD)
  → STT ao vivo (sherpa-onnx Whisper large-v3 ONNX, GPU/CUDA,
      chunking VAD-driven ~10s, decode intermediário → linha provisória na UI)
  → stop: diarização em lote (sherpa-onnx OfflineSpeakerDiarization:
      pyannote-segmentation-3.0 + CAM++ + FastClustering, CPU multi-thread)
  → rotulação: pessoa_0, pessoa_1, ... (renomeio manual na UI)
  → criptografia por segmento (AES-256-GCM)
  → persistência (SQLite WAL)
  → export: SRT (timecode relativo) + TXT (dd/MM/yyyy - HH:mm:ss.zzz | falante)
  → atualização da UI (sinais Qt na thread principal)
```

O detalhamento (modelo de threading, prioridades de CUDA stream, pontos de
instrumentação de latência P50/P95/P99) está em
[`docs/ARCHITECTURE.md`](../src/branch/main/docs/ARCHITECTURE.md).

---

## Wayland-native

A injeção de texto em prontuários eletrônicos usa **DBus**
(`org.kde.KWin.FakeInput`), sem qualquer dependência de X11. A abordagem robusta para
texto Unicode em PT-BR é **clipboard + Ctrl+V sintético**, com o hint
`x-kde-passwordManagerHint=secret` para não vazar PII ao histórico do clipboard. Ver
[Segurança e LGPD](Seguranca-e-LGPD).

---

## Decisões arquiteturais (ADRs)

| ADR | Tema |
|---|---|
| [0001](../src/branch/main/docs/adr/0001-portas-runtime-qobject-vs-interfaces-puras.md) | Portas de runtime QObject (sinais) vs. interfaces puras ISP. |
| [0002](../src/branch/main/docs/adr/0002-chave-mestra-no-keystore-do-so.md) | Chave-mestra no keystore do SO (não em QSettings). |
| [0003](../src/branch/main/docs/adr/0003-error-handling-std-expected-portas-falíveis.md) | `std::expected<T, E>` com enum por domínio em portas falíveis. |
| [0004](../src/branch/main/docs/adr/0004-iaudioframe.md) | Modelagem do frame de áudio (`IAudioFrame`). |

> **Estado atual.** Auditorias internas registram a `JanelaPrincipal` como ponto de
> acoplamento alto (refatoração prevista - extrair `SpeakerListPanel`,
> `LiveAudioPreview`, `ExportCoordinator`). Ver
> [`docs/auditoria/A02_clean_arch.md`](../src/branch/main/docs/auditoria/A02_clean_arch.md)
> e [`docs/auditoria/A07_acoplamento.md`](../src/branch/main/docs/auditoria/A07_acoplamento.md).

---

[← Voltar ao Home](Home) · Próximo: [Segurança e LGPD](Seguranca-e-LGPD)

---

*Revisão: 2026-06-18 · Owner: technical-writer · Deriva de `docs/ARCHITECTURE.md`, `docs/CONTRACT.md` e `docs/adr/`.*
