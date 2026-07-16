# Exploração — arquitetura híbrida C++/Python (base do brainstorm)

**Autor:** Caetano (CTO, Fable) · **Data:** 2026-07-16 · **Gatilho:** o líder derrubou o mandato zero-Python. Princípio novo: **melhor-ferramenta-por-tarefa**.

> Documento de EXPLORAÇÃO (não é a spec final). Alimenta o brainstorm de arquitetura. A spec sai depois, com as decisões do líder às 8 perguntas abertas (§7).

## 1. O projeto hoje (~15.500 LOC C++, 46 suítes de teste)
~70% é **shell de produto** ortogonal a ASR/diarização (UI/Qt, cripto/SQLite, keystore, LGPD, export, captura, InjetorTexto/Wayland, wizard, settings). A briga híbrida é só nos **~30%** de motor de STT/diarização/embedding. A Foundation conhece só PORTAS (`IMotorTranscricao`, `IDiarizadorLote`...) — o desacoplamento hexagonal torna a virada barata.

## 2. Split recomendado (por capacidade)
| Capacidade | Onde | Porquê |
|---|---|---|
| UI/Qt, captura, SQLite+cripto, keystore, LGPD, export, InjetorTexto, settings, wizard | **C++** | Investido, nativo, maduro; Python não melhora. É o shell. |
| **ASR ao vivo** (texto parcial na tela) | **C++ (whisper.cpp)** | PROVADO WER 13-16% na voz do líder; baixa latência. |
| **ASR final** (re-transcrição no stop) | **decisão aberta (Q2)** | whisper.cpp bom; faster-whisper vem de graça no whisperX. |
| **Diarização** (a DOR) | **Python (pyannote 4.x / community-1)** | Overlap nativo, SOTA; o port C++ é onde perdemos. Não vale reimplementar SOTA. |
| **Alignment / word-timestamps** | **Python (whisperX/wav2vec2)** | É o que RESOLVE o ID-370 (quem falou qual palavra). Sem porte C++ viável. |
| **Pontuação** | híbrido | whisper nativo (beam) + cleanup C++; punctuator Python só se faltar. |
| **Medição (WER/DER/cpWER)** | **Python (jiwer/pyannote.metrics/dscore)** | Ferramenta de DEV/CI, fora do runtime. Aposenta o harness C++ (ID-376/391). |

**Síntese:** C++ = shell + tempo-real; Python = cérebro de diarização/alignment + bancada de medição. **A fronteira natural é o STOP** (onde qualidade > latência).

## 3. Survey Python (reavaliado com Python permitido)
- **pyannote.audio 4.0 + community-1** — RECOMENDADO p/ diarização. CC-BY-4.0, overlap nativo, "exclusive diarization mode" que simplifica a reconciliação (a dor do ID-370). HF token (aceite 1x). VRAM ~2-3GB.
- **whisperX** — RECOMENDADO como espinha dorsal do final. JÁ É a arquitetura do ID-370: faster-whisper → wav2vec2 align → pyannote. 22k+ estrelas. Resolve ID-370/382/381/383/384/393 por adoção.
- **faster-whisper** — backend do whisperX (CTranslate2, INT8, beam, VAD). Licença CTranslate2 = reavaliar c/ CLO no contexto self-installed.
- **NeMo Sortformer** — NÃO perseguir (export/licença NVIDIA).
- **Punctuation PT-BR** — só se o whisper nativo deixar déficit medível.

## 4. Integração C++↔Python
- **(a) Sidecar subprocess por-job** — C++ `QProcess` → WAV+params → Python whisperX → JSON → morre. Isolamento total, LGPD-friendly, mapeia 1:1 o "roda no stop". Cold start ~10s (aceitável no stop). **RECOMENDADO p/ o final.**
- (b) Daemon persistente — sem cold start, mas VRAM residente (conflita c/ 4GB) + complexidade. Só se cold start incomodar.
- (c) Embedding CPython — REJEITADO (GIL no event loop Qt, empacotamento, segfault derruba UI).

**Recomendação:** sidecar por-job p/ o final; ASR ao vivo 100% C++.

## 5. Arquitetura-alvo (strawman)
```
C++/Qt (shell + tempo real, in-process):
  captura 16k → VAD → whisper.cpp q5_0 (AO VIVO) → editor + pcmSessao(cifrado)
         ↓ [STOP: WAV temp + params]
Python sidecar (subprocess por-job, morre no fim):
  whisperX: faster-whisper transcribe → wav2vec2 align (word ts) → pyannote diarize (overlap)
         → JSON {segmentos + falante + word-level ts + overlap}
         ↓ [stdout]
C++ reconcilia (falante ANTES do texto final; deprecia atribuirFalantesPorSobreposicao)
  → SQLite cifrado → UI re-render → export SRT/TXT/JSON/PDF

Python DEV/CI (nunca no runtime): jiwer + pyannote.metrics + dscore vs golden
```

## 6. Dead-code que a virada aposenta
- `motor_diarizacao_sherpa.cpp` (197) — SAI (a dor).
- `segmentador_pyannote.cpp` (460) + `motor_diarizacao_pyannote.cpp` (374) — provavelmente SAEM (~830 LOC; port C++ que o pyannote-Python faz melhor). Nuance: DoctorLock/âncora do médico (ID-379) depende do embedding — resolver antes.
- `gerenciador_embeddings.cpp` (736) — zona cinzenta (se embedding vai p/ Python).
- `motor_sherpa_whisper.cpp` (325) — SAI (greedy inferior, superado por ID-380).
- ID-376/391 (harness C++) — CANCELAR (eval Python substitui).
- ID-381/382 C++ — CANCELADOS (whisperX os torna obsoletos).
- `sherpa-onnx` dependência — pode sair inteira do build.
- **Total:** remove ~1.800-2.400 LOC + cancela ~4-6 itens de TODO. Simplificação.

## 7. Perguntas abertas (decisão do líder — roteiro do brainstorm)
- **Q1 — Fronteira:** (a) só diarização+align no stop; (b) todo o final em whisperX; (c) tudo Python. Rec: **(b)**.
- **Q2 — ASR final:** whisper.cpp (reusa C++) vs faster-whisper (grátis no whisperX). WER empatado; é arquitetura (1 motor vs 2).
- **Q3 — Integração:** sidecar (rec) vs daemon.
- **Q4 — Aposentar o port C++ de diarização** (~1.200 LOC)? Confirmar deps (DoctorLock) antes.
- **Q5 — Âncora do médico (ID-379)** no mundo Python? Comparar embedding no C++ pós-JSON vs abandonar.
- **Q6 — Licença** faster-whisper/CTranslate2 + pyannote (CC-BY + HF gated) — CLO no contexto novo.
- **Q7 — Pontuação:** whisper nativo basta? Medir antes.
- **Q8 (decisão-mãe) — aceitar a dependência de venv Python** instalado junto do app.

## 8. Distribuição (SEPARADO — discutir no FINAL, não trava Q1-Q8)
Opções: venv gerenciado pelo app (bootstrap no wizard), bundle PyInstaller/uv, container/flatpak, Python do sistema. É onde o antigo zero-Python ainda tem argumento. **Habilitador:** o CI local (runner `claudio`, container fedora:42) pode buildar pacotes/imagens off-laptop.

**Fontes:** pyannote community-1 (pyannote.ai/blog + HF) · whisperX (github m-bain/whisperx) · choosing Whisper variants (Modal).
