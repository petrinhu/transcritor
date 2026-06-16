# Spike sherpa-onnx — prova-de-vida (STT + diarização na GPU desta máquina)

**Data:** 2026-06-16
**Tipo:** spike exploratório descartável (prova-de-vida). NÃO é build de produção.
**Objetivo:** validar empiricamente, ANTES de reescrever R1/R2, que a stack **sherpa-onnx (k2-fsa, Apache-2.0) sobre onnxruntime** roda na máquina-alvo cobrindo:
1. STT — Whisper large-v3 ONNX INT8 na **GPU (CUDA)**.
2. Diarização — `OfflineSpeakerDiarization` separando 2 vozes (speaker_0/speaker_1), reusando o embedding CAM++ 3D-Speaker (mesmo modelo já adotado no projeto, ver memória `project_diarizacao_real.md`).
3. Documentar a **API C++ real** (assinaturas + provider CUDA + linkagem) para a reescrita.

**Veredito (resumo no topo):** **GO** — com 1 ressalva dura de VRAM (margem ~300-900 MiB em 4 GB) e 1 fator decisivo a favor (o desktop KDE roda na iGPU Intel; a RTX 3050 fica ~100% livre p/ compute). Detalhe e fallbacks na seção [Veredito](#veredito-go--no-go).

> Tudo foi feito em `/tmp/spike-sherpa` (isolado). **Zero alteração no código de produção, zero commit, zero git que altere estado.** Modelos NÃO foram baixados para dentro do repo.

---

## 1. Ambiente testado

| Componente | Versão / valor |
|---|---|
| GPU | NVIDIA GeForce RTX 3050 Laptop, **4096 MiB** VRAM |
| Driver NVIDIA | **595.80** (reporta "CUDA Version: 13.2" — capability do driver, não do runtime usado) |
| sherpa-onnx | **1.13.3+cuda12.cudnn9** (wheel pré-compilada CUDA, índice oficial k2-fsa) |
| onnxruntime (embutido na wheel) | **1.24.4** (build com EP CUDA + TensorRT) |
| CUDA runtime efetivo | **CUDA 12** (libs via wheels `nvidia-*-cu12`) |
| cuDNN | **9.23.2.1** (wheel `nvidia-cudnn-cu12`) |
| cuBLAS | **12.9.2.10** (wheel `nvidia-cublas-cu12`) |
| Python (venv do spike) | 3.14.5 (wheel cp314 existe) |
| Compilador C++ | g++ `-std=c++23` (mesmo padrão do projeto) |
| SO | Fedora, KDE Plasma 6 / Wayland |

**Achado de infraestrutura decisivo:** durante todo o spike, `nvidia-smi` mostrou **1 MiB** de VRAM usada em idle. Esta máquina é Optimus/PRIME — o **compositor KDE/Wayland roda na iGPU Intel**, e a RTX 3050 dedicada fica praticamente 100% disponível para compute. Isso é o oposto do pior caso (GPU única dividida com o desktop) e amplia muito a margem real de VRAM.

### 1.1 Resolução de dependências CUDA (importante para R1/R2)

A `libonnxruntime_providers_cuda.so` (315 MB, vem na wheel) tem dependência dinâmica de 6 libs CUDA 12:
`libcublas.so.12`, `libcublasLt.so.12`, `libcurand.so.10`, `libcufft.so.11`, `libcudart.so.12`, `libcudnn.so.9`.

O sistema (ollama em `/usr/local/lib/ollama/`) **só** fornecia cublas/cublasLt/cudart (CUDA 12.8) e um cudnn.so.9 do bundle **CUDA 13** — **faltavam `libcurand.so.10` e `libcufft.so.11` da família CUDA 12**. Misturar runtime 12 com cudnn 13 é frágil. Solução limpa e reprodutível adotada no spike: instalar o conjunto casado via pip wheels NVIDIA:

```bash
pip install nvidia-cublas-cu12 nvidia-cuda-runtime-cu12 nvidia-curand-cu12 \
            nvidia-cufft-cu12 nvidia-cuda-nvrtc-cu12 "nvidia-cudnn-cu12==9.*"
```

Depois, `LD_LIBRARY_PATH` apontando para os dirs `nvidia/*/lib` + o `sherpa_onnx/lib` resolveu **todas as 6** dependências (verificado por `ldd`). **As libs CUDA do ollama NÃO foram suficientes sozinhas** — registrar isto no plano de empacotamento (R2).

---

## 2. STT — Whisper large-v3 ONNX na GPU

### 2.1 Modelo
- Pacote oficial `sherpa-onnx-whisper-large-v3.tar.bz2` (1.07 GB compactado). **Só contém INT8** (não há fp32 no tarball):
  - `large-v3-encoder.int8.onnx` — **732 MB**
  - `large-v3-decoder.int8.onnx` — **962 MB**
  - `large-v3-tokens.txt` — 800 KB
- Pesos somam **~1.7 GB em disco**.

### 2.2 Como foi rodado (Python binding — API idêntica ao C++)
```python
rec = sherpa_onnx.OfflineRecognizer.from_whisper(
    encoder=".../large-v3-encoder.int8.onnx",
    decoder=".../large-v3-decoder.int8.onnx",
    tokens=".../large-v3-tokens.txt",
    language="pt", task="transcribe",
    num_threads=4, provider="cuda")
s = rec.create_stream(); s.accept_waveform(sr, audio); rec.decode_stream(s)
print(s.result.text)
```

### 2.3 Confirmação de execução real na GPU (não fallback CPU)
`nvidia-smi --query-compute-apps` mostrou o processo Python **e** o binário C++ como **compute-apps** na RTX 3050 durante a inferência (656 MiB no Python durante o load; 140 MiB no C++ no init). Prova de que o `CUDAExecutionProvider` foi aceito.

### 2.4 Latência e VRAM medidas

| Cenário | Provider | Áudio | infer_time | RTF | VRAM pico |
|---|---|---|---|---|---|
| Frase curta | **CUDA** | 14.05 s | 4.62 s | **0.329** | **3755 MiB** |
| Frase curta (2ª passada) | CUDA | 14.05 s | 4.51 s | 0.321 | — |
| Frase longa (> janela 30 s) | **CUDA** | 48.41 s | 9.82 s | **0.203** | **3343 MiB** |
| Binário **C++ puro** | **CUDA** | 14.05 s | — | — | **3211 MiB** |
| Frase curta | **CPU** | 14.05 s | 27.67 s | **1.969** | n/a |

Observações:
- **GPU ~6x mais rápida que CPU.** RTF GPU 0.20-0.33 (mais rápido que tempo real); RTF CPU ~1.97 (**inutilizável** para uso interativo).
- **VRAM pico não cresce com o áudio:** o longo (48s) deu pico *menor* (3343) que o curto (3755). O pico é dominado por **carga de pesos + workspace do onnxruntime**, não pelo comprimento. Oscila ~3.2-3.8 GB entre execuções (alocador do ORT).
- Load (criar o recognizer, inclui init CUDA + alocação) **~7-8 s** — custo único de inicialização, não por inferência.

### 2.5 Transcrição obtida (amostra)
Áudio sintético via `espeak-ng -v pt-br` (TTS robótico — qualidade pt-BR fina será validada depois com áudio REAL do líder; aqui só prova que o pipeline transcreve texto legível). Frase curta:

> **"Paciente do sexo feminino, 42 anos, apresenta dor torácica e dispineia. Pressão arterial 140 por 90. Solicito eletrocardiograma e tropolina."**

Original ditado: "...dispneia... troponina". Os erros ("dispineia", "tropolina") são do **espeak** (pronúncia robótica que o Whisper transcreveu fielmente), **não** do modelo. Texto idêntico em CPU, GPU e no binário C++ (qualidade independe do provider). Em áudio longo a degradação foi maior, pelo mesmo motivo (espeak fica pior em frases longas).

---

## 3. Diarização — OfflineSpeakerDiarization (2 vozes)

### 3.1 Modelos
- Segmentação: `sherpa-onnx-pyannote-segmentation-3-0/model.onnx` — **5.8 MB** (pyannote-segmentation-3.0).
- Embedding: `3dspeaker_speech_campplus_sv_zh_en_16k-common_advanced.onnx` — **27 MB** = **CAM++ advanced**, o MESMO modelo de produção ratificado (EER 0.50%, ver `project_diarizacao_real.md`).

### 3.2 Como foi rodado
```python
cfg = sherpa_onnx.OfflineSpeakerDiarizationConfig(
    segmentation=sherpa_onnx.OfflineSpeakerSegmentationModelConfig(
        pyannote=sherpa_onnx.OfflineSpeakerSegmentationPyannoteModelConfig(model=SEG),
        provider="cuda", num_threads=4),
    embedding=sherpa_onnx.SpeakerEmbeddingExtractorConfig(model=EMB, provider="cuda", num_threads=4),
    clustering=sherpa_onnx.FastClusteringConfig(threshold=0.5),  # ou num_clusters=2
    min_duration_on=0.2, min_duration_off=0.3)
sd = sherpa_onnx.OfflineSpeakerDiarization(cfg)
segs = sd.process(audio).sort_by_start_time()   # -> lista de {start, end, speaker}
```

### 3.3 Resultado — SEPAROU 2 VOZES

Áudio de teste = 4 turnos alternados de **timbres distintos** (espeak `pt-br+m3` masculino vs `pt-br+f4` feminino), 28.5 s:

```
   0.03 -  5.70  speaker_0   (m3)
   5.99 - 13.70  speaker_1   (f4)
  13.95 - 20.74  speaker_0   (m3)
  21.02 - 28.20  speaker_1   (f4)
[RESULT] speakers=2 labels=[0, 1]
```

Resultado **idêntico** com `threshold=0.5` (automático) e com `num_clusters=2` (fixo). Alternância m/f/m/f reconstruída corretamente. VRAM da diarização: **219 MiB** (modelos leves). Load ~1.9 s, infer 0.21 s.

> **Nota metodológica:** uma 1ª tentativa com vozes de timbre quase idêntico (`espeak -v pt-br` mudando só pitch/velocidade, mesmos formantes) detectou **1 speaker** — artefato do TTS, não da stack. Trocar para timbres realmente distintos (`+m3`/`+f4`) separou corretamente. **A capacidade de separação fica condicionada à diferença vocal real** (esperado de qualquer sistema de diarização); a calibração de threshold p/ vozes reais pt-BR é trabalho posterior (já previsto no projeto).

---

## 4. API C++ real (para R1/R2) — zero-Python

A wheel CUDA **traz os headers C/C++** em `sherpa_onnx/include/sherpa-onnx/c-api/`:
`cxx-api.h` (C++ idiomático, **`namespace sherpa_onnx::cxx`**) e `c-api.h` (C puro).
Para um projeto C++23, use a **CXX API**. **Validação definitiva: um binário C++ puro foi compilado e rodou o Whisper na GPU** (seção 4.4).

### 4.1 STT — `OfflineRecognizer` (cxx-api.h)
```cpp
namespace sherpa_onnx::cxx {

struct OfflineWhisperModelConfig {
  std::string encoder;            // large-v3-encoder.int8.onnx
  std::string decoder;            // large-v3-decoder.int8.onnx
  std::string language;           // "pt"
  std::string task = "transcribe";
  int32_t tail_paddings = -1;
  bool enable_token_timestamps = false;
  bool enable_segment_timestamps = false;
};

struct OfflineModelConfig {
  // ... transducer / paraformer / nemo_ctc ...
  OfflineWhisperModelConfig whisper;
  std::string tokens;             // large-v3-tokens.txt
  int32_t num_threads = 1;
  bool debug = false;
  std::string provider = "cpu";   // <<< setar "cuda" AQUI
  std::string model_type;         // pode deixar vazio p/ whisper
  // ...
};

struct OfflineRecognizerConfig {
  OfflineModelConfig model_config;
  // ... decoding_method, hotwords, etc.
};

struct OfflineRecognizerResult {
  std::string text;
  std::vector<float> timestamps;
  std::vector<std::string> tokens;
  std::string json;
  std::string lang;
  std::string emotion;
};

class SHERPA_ONNX_API OfflineRecognizer
    : public MoveOnly<OfflineRecognizer, SherpaOnnxOfflineRecognizer> {
 public:
  static OfflineRecognizer Create(const OfflineRecognizerConfig &config);
  OfflineStream CreateStream() const;
  OfflineStream CreateStream(const std::string &hotwords) const;
  void Decode(const OfflineStream *s) const;
  void Decode(const OfflineStream *ss, int32_t n) const;   // batch
  OfflineRecognizerResult GetResult(const OfflineStream *s) const;
  std::shared_ptr<OfflineRecognizerResult> GetResultPtr(const OfflineStream *s) const;
};

class SHERPA_ONNX_API OfflineStream
    : public MoveOnly<OfflineStream, SherpaOnnxOfflineStream> {
 public:
  void AcceptWaveform(int32_t sample_rate, const float *samples, int32_t n) const;
  void SetOption(const char *key, const char *value) const;
};

} // namespace sherpa_onnx::cxx
```

**Padrão de uso (STT):**
```cpp
using namespace sherpa_onnx::cxx;
OfflineRecognizerConfig cfg;
cfg.model_config.whisper.encoder  = ".../large-v3-encoder.int8.onnx";
cfg.model_config.whisper.decoder  = ".../large-v3-decoder.int8.onnx";
cfg.model_config.whisper.language = "pt";
cfg.model_config.whisper.task     = "transcribe";
cfg.model_config.tokens           = ".../large-v3-tokens.txt";
cfg.model_config.num_threads      = 4;
cfg.model_config.provider         = "cuda";   // fallback: "cpu"
auto rec = OfflineRecognizer::Create(cfg);
auto s   = rec.CreateStream();
s.AcceptWaveform(16000, samples.data(), (int32_t)samples.size());  // float [-1,1], 16 kHz mono
rec.Decode(&s);
auto r = rec.GetResult(&s);   // r.text
```
Verificação de sucesso de `Create`: o tipo é `MoveOnly`; checar `rec.Get() != nullptr` (handle C subjacente) antes de usar — no spike um handle nulo indicaria falha de criação.

### 4.2 Diarização — `OfflineSpeakerDiarization` (cxx-api.h)
```cpp
struct OfflineSpeakerSegmentationPyannoteModelConfig { std::string model; };

struct OfflineSpeakerSegmentationModelConfig {
  OfflineSpeakerSegmentationPyannoteModelConfig pyannote;
  int32_t num_threads = 1;
  bool debug = false;
  std::string provider = "cpu";   // "cuda"
};

struct SpeakerEmbeddingExtractorConfig {
  std::string model;              // campplus_advanced.onnx (CAM++)
  int32_t num_threads = 1;
  bool debug = false;
  std::string provider = "cpu";   // "cuda"
};

struct FastClusteringConfig {
  int32_t num_clusters = 0;       // >0 => nº de speakers conhecido (ignora threshold)
  float threshold = 0.5;          // usado quando num_clusters<=0 (nº desconhecido)
};

struct OfflineSpeakerDiarizationConfig {
  OfflineSpeakerSegmentationModelConfig segmentation;
  SpeakerEmbeddingExtractorConfig       embedding;
  FastClusteringConfig                  clustering;
  float min_duration_on = 0;
  float min_duration_off = 0;
};

struct OfflineSpeakerDiarizationSegment { float start; float end; int32_t speaker; };

class SHERPA_ONNX_API OfflineSpeakerDiarization
    : public MoveOnly<OfflineSpeakerDiarization, SherpaOnnxOfflineSpeakerDiarization> {
 public:
  static OfflineSpeakerDiarization Create(const OfflineSpeakerDiarizationConfig &config);
  int32_t GetSampleRate() const;                        // = 16000
  std::vector<OfflineSpeakerDiarizationSegment> Process(const float *samples, int32_t n) const;
  std::vector<OfflineSpeakerDiarizationSegment> Process(/* + callback de progresso */) const;
  // SetConfig(...) p/ atualizar clustering em runtime
};
```
`Process` retorna direto o `std::vector` de segmentos (cada um com `start/end/speaker`). Há também a C-API (`SherpaOnnxOfflineSpeakerDiarizationProcessWithCallback`) com callback de progresso, útil para UI.

### 4.3 Provider CUDA — como setar
Em **toda** struct `*ModelConfig`/`*Config` há o campo `std::string provider`. Default `"cpu"`. **Setar `"cuda"`** ativa o `CUDAExecutionProvider`. Não há struct de opções de device id no CXX de alto nível (usa device 0). Se o CUDA falhar no load, o onnxruntime cai para CPU silenciosamente — **R1/R2 devem detectar o fallback** (ex.: medir presença na GPU via NVML, ou expor `debug=true` no 1º load e parsear o log do ORT) para não rodar a 1.97×RTF sem avisar. Política recomendada: `provider="cuda"` com fallback explícito controlado pelo `DetectorGPU` já existente no projeto.

### 4.4 Linkagem (validada — compilou e rodou)
Binário C++ puro de teste:
```bash
g++ -std=c++23 -O2 cxx_stt.cc -o cxx_stt \
    -I<sherpa>/include \
    -L<sherpa>/lib -lsherpa-onnx-cxx-api -lsherpa-onnx-c-api -lonnxruntime \
    -Wl,-rpath,<sherpa>/lib
```
- `libsherpa-onnx-cxx-api.so` depende de `libsherpa-onnx-c-api.so` → `libonnxruntime.so`.
- Em **runtime**, além dessas, é preciso ter no `rpath`/`LD_LIBRARY_PATH`:
  - `libonnxruntime_providers_cuda.so`, `libonnxruntime_providers_shared.so` (carregadas dinamicamente pelo ORT quando provider=cuda),
  - e as 6 libs CUDA 12 + cuDNN 9 (seção 1.1).
- **Libs a distribuir** (da pasta `lib/` da wheel; ou do tarball C++ — ver 5.2):
  `libsherpa-onnx-cxx-api.so`, `libsherpa-onnx-c-api.so`, `libonnxruntime.so`,
  `libonnxruntime_providers_cuda.so`, `libonnxruntime_providers_shared.so`,
  (`libonnxruntime_providers_tensorrt.so` — opcional, só se for usar TensorRT).

**Resultado do binário C++ na GPU:**
```
[cxx] creating recognizer provider=cuda ...
[cxx] audio samples=224832 sr=16000
[CXX-TEXT]  Paciente do sexo feminino, 42 anos, apresenta dor torácica e dispineia. Pressão arterial 140 por 90. Solicito eletrocardiograma e tropolina.
```
Compute-app na GPU confirmado (`./cxx_stt, 140 MiB`). **Zero Python no caminho.**

---

## 5. Como obter os modelos e libs (URLs + SHA256 + tamanhos)

### 5.1 Modelos ONNX

| Modelo | Tamanho | SHA256 |
|---|---|---|
| `large-v3-encoder.int8.onnx` | 732 MB | `d531cf17248acc43e8c09b472a0877055e770877857a5332fc1304b36534ec85` |
| `large-v3-decoder.int8.onnx` | 962 MB | `ebc6bfd88e162a46cb3edee8a7e727e1dcbc65cabecb19e2573695e4d495e1af` |
| `large-v3-tokens.txt` | 800 KB | `b34b360dbb493e781e479794586d661700670d65564001f23024971d1f2fa126` |
| `pyannote-segmentation-3-0/model.onnx` | 5.8 MB | `220ad67ca923bef2fa91f2390c786097bf305bceb5e261d4af67b38e938e1079` |
| `3dspeaker_campplus...advanced.onnx` (CAM++) | 27 MB | `aa3cfc16963a10586a9393f5035d6d6b57e98d358b347f80c2a30bf4f00ceba2` |

URLs oficiais (GitHub releases k2-fsa/sherpa-onnx):
- Whisper: `.../releases/download/asr-models/sherpa-onnx-whisper-large-v3.tar.bz2` (1.07 GB compactado; expande p/ ~1.7 GB)
- Segmentation: `.../releases/download/speaker-segmentation-models/sherpa-onnx-pyannote-segmentation-3-0.tar.bz2` (6.96 MB)
- CAM++: `.../releases/download/speaker-recongition-models/3dspeaker_speech_campplus_sv_zh_en_16k-common_advanced.onnx` (28.28 MB)

> **Licenças (cross-check com `project_licenca_gpl_blocker.md`):** Whisper large-v3 = MIT (OpenAI). CAM++ 3D-Speaker = **Apache-2.0** (limpo, NÃO-aplicável a GPL — confirmado no projeto). pyannote-segmentation-3.0 = MIT, **mas** gated no HF e o projeto já classificou o risco LGPD (ID-299): gated/não baixado em runtime, sem transferência de PII. Reconfirmar a procedência do `.onnx` reembalado pelo sherpa antes do release.

### 5.2 Runtime sherpa-onnx + CUDA — duas vias para R1/R2
1. **Wheel Python** (usada no spike): `pip install sherpa-onnx==1.13.3+cuda12.cudnn9 -f https://k2-fsa.github.io/sherpa/onnx/cuda.html` (cp314, 224.5 MB). Serve para protótipo/validação; **traz headers C/C++ + .so**.
2. **Tarball C++ pré-compilado** (recomendado p/ build de produção, sem Python): `.../releases/download/v1.13.3/sherpa-onnx-v1.13.3-cuda-12.x-cudnn-9.x-linux-x64-gpu.tar.bz2` (**202 MB**). Contém libs + includes + exemplos CMake.
3. Libs CUDA 12 + cuDNN 9 (as 6 da seção 1.1): via wheels `nvidia-*-cu12` **ou** empacotar os `.so` no bundle do app (decisão de empacotamento R2, ligada à memória `feedback_app_distribuivel_canonico.md`).

---

## 6. Veredito GO / NO-GO

### **GO** (com ressalvas)

**Justificativa:**
1. **Cabe em 4 GB?** **Sim, mas apertado.** Pico de STT medido **3.2-3.8 GB** de 4.0 GB. Margem 300-900 MiB. **Fator decisivo a favor:** o desktop KDE roda na iGPU Intel (RTX em 1 MiB idle), então o modelo NÃO compete com o compositor — a margem real é maior do que num cenário GPU-única. Diarização (+219 MiB) é leve; **não rodar STT e diarização simultaneamente na GPU** (serializar) mantém o pico no teto do STT.
2. **Qualidade aceitável?** STT transcreveu pt-BR médico legível; erros observados são do TTS espeak, não do Whisper (texto idêntico em CPU/GPU/C++). Validação fina pt-BR fica para áudio real do líder (já previsto). Diarização separou 2 vozes corretamente (speaker_0/1) com o CAM++ de produção.
3. **API viável p/ C++ zero-Python?** **Sim, comprovado.** Binário C++ `-std=c++23` compilou e rodou Whisper na GPU. API CXX limpa (`sherpa_onnx::cxx`, RAII MoveOnly), headers e libs distribuíveis. Provider CUDA = 1 campo string.
4. **GPU real?** Confirmado por NVML (compute-app) em Python e C++; RTF GPU ~6x melhor que CPU.

### Ressalvas (por isso é GO, não GO-incondicional)
- **R-1 (dura): margem de VRAM.** 3.2-3.8 GB/4.0 GB. Risco se: (a) o usuário forçar o desktop na NVIDIA, (b) outra app usar a GPU, (c) workspace do ORT crescer com áudio muito longo num único `AcceptWaveform`. **Mitigações:** chunking de áudio longo (≤30-60 s por stream — a UI já fatia), `provider="cuda"` com fallback CPU detectado, serializar STT×diar, possivelmente limitar `cudnn_conv_algo_search`/arena via opções do ORT (via C-API se necessário).
- **R-2: qualidade pt-BR real não validada aqui** (TTS sintético). Não é função do spike; é o próximo passo com áudio do líder.
- **R-3: empacotamento das libs CUDA** (6 libs + providers) precisa de decisão (bundlar vs depender do sistema). O ollama local **não** basta (faltam curand/cufft CUDA-12).

### Se fosse NO-GO (não é) — fallbacks já mapeados
- STT em CPU é inviável (RTF 1.97). Se VRAM estourasse em produção: **distil-whisper / large-v3-turbo** (decoder bem menor) ou **medium/small** quantizado — todos suportados pela mesma API `from_whisper`/`OfflineWhisperModelConfig` (só trocar os arquivos). A arquitetura de código R1/R2 não muda.

---

## 7. Riscos / pendências para a integração (R1/R2)

1. **Detectar fallback CUDA→CPU** explicitamente (senão roda lento sem avisar). Integrar ao `DetectorGPU` existente (memória ID-04/ID-10).
2. **VRAM em produção:** instrumentar pico real com áudio do líder e com o desktop em uso; definir política de chunk e de serialização STT×diar.
3. **Empacotamento (R2):** decidir bundlar as 6 libs CUDA 12 + cuDNN 9 + providers. Conferir tamanho do bundle (modelos 1.7 GB + onnxruntime ~25 MB + provider_cuda 315 MB + cuDNN/cuBLAS centenas de MB) vs alvo distribuível — relevante p/ `feedback_app_distribuivel_canonico.md`. Considerar a via Vulkan/CPU como fallback cross-vendor para máquinas sem NVIDIA.
4. **Versão onnxruntime:** a wheel traz ORT **1.24.4**; o tarball C++ v1.13.3 deve trazer compatível — fixar a versão no build (reprodutibilidade).
5. **cuDNN 9 + driver 595:** funcionou, mas é combinação driver-novo/runtime-12; pinar versões exatas das wheels nvidia no manifesto de build.
6. **Proveniência dos modelos:** `.onnx` são formato sem code-exec no load (OK supply-chain), mas **fixar os SHA256 (seção 5.1)** no downloader/Wizard e verificar no boot. pyannote gated — reconfirmar termos (ID-299).
7. **Calibração de threshold de diarização** para vozes reais pt-BR (médico×paciente) — separação depende da diferença vocal; herdar thresholds assimétricos já estudados (ID-10).
8. **Layout/feature parity:** o spike usou os modelos sherpa "as-is". A nota do projeto (F3/ID-288) sobre layout `[1,T,80]` e CMN do CAM++ vale para o pipeline próprio de embeddings — ao usar o `OfflineSpeakerDiarization` do sherpa, o featurizer é interno à lib (não é o do projeto), então o risco de layout não se aplica a este caminho, mas **R1/R2 devem decidir** se usam a diarização end-to-end do sherpa ou só o extractor.

---

## 8. Reprodutibilidade (artefatos do spike)

Tudo em `/tmp/spike-sherpa/` (descartável):
- `venv/` — Python 3.14 + `sherpa-onnx==1.13.3+cuda12.cudnn9` + wheels `nvidia-*-cu12`.
- `env.sh` — exporta o `LD_LIBRARY_PATH` completo.
- `models/` — Whisper large-v3 int8, pyannote-seg-3.0, CAM++ advanced.
- `audio/` — `stt_ptbr.wav` (14s), `stt_long.wav` (48s), `diar_2vozes_v2.wav` (2 timbres, 28.5s) — gerados via `espeak-ng -v pt-br[+m3/+f4]` + `ffmpeg`/`sox`.
- `work/` — `stt_test.py`, `diar_test.py`, `diar_test_auto.py`, `cxx_stt.cc` (+ binário `cxx_stt`), samples de VRAM.

Headers de referência (na wheel): `venv/.../sherpa_onnx/include/sherpa-onnx/c-api/{cxx-api.h,c-api.h}`.

---

## Status

**DONE_WITH_CONCERNS** — prova-de-vida concluída, veredito **GO**. Ressalvas: (R-1) margem de VRAM apertada 3.2-3.8 GB/4.0 GB (mitigada pelo desktop estar na iGPU Intel, mas exige chunking + detecção de fallback + serialização STT×diar); (R-2) qualidade pt-BR fina ainda não validada (TTS sintético, é o próximo passo com áudio real); (R-3) empacotamento das 6 libs CUDA-12 + cuDNN-9 a decidir (ollama local não basta). STT na GPU, diarização (2 vozes) e API C++ zero-Python comprovados empiricamente nesta máquina.
