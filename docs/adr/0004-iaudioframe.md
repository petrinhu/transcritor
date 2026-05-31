# ADR-0004: `IAudioFrame` como tipo de quadro de áudio do pipeline

- **Status:** Aceito
- **Data:** 2026-05-31
- **Decisores:** Petrus (líder supremo) — decisão "Opção C" da Onda W6
- **Contexto técnico:** ID-13 (W6). Precedente: ID-231 (`ZeroingAllocator`/`SecureVec`), ID-176 (`SecureBuffer` no pipeline).

## Contexto

O pipeline de áudio (captura → supressão → VAD → STT → diarização) trafega o PCM
como `std::vector<float>` cru nas assinaturas das portas:
`IMotorTranscricao::transcrever(const std::vector<float>&, …)` e
`IMotorDiarizacao::extrairEmbedding(const std::vector<float>&)`. Isso tem três
problemas em contexto médico:

1. **Metadados implícitos.** `sampleRate` e número de canais não viajam com o áudio —
   são pressupostos (16 kHz, mono) espalhados em constantes mágicas (`16000 * 3`) e
   comentários. Trocar a taxa de amostragem ou suportar estéreo exigiria caçar cada
   pressuposto.
2. **Tipo de container fixo na assinatura.** `std::vector<float>` cru não carrega a
   garantia de zeroização LGPD. O ID-231 criou `SecureVec<float>` (com
   `ZeroingAllocator`) e o ID-176 envolve o PCM em `SecureBuffer` *dentro* dos métodos,
   mas a **assinatura da porta** ainda promete `std::vector<float>` comum — o segredo só
   é protegido por disciplina do implementador, não pelo tipo.
3. **Ausência de um vocabulário ubíquo** para "quadro de áudio" — DDD: o conceito
   central do domínio de captura não tem nome próprio no código.

`IAudioFrame` dá nome ao conceito, transporta os metadados junto com as amostras e
**fixa `SecureVec<float>` (ZeroingAllocator) no campo `pcm`** — a garantia de zeroização
passa a ser parte do contrato de tipo, não do cuidado do chamador.

## Decisão

Introduzir `struct IAudioFrame` na Foundation (`include/foundation/IAudioFrame.hpp`):

```cpp
struct IAudioFrame {
    SecureVec<float> pcm;        // ZeroingAllocator — zeroing no dtor/realloc
    int sampleRate = 16000;
    int canais     = 1;
    IAudioFrame() = default;
    explicit IAudioFrame(std::vector<float> data, int sr = 16000, int ch = 1);
};
```

As portas de consumo de áudio passam a falar `IAudioFrame`:

- `IMotorTranscricao::transcrever(IAudioFrame&&, const QString& idioma)` — **by-value
  move**: a transcrição é dona temporária do quadro e seu `pcm` (`SecureVec`) é zerado
  ao fim da chamada (RAII), inclusive em exceção. Move evita cópia do PCM.
- `IMotorDiarizacao::extrairEmbedding(const IAudioFrame&)` — **por referência const**:
  a diarização apenas lê o PCM (passa `.data()`/`.size()` ao ONNX), não retém o quadro.

`Foundation::processarBufferCompleto(IAudioFrame frame)` recebe o quadro (move) e o
distribui aos estágios.

## Opções consideradas

1. **(A) Manter `std::vector<float>` cru.** Status quo. Rejeitada: perpetua os três
   problemas — metadados implícitos, sem garantia de zeroização no tipo, sem vocabulário.
2. **(B) `struct IAudioFrame { std::vector<float> pcm; int sampleRate; int canais; }`
   com `std::vector` comum.** Carrega metadados e dá nome ao conceito, mas **não** fixa
   `SecureVec` — a zeroização LGPD continua dependendo de `SecureBuffer` manual dentro de
   cada método. Rejeitada: resolve 2 dos 3 problemas, deixa o mais crítico (PII de voz
   órfã no heap em reallocs) fora do contrato de tipo.
3. **(C — escolhida) `struct IAudioFrame` com `SecureVec<float> pcm` + metadados +
   ctor de conveniência a partir de `std::vector<float>`.** Resolve os três: vocabulário
   ubíquo, metadados explícitos, e **zeroização garantida por tipo** (todo realloc/dtor do
   `pcm` passa pelo `ZeroingAllocator`). O ctor `explicit IAudioFrame(std::vector<float>)`
   dá caminho de migração suave a partir dos call sites que ainda produzem `vector` cru
   (ex.: `converterParaFloat`).

## Consequências

**Positivas:**

- PII de voz fail-secure **por construção** na assinatura da porta — não depende mais de
  envolver manualmente em `SecureBuffer` (ID-176 deixa de ser disciplina e vira tipo).
- `sampleRate`/`canais` viajam com o áudio — base para suportar outras taxas/estéreo sem
  caçar constantes mágicas; reduz acoplamento a "16 kHz mono" pressuposto.
- Nome de domínio único (`IAudioFrame`) para o quadro de áudio (ubiquitous language).
- `transcrever(IAudioFrame&&)` documenta na assinatura que a transcrição consome o quadro
  (ownership claro), permitindo zeroização determinística ao fim da chamada.

**Custo aceito:**

- Migração de assinatura nas duas portas + todos os adapters (`MotorWhisper`,
  `MotorFasterWhisper`, `MotorDiarizacao`) e mocks de teste que as implementam — one-way
  door de assinatura, feito de uma vez nesta onda.
- O ctor `explicit IAudioFrame(std::vector<float>)` copia `vector→SecureVec` (begin/end)
  no ponto de entrada do pipeline; o custo é uma cópia única por quadro de ~3 s (aceitável
  ante o ganho de segurança). Movimentos internos posteriores não copiam.

**Riscos / atenção:**

- `extrairEmbedding(const IAudioFrame&)` passa `frame.pcm.data()` ao ONNX; `SecureVec`
  expõe `.data()`/`.size()` idênticos a `std::vector`, então a integração ONNX é
  transparente. Confirmar que nenhum call site assumia o tipo concreto `std::vector` do
  retorno (o retorno de embedding permanece `std::vector<float>` — não-PII, é vetor de
  características, não áudio).
- Doctor-lock e outros produtores de `vector<float>` cru passam a construir
  `IAudioFrame{std::move(buffer)}` no call site.

## Reversibilidade

One-way door de assinatura (igual ao ADR-0003): reverter exige tocar todos os call sites e
mocks de novo. Por isso a decisão sobe ao líder. A *forma* do struct é two-way dentro de
limites (adicionar campo de metadado é aditivo; trocar o tipo de `pcm` ou o modo de
passagem `&&`/`const&` não é).
