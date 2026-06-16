# Design: Reescrita do Core STT + Diarização via sherpa-onnx

**Data:** 2026-06-16 · **Status:** PROPOSTO (aguardando aprovação do líder) · **Origem:** auditoria multi-lente `w5asimta6` (7 lentes + verificação adversarial).

> Gate: nenhuma linha de código de produto é escrita antes deste design ser aprovado pelo líder.

## 1. Objetivo

App de transcrição médica com diarização, rodando suave na GPU, **distribuível (rpm/deb/aur)**, com experiência superior ao Speech Note (que não tem diarização). Esta reescrita ataca as 3 funções centrais que a auditoria provou quebradas na prática, **preservando a fundação sólida**.

## 2. Decisões já tomadas pelo líder (base deste design, não reabrir)

1. Preservar a fundação; reescrever só o core STT (cirúrgico, não greenfield).
2. **Engine STT → sherpa-onnx** (Whisper large-v3 ONNX na GPU via onnxruntime).
3. **Diarização → sherpa-onnx** `OfflineSpeakerDiarization` (mesmo CAM++ já baixado).
4. **Distribuição → pacotes nativos rpm + deb + aur** (não Flatpak/AppImage).
5. **Rótulo de falante → `pessoa_x`** (`pessoa_0`, `pessoa_1`, ... por ordem de aparição). NUNCA assumir médico pela ordem **nem identificar médico por voz**. O **nome do médico (e de cada falante) o usuário define DEPOIS da transcrição**, renomeando `pessoa_x` na sidebar. Diarização = clustering não-supervisionado puro.

## 3. Princípio: cirúrgico, não greenfield

### PRESERVAR (intacto)
- Cripto (AES-256-GCM / Argon2id / keystore / SecureVec), LGPD (MascaradorPII / expurgo), banco SQLite cifrado.
- Arquitetura DIP 4-camadas + ports. `IMotorTranscricao` aceita buffer de qualquer tamanho, logo serve 30s **sem mudar contrato**.
- Embedding CAM++ (paridade fbank 0,9999) — usado pelo clustering de falantes do sherpa-onnx.
- DetectorGPU, RecomendadorModelo, EngineRegistry.
- UI: sidebar de falantes (renomear/fundir), gate de revisão no export, wizard.

### SUBSTITUIR
- Engine STT: novo adapter sherpa-onnx (substitui o caminho CT2/faster-whisper).
- Diarização: adapter sherpa-onnx (substitui o `SegmentadorPyannote` caseiro, que tinha mel mismatch e nunca era chamado).
- **Identificação de médico por voz: REMOVIDA do fluxo** (DoctorLock/calibração, `embeddingMedico`, atalho "primeiro=MEDICO", thresholds médico/paciente). A diarização vira clustering puro → `pessoa_x`; a identidade é decisão do usuário pós-transcrição.
- Chunking: 3s fixo → VAD-driven (~30s) interno ao Foundation.
- `engines.json`: campo `installed` derivado de capability de compile-time (fim da transcrição-vazia-silenciosa, C4).

### REMOVER (dead code, na onda R0)
- Motores Vosk / Parakeet / Qwen3 (~567 linhas) + NormalizadorAudio.
- Caminho CT2/faster-whisper (superseded: ID-131b/340/341). Preservar em tag git histórica antes de remover.

## 4. Arquitetura nova

### 4.1 Cobertura de hardware — DECIDIDO (líder, 2026-06-16): Opção A
No Linux, sherpa-onnx acelera via onnxruntime **CUDA (NVIDIA)** + CPU. AMD/Intel acelerados pedem outro caminho (Vulkan).
- ✅ **Opção A (escolhida):** sherpa-onnx = NVIDIA-acelerado + CPU; **manter o whisper.cpp/Vulkan** já existente como caminho AMD/Intel. Cobertura cross-hardware máxima (mandato "distribuível para todos"). 2 engines STT sob a mesma porta `IMotorTranscricao`, selecionados pelo EngineRegistry conforme o vendor detectado (DetectorGPU).
- ~~Opção B (só sherpa-onnx)~~ descartada: deixaria AMD/Intel sem aceleração.
- Implicação: o RecomendadorModelo passa a escolher **engine + modelo por vendor** (NVIDIA → sherpa-onnx/CUDA; AMD/Intel → whisper.cpp/Vulkan; sem GPU → CPU).

### 4.2 Adapter STT sherpa-onnx
- `MotorSherpaWhisper : IMotorTranscricao` (Backend), sobre `sherpa_onnx::OfflineRecognizer` (Whisper large-v3 ONNX int8, provider CUDA com fallback CPU).
- Modelos = encoder.onnx + decoder.onnx + tokens.txt (formato sherpa-onnx, diferente de ggml/CT2 → catálogo muda, §4.5).
- Adicionar `definirPreferenciaDispositivo(bool forcarCpu)` à porta `IMotorTranscricao` (virtual não-puro, default no-op): toggle CPU/GPU da UI passa a funcionar para QUALQUER engine, eliminando o `dynamic_cast<MotorWhisper*>` (resolve ID-310 no backend).

### 4.3 Adapter diarização sherpa-onnx
- `MotorDiarizacaoSherpa : IMotorDiarizacao` sobre `sherpa_onnx::OfflineSpeakerDiarization` (segmentação pyannote + embedding CAM++ + clustering).
- Preserva o CAM++ (mesmo .onnx, 192-dim) e a porta DIP. Remove o `SegmentadorPyannote` caseiro.
- Saída: segmentos {start, end, speaker} → rótulo **`pessoa_x`** (x = índice do cluster por ordem de aparição).
- Clustering: `num_clusters` quando a contagem é conhecida; senão `cluster_threshold` calibrado para 2-3 falantes de consulta.
- Casamento turno↔texto por **sobreposição temporal** (padrão whisperX), não por palavra (wav2vec2-pt = custo alto, ganho clínico baixo).
- **Sem identificação automática de papel:** o clustering numera falantes (`pessoa_0`, `pessoa_1`, ...) por ordem de aparição. NÃO há âncora de voz do médico, thresholds assimétricos nem DoctorLock no pipeline. O usuário associa nomes (ex.: "Dr. Fulano", "Paciente") DEPOIS da transcrição, na sidebar.

### 4.4 Chunking VAD-driven (interno ao Foundation)
- Estender `IProcessadorVAD` com um método que retorna os **segmentos de fala** {t0, t1} (o `VadSileroWhisper` já os computa e hoje descarta no `bool`). Mantém ISP (≤5 métodos).
- Foundation acumula até **silêncio sustentado OU teto ~30s**, então despacha o segmento à STT e à diarização sobre a MESMA janela. Acaba o corte por relógio de 3s (C1).
- Religar `no_context` após o chunking correto (ID-325).
- Compartilhar o PCM via `shared_ptr<const SecureVec>` (evita as 3 cópias por bloco; mantém zeroização LGPD).

### 4.5 Catálogo de modelos (ONNX)
- Adicionar: Whisper large-v3 ONNX (encoder+decoder+tokens) + `pyannote-segmentation-3.0.onnx` (resolve ID-308), ambos com SHA-256 pinado.
- CAM++ (3D-Speaker advanced): já temos.
- Recalibrar o `RecomendadorModelo`/`PerfilEngine` para perfis ONNX reais (a heurística atual cruzava tamanho-GGML com fator-CT2; e o `2x RAM` barra large-v3 injustamente).

## 5. UI (ID-342 + pessoa_x)
- **Aumentar bem mais a área de visualização do texto transcrito** na janela principal (rever splitter/proporções; texto clínico longo precisa de leitura confortável). Delegar: ux-ui-designer → frontend-engineer.
- Rótulo `pessoa_x` visível por turno; renomeação manual continua disponível (sidebar existente).
- Indicador de "ouvindo/transcrevendo" (hoje não há feedback de processamento; o usuário acha que travou).

## 6. Distribuição (rpm/deb/aur)
- Pacotes nativos por distro. onnxruntime-gpu (CUDA) como dependência: Arch (AUR/`cuda`), Fedora (RPM Fusion ou bundle), Debian (contrib/non-free ou bundle).
- Driver NVIDIA sempre do host. EULA NVIDIA autoriza redistribuir cuBLAS/cuDNN/cudart; **AGPL × CUDA exige exceção GPLv3 §7 (precedente lc0) → CLO/advogado**.
- Estender CPack (hoje só `RPM;TGZ`) + receitas deb/aur. CI: dry-run de instalação em ambiente limpo + assinatura cosign + SBOM.

## 7. Sequência de execução (ondas da reescrita)

- **R0 — De-risco + limpeza** (não toca arquitetura): (a) **SPIKE prova-de-vida**: sherpa-onnx roda large-v3 na RTX 3050 (mede VRAM real + texto pt-BR legível) e diariza 2 vozes; (b) remover dead code; (c) corrigir o WIP (cifrar nome do médico em `kDoctorNomeMedicoEnc`) e commitar BUG1/2/3.
- **R1 — STT**: adapter sherpa-onnx + chunking VAD-driven + `definirPreferenciaDispositivo`. **Critério:** transcreve pt-BR legível na GPU, sem corte de 3s, sem alucinação em silêncio.
- **R2 — Diarização**: adapter sherpa-onnx por turno → clustering puro `pessoa_x` (remove o atalho "primeiro=MEDICO" e TODA identificação de médico por voz, C2/ID-337/343). Renomeação de falante é manual e pós-transcrição (sidebar). **Critério:** separa 2 falantes num diálogo real; DER medido; nenhum falante rotulado como médico automaticamente.
- **R3 — UX + distribuição**: área de texto (ID-342), download dos modelos ONNX (becos 307/309/310), pacotes rpm/deb/aur.
- Cada onda: delegada a agentes especialistas; build + `ctest` verde no fluxo principal antes de cada commit.

## 8. Critérios de aceitação
- **STT:** texto pt-BR legível de áudio real >3s na GPU; sem alucinação em silêncio.
- **Diarização:** DER end-to-end em áudio médico real (não só EER do embedding); 2 falantes separados; `pessoa_x` correto.
- **Build:** reprodutível em máquina limpa (sem `/tmp`, sem ollama); CI com o engine ligado.
- **Segurança:** PCM em SecureVec no novo engine; nome do médico cifrado; zero PII em log.
- **Distribuição:** pacote instala e roda do zero em ambiente limpo (dry-run por distro).

## 9. Riscos e decisões pendentes do líder
1. ~~§4.1 — cobertura AMD/Intel~~ ✅ DECIDIDO (Opção A): sherpa-onnx (NVIDIA+CPU) + whisper.cpp/Vulkan (AMD/Intel), 2 engines sob a mesma porta, selecionados por vendor.
2. **Aposta nova não validada:** o spike provado foi do CTranslate2, NÃO do sherpa-onnx Whisper-GPU. A onda R0 (spike) de-risca antes de comprometer a arquitetura. Qualidade/latência ONNX podem diferir do CT2 → medir.
3. **AGPL × CUDA:** exceção GPLv3 §7 a redigir com o CLO antes de qualquer release com CUDA.
4. **Licença do pyannote-segmentation-3.0:** confirmar (MIT no export onnx-community) com o CLO.
