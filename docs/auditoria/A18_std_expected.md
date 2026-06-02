# A18 — Error Handling Modernization: auditoria de `std::expected`

**Data:** 2026-06-02
**Autor:** security-engineer (W7)
**Escopo:** uso de `std::expected<T,E>` vs `bool` opaco / exceções nas portas Foundation e adaptadores.
**Modo:** somente leitura. Nenhum código modificado.
**Referência de design:** ADR-0003 (enum de erro POR DOMÍNIO), lição ID-169 (fail-secure por TIPO), CLAUDE.md §W2.

---

## 0. Sumário executivo

O projeto **já tem uma base madura** de `std::expected` nas portas de **segurança e persistência**
(cripto, armazenamento seguro, banco, download de modelos). São 4 enums de erro por domínio
bem desenhados (`ErroCripto`, `ErroArmazenamento`, `ErroDb`, `ErroModelo`) com semântica
fail-secure por tipo. Cobertura medida: **158 ocorrências** de `std::expected`/enums de erro
em `include/` + `src/`.

O `bool` opaco remanescente concentra-se em **três classes**:

| Classe | Veredito | Risco |
|---|---|---|
| `inicializar()`/`detectarVoz()`/`estaAtiva()` de motores e estágios DSP | `bool` **correto** (predicado ou fallback graceful) na maioria | Baixo |
| `IMotorTranscricao::carregarModelo()` | `bool` **engole a causa** — gap real | **Médio** |
| `IFoundation::inicializar()` / `iniciarSessao()` | `bool` **mistura best-effort com fatal** — gap mais sério | **Alto** (mascara falha de modelo/entropia) |

Conclusão: **não migrar em massa**. Migrar cirurgicamente os 2 gaps com causas
distinguíveis (`carregarModelo`, `Foundation::inicializar`); manter `bool` onde é predicado
ou fallback intencional.

---

## 1. Inventário — APIs que JÁ usam `std::expected` (corretas) ✓

| Porta / método | Tipo de retorno | Enum | Local |
|---|---|---|---|
| `ICriptografia::criptografarTexto` | `expected<QByteArray, ErroCripto>` | ErroCripto | `include/foundation/ICriptografia.hpp` |
| `ICriptografia::descriptografarTexto` | `expected<SecureString, ErroCripto>` | ErroCripto | idem |
| `ICriptografia::criptografarArquivo` | `expected<void, ErroCripto>` | ErroCripto | idem |
| `ICriptografia::descriptografarArquivo` | `expected<QByteArray, ErroCripto>` | ErroCripto | idem |
| `IArmazenamentoSeguro::armazenar` | `expected<void, ErroArmazenamento>` | ErroArmazenamento | `include/foundation/IArmazenamentoSeguro.hpp` |
| `IArmazenamentoSeguro::recuperar` | `expected<optional<QString>, ErroArmazenamento>` | ErroArmazenamento | idem |
| `IArmazenamentoSeguro::remover` | `expected<void, ErroArmazenamento>` | ErroArmazenamento | idem |
| `IRepositorioSessao::abrirBanco` | `expected<void, ErroDb>` | ErroDb | `include/foundation/IRepositorioSessao.hpp` |
| `IRepositorioSessao::salvarSessao` | `expected<void, ErroDb>` | ErroDb | idem |
| `IRepositorioSessao::carregarSessao` | `expected<void, ErroDb>` | ErroDb | idem |
| `IRepositorioSessao::listarSessoes` | `expected<QStringList, ErroDb>` | ErroDb | idem |
| `IRepositorioSessao::deletarSessao` | `expected<void, ErroDb>` | ErroDb | idem |
| `IRepositorioSegmentos::salvarSegmento` | `expected<void, ErroDb>` | ErroDb | `include/foundation/IRepositorioSegmentos.hpp` |
| `IRepositorioAliasMap::*` | `expected<..., ErroDb>` | ErroDb | `include/foundation/IRepositorioAliasMap.hpp` |
| `IDownloadModelos::baixarModelo` | `expected<void, ErroModelo>` | ErroModelo | `include/foundation/IDownloadModelos.hpp` |
| `resolverChaveMestra(...)` | `expected<QString, ErroArmazenamento>` | ErroArmazenamento | `src/backend/resolvedor_chave_mestra.cpp` |

**Qualidade do design (referência):** os 4 enums distinguem causas que mudam a reação do
chamador — exatamente o critério correto. Exemplos exemplares:

- `ErroArmazenamento`: `Indisponivel` (keyring fora → **NÃO gerar chave nova**) vs `optional` vazio
  (não existe → migra/gera). A confusão dos dois seria catastrófica (banco antigo ilegível). A
  tipagem previne por construção.
- `ErroCripto`: `AutenticacaoFalhou` (tamper) ≠ `Ok("")` (plaintext vazio legítimo) — fechou a
  ambiguidade do ID-238.
- `ErroDb`: `SenhaIncorreta` vs `SenhaVazia` vs `NaoEncontrado` vs `IoFalhou` — cada um guia uma
  reação de UI/segurança distinta.

Este conjunto é o **padrão de referência** para os gaps abaixo. Nada a fazer aqui.

---

## 2. APIs com `bool` opaco que DEVERIAM migrar para `std::expected`

### GAP-1 — `IFoundation::inicializar()` / `iniciarSessao()` — severidade ALTA

**Local:** `include/foundation/IFoundation.hpp:35-36`, `src/foundation/foundation.cpp:179,506`

```
[[nodiscard]] virtual bool inicializar()   = 0;
[[nodiscard]] virtual bool iniciarSessao() = 0;
```

**Problema 1 (fail-open mascarado em `inicializar`):** o corpo retorna `true` MESMO quando o
modelo STT falha ao carregar (`foundation.cpp:255` — `carregarModelo` retorna false só loga
`qCritical`, não propaga). O chamador recebe `true` e crê que o app está operacional, quando na
verdade a transcrição está morta. As causas reais de falha são **distinguíveis e exigem reações
diferentes**:

| Causa | Reação esperada do chamador |
|---|---|
| Modelo não encontrado / path vazio | Abrir Wizard de download |
| Modelo presente mas `carregarModelo` falhou (VRAM/pool insalubre) | Erro fatal, sugerir CPU/modelo menor |
| Exceção (`catch (std::exception&)`) | Hoje vira `false` genérico + sinal `erroOcorrido` |

Hoje só a exceção vira `false`; os dois primeiros viram `true` silencioso. É um **fail-open**
em camada de inicialização — anti-pattern.

**Problema 2 (`iniciarSessao` com falha de entropia confundida com falha de captura):**
`foundation.cpp:509-526` retorna `false` em DOIS casos colapsados:

- `RAND_bytes` falhou (ID-236) → **entropia indisponível**, cifra abortada (fail-secure correto,
  mas a causa some).
- `capturador->iniciar()` falhou → microfone/dispositivo indisponível.

O chamador não consegue distinguir "não há entropia segura para cifrar a sessão" (problema de
segurança grave) de "não achei microfone" (problema de UX recuperável). Ambos viram `false`.

**Recomendação:** introduzir `enum class ErroFoundation` por domínio (ADR-0003) e migrar ambos:

```
enum class ErroFoundation {
    ModeloAusente,        // path vazio/inexistente → Wizard
    ModeloFalhouCarregar, // carregarModelo() falhou → fatal/sugerir alternativa
    EntropiaIndisponivel, // RAND_bytes falhou em iniciarSessao → fail-secure
    CapturaIndisponivel,  // capturador->iniciar() falhou → microfone
    JaInicializado,       // re-entrância
    FalhaInterna          // catch(std::exception) — mapeado de exceção
};
// [[nodiscard]] virtual std::expected<void, ErroFoundation> inicializar() = 0;
// [[nodiscard]] virtual std::expected<void, ErroFoundation> iniciarSessao() = 0;
```

**Nota de cuidado:** `IFoundation` é `QObject` abstrato (ADR-0001) — a migração troca só o tipo de
retorno dos 2 métodos não-slot; não toca a herança nem os sinais. Atualizar `app_bootstrap`/UI e
o `.cpp` âncora. Existe `signals: erroOcorrido(QString)` que hoje carrega a causa em texto livre;
com o enum, o texto vira opcional/telemetria e a decisão passa a ser por tipo.

---

### GAP-2 — `IMotorTranscricao::carregarModelo()` — severidade MÉDIA

**Local:** `include/foundation/IMotorTranscricao.hpp` (`virtual bool carregarModelo(...) = 0`)
Implementações: `motor_whisper.cpp:55`, `motor_vosk.cpp:59`, `motor_parakeet.cpp:60`,
`motor_qwen3_asr.cpp:60`, `motor_faster_whisper.cpp:187`.

**Problema:** todas as 5 implementações colapsam causas claramente distintas em `false`:

| Causa observada no código | Implementações |
|---|---|
| Caminho vazio / arquivo (ou dir) inexistente | todas |
| Backend nativo lançou / objeto nulo (`vosk_model_new` nulo, `Ort::Session` exceção) | vosk, parakeet, qwen3, faster |
| Pool insalubre / VRAM insuficiente (`pool->saudavel() == false`) | whisper |

A pergunta da tarefa — *"`carregarModelo()` retorna bool — certo?"* — **resposta: NÃO**. As causas
mudam a reação (Wizard de re-download vs sugerir modelo menor vs erro de build sem backend). Este é
o consumidor direto do GAP-1: hoje o `false` aqui é silenciosamente ignorado em
`Foundation::inicializar`.

**Recomendação:** `expected<void, ErroModeloCarga>` com enum por domínio:

```
enum class ErroModeloCarga {
    CaminhoInvalido,      // vazio ou inexistente → re-download
    BackendIndisponivel,  // build sem HAS_VOSK/HAS_PARAKEET (#else stub) → config
    FormatoInvalido,      // ONNX/GGUF não carregou (Ort::Session lançou) → arquivo corrompido
    RecursoInsuficiente   // pool->saudavel()==false (VRAM/RAM) → sugerir modelo menor/CPU
};
```

`HotSwapModel::trocarModelo` (`hot_swap_model.cpp:28,87`) é call site e já tem o RAII guard do flag
`emTroca_`; a migração mantém o guard e troca o `bool sucesso` por inspeção do `expected` —
melhora a mensagem ao usuário na troca de modelo em runtime.

**Prioridade de migração entre as 5 impls:** começar por `MotorWhisper` (default em produção) e
`MotorVosk`/`MotorParakeet` (ONNX), depois os stubs.

---

## 3. APIs com `bool` opaco que estão CORRETAS (NÃO migrar)

Critério (ADR-0003 / lição W2): `bool` é correto quando é **predicado** (consulta sim/não) ou
quando representa um **fallback graceful intencional** sem causas que mudem a reação do chamador.

| Método | Por que `bool` é correto |
|---|---|
| `IMotorTranscricao::modeloCarregado()` | Predicado puro (estado atual). `expected` aqui seria ruído. |
| `IFoundation::estaAtiva()` | Predicado de estado de sessão. |
| `IProcessadorVAD::detectarVoz()` | Predicado de classificação (há voz no frame? sim/não). Não falha. |
| `ProcessadorVAD::inicializar(int)` | Sempre `true`; configuração trivial sem I/O nem causa de falha. `void` seria até mais honesto, mas `bool` é inócuo. |
| `SupressorRuido::inicializar(int)` | Retorna disponibilidade do estado RNNoise (`st != nullptr`) — é efetivamente um predicado de disponibilidade; consumo é best-effort (DSP opcional). |
| `IMotorDiarizacao::inicializar()` | Best-effort: o pipeline funciona em modo placeholder/stub sem o modelo ECAPA (ID-10). Falha = degrade graceful, sem ramificação de causa. Borderline — ver §4. |
| `GerenciadorEmbeddings::inicializarONNX()` | **Fallback graceful documentado** (ID-164): `false` = mantém modo stub. O contrato é "consegui ativar ONNX? sim/não", não "por que falhou". `bool` correto. |
| `VadSilero::inicializar()` | Idem: `false` = fallback RMS. Distingue (ausência vs exceção vs build sem ONNX) só em log; o chamador faz a MESMA coisa (usar RMS). `bool` correto. |
| `IAudioCaptura::iniciar()` | Borderline — ver §4. Hoje a causa vai pelo sinal `erro(QString)`; o `bool` é só "começou?". Aceitável porque já há canal de erro assíncrono. |
| `HotSwapModel::trocarModelo()` | Contrato deliberado (ID-166): engole exceção e retorna `bool` para preservar o contrato do chamador + RAII guard. Migra junto SE GAP-2 migrar. |

---

## 4. Casos borderline (decisão do líder)

Dois métodos são defensáveis em ambas as direções; recomendo manter `bool` por enquanto, mas
registro o trade-off:

1. **`IAudioCaptura::iniciar()`** — já existe `signals: erro(QString)` que carrega a causa
   assincronamente (`capturador_audio.cpp:38,49`). Migrar para `expected` duplicaria o canal de
   erro. **Recomendação: manter `bool`**, pois a captura é orientada a eventos (Qt signals) e o
   `bool` é só o ack síncrono de "iniciou". Se o GAP-1 (`iniciarSessao`) for migrado, a causa de
   captura pode ser derivada do sinal — não precisa de `expected` aqui.

2. **`IMotorDiarizacao::inicializar()`** — hoje best-effort. Se no futuro a diarização passar a ser
   requisito clínico hard (não placeholder), aí sim faz sentido `expected` distinguindo "modelo
   ECAPA ausente" de "ONNX falhou". **Hoje: manter `bool`** (degrade graceful é o contrato vigente).

> Por preferência de projeto (CLAUDE.md global), decisões de design não são tomadas pelo agent.
> Os GAP-1/GAP-2 e estes borderlines devem ser confirmados pelo líder antes de qualquer
> implementação (esta auditoria não modifica código).

---

## 5. Recomendações priorizadas

| # | Ação | Severidade | Esforço | Dependências |
|---|---|---|---|---|
| R1 | Migrar `IFoundation::inicializar()`/`iniciarSessao()` para `expected<void, ErroFoundation>` — elimina fail-open de modelo e colapso entropia-vs-captura | **Alta** | Médio (porta QObject + bootstrap + UI) | precisa de R2 para causa de modelo |
| R2 | Migrar `IMotorTranscricao::carregarModelo()` para `expected<void, ErroModeloCarga>` nas 5 impls + `HotSwapModel` | **Média** | Médio (5 adapters + 2 call sites) | independente; habilita R1 distinguir modelo |
| R3 | Confirmar com o líder os borderlines `IAudioCaptura::iniciar` e `IMotorDiarizacao::inicializar` (manter `bool` é a recomendação) | Baixa | Trivial | — |
| R4 | (Opcional) `ProcessadorVAD::inicializar` → `void` (nunca falha) — clareza, não segurança | Baixa | Trivial | — |

**Ordem sugerida de execução:** R2 → R1 (R1 consome o tipo de erro de R2 para distinguir
`ModeloAusente`/`ModeloFalhouCarregar`). Faseamento por sub-PR com build+suite verde entre cada
(padrão ID-118), limitando raio de explosão de call sites.

---

## 6. Gaps encontrados (resumo objetivo)

- **GAP-1 (Alta):** `Foundation::inicializar()` retorna `true` com modelo STT falho → **fail-open**.
  `iniciarSessao()` colapsa "entropia indisponível" (segurança) com "sem microfone" (UX).
- **GAP-2 (Média):** `IMotorTranscricao::carregarModelo()` engole 3-4 causas distinguíveis em `false`
  em todas as 5 implementações; é o consumidor cuja falha o GAP-1 ignora.
- **Sem gap:** toda a superfície de cripto/armazenamento/banco/download já usa `expected` com enums
  por domínio fail-secure — padrão de referência, nada a corrigir.

**Métrica final:** 16+ assinaturas de porta já em `expected` (158 ocorrências). 2 superfícies de
inicialização (Foundation + carregarModelo) restam como `bool` opaco com causas distinguíveis.
Predicados e fallbacks graceful (8+ métodos) corretamente permanecem `bool`.
