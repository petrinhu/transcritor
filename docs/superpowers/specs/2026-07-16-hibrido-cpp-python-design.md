# Arquitetura híbrida C++/Python — Design

**Data:** 2026-07-16 · **Autor:** brainstorm líder + Caetano (CTO) · **Supersede:** o mandato zero-Python (memória `project_licenca_gpl_blocker`/decisões de stack) e o ADR-0005; **cancela** ID-370/376/381/382/391 (ver §9).

**Goal:** substituir a diarização C++ quebrada (over-cluster, sem overlap, atribuição errada) por SOTA Python (whisperX + pyannote) rodando num sidecar acionado no STOP, preservando o shell C++/Qt (UI, cripto, captura, export) e a transcrição ao vivo em whisper.cpp. Princípio: **melhor-ferramenta-por-tarefa**.

**Architecture (2-3 frases):** C++/Qt é o CORPO (grava, mostra ao vivo, cifra, exporta) e o tempo-real. Python é o CÉREBRO de análise, acionado UMA vez quando o usuário para a gravação, via subprocess isolado (sidecar) que recebe áudio e devolve JSON com falante+palavra+overlap. A fronteira C++/Python cai no STOP — onde qualidade importa mais que latência.

**Tech stack:** C++23/Qt6 (shell, ao vivo whisper.cpp/GGML-Vulkan); Python (sidecar: whisperX = faster-whisper + wav2vec2 + pyannote community-1); SQLite+AES-256-GCM, keystore (KWallet/Secret Service); eval Python (jiwer/pyannote.metrics) só em dev/CI.

---

## 1. Contexto medido (base factual)

- **whisper.cpp q5_0 = WER 13-16% na voz real do líder** (ditado psiquiátrico, medido 2026-07-16). Bem abaixo do ~37% da literatura para Whisper em BR-PT clínico. A transcrição NÃO é o problema; a diarização é.
- **Diarização sherpa = a dor:** casamento bloco↔turno erra falante de forma determinística; sem overlap; over-cluster.
- **Golden asset:** `~/.local/share/transcritor-golden/voz_ditado_psiquiatria_2026-07-16.{wav,ref.txt}` (local, fora do IDrive por ser voz/biométrico). Falta a gravação de 2 vozes (diarização).

## 2. Split por capacidade (decidido)

| Capacidade | Onde | Racional |
|---|---|---|
| UI/Qt, wizard, editor, diálogos | C++ | shell investido, nativo |
| Captura de áudio (16k mono) | C++ | baixa latência, event loop Qt |
| SQLite + AES-256-GCM, keystore/carteira, KDF | C++ | segurança madura (3 ADRs), LGPD |
| LGPD anonimização, export SRT/TXT/JSON/PDF/MD | C++ | pronto, determinístico |
| InjetorTexto/Wayland, settings, dicionário | C++ | nativo |
| **ASR AO VIVO** (texto parcial na tela) | **C++ (whisper.cpp)** | WER 13-16% provado, baixa latência |
| **ASR FINAL** (re-transcrição no stop) | **Python (faster-whisper via whisperX)** | vem coeso na passada whisperX |
| **Diarização** | **Python (pyannote community-1)** | overlap nativo, SOTA, CC-BY-4.0 |
| **Word-level timestamps / alignment** | **Python (whisperX/wav2vec2)** | resolve a atribuição (quem falou qual palavra) |
| **Embedding de voz (âncora do médico)** | **Python (modelo do pyannote)** | enrollment e clusters no MESMO espaço de embedding |
| **Medição WER/DER/cpWER** | **Python (jiwer/pyannote.metrics/dscore)** | bancada dev/CI, fora do runtime |
| Pontuação | C++ nativo (whisper beam) + `sanitizador_medico` | medir gap antes de punctuator dedicado |

## 3. Fluxo de dados

**AO VIVO (C++, in-process, contínuo):** `capturador (16k mono) → ProcessadorVAD/gate → whisper.cpp q5_0 (GPU) → editor (texto provisório, falante pendente) + pcmSessao acumulado em SecureVec (cifrável)`.

**NO STOP (sidecar Python, por-job, morre no fim):**
1. C++ libera a VRAM do whisper.cpp ao vivo (sequencial, não concorrente).
2. C++ escreve o áudio da sessão num WAV temporário (apagável; LGPD) e faz `QProcess` do sidecar com params (device policy, modelos, idioma pt, embedding de referência do médico).
3. Sidecar roda whisperX: faster-whisper transcribe → wav2vec2 align → pyannote diarize (overlap). Compara o embedding do médico com os clusters → sugere o rótulo "Médico".
4. Sidecar devolve JSON (stdout): `[{inicio_ms, fim_ms, palavra, falante, overlap}]` + mapa de rótulos.
5. C++ reconcilia (falante conhecido ANTES do texto final — deprecia `atribuirFalantesPorSobreposicao`), persiste cifrado, re-renderiza a UI, e o WAV temporário é apagado (zeroing).

**BANCADA (Python, só dev/CI, nunca no runtime do usuário):** jiwer + pyannote.metrics medem WER/DER/cpWER contra o golden.

## 4. Política de dispositivo (GPU/CPU) — CORRIGIDA PELO SPIKE 2026-07-16

Alocação POR COMPONENTE, configurável. Default no alvo 4GB:
- **faster-whisper (ASR, pesado) → GPU** (onde a GPU paga; ID-399: GPU discreta via `GGML_VK_VISIBLE_DEVICES` no whisper.cpp ao vivo; no sidecar Python, `pipeline.to(torch.device("cuda"))`).
- **pyannote (diarização) → GPU** ⚠️ **corrigido pelo spike:** o design antigo dizia CPU (extrapolando o sherpa/ID-352), mas o spike MEDIU pyannote community-1 na CPU = **RTF 1,55** (373s p/ 240s) → ~70 min p/ consulta de 45 min = inviável. Na GPU cai p/ ~0,15. Vai pra GPU.
- **wav2vec2 (align) → GPU** conforme sobra.
- Ao vivo e final são **sequenciais** (o whisper.cpp libera a VRAM no stop) → faster-whisper e pyannote se revezam na GPU, nunca juntos → cabe no 4GB.

**Controle do nº de falantes (achado do spike + doc pyannote):** o spike mostrou que no modo AUTO o pyannote subestimou (achou 2 de 3, fundindo o falante marginal), mas com `num_speakers=3` achou os 3 corretamente. A API expõe `num_speakers` / `min_speakers` / `max_speakers`. **O UX "pessoas na consulta" (médico + paciente + 0-2 acompanhantes = 2-4) alimenta `min_speakers`/`max_speakers`** — é o jeito CERTO de fazer o que o ID-355 tentava com o `num_clusters` do sherpa. Os 2 falantes que importam (médico×paciente) são separados mesmo no auto.

## 5. Âncora do médico (DoctorLock → embedding pyannote)

Mantida (decisão do líder). O sidecar Python tem DOIS modos, ambos usando o mesmo modelo de embedding do pyannote (garante comparabilidade — embeddings de modelos diferentes não são comparáveis, lição ID-288):
- **Modo enroll:** o `DoctorLock` grava ~10s da voz do médico (C++, captura) → chama o sidecar (enroll) → recebe o vetor de embedding → C++ guarda CIFRADO (AES-256-GCM, biométrico/LGPD, padrão `nome_medico_enc`).
- **Modo diarize (no stop):** o C++ DECIFRA o embedding de referência do médico e o passa ao sidecar como parâmetro; o sidecar compara com os clusters do pyannote e devolve, junto do JSON, o mapa de rótulos sugeridos (o cluster mais próximo do médico = "Médico"; demais = paciente/acompanhante). Rótulo editável na UI.

Sem calibração (médico não fez enroll) → o sidecar não recebe embedding de referência → rótulos genéricos "Falante N" (sem crash). **Invariante preservada:** nunca assumir o médico pela ORDEM de fala — só por timbre registrado explicitamente.

## 6. Carteira de chaves (keystore, opcional)

Painel "Integrações/Chaves". Default = pyannote redistribuído por nós, **offline, zero token**. Opcional: o usuário avançado pluga o próprio token/chave — HuggingFace (pipe direto de modelos) e APIs de LLM (Claude/ChatGPT/Gemini/Grok/outras) — guardado no **keystore do SO** (KWallet via Secret Service; reusa `armazenamento_seguro_keychain`, ADR-0002), cifrado em repouso, nunca em config plano.

## 7. Distribuição do modelo pyannote

**Padrão:** nós (dev) aceitamos a licença 1x e redistribuímos os pesos; o app baixa de fonte NOSSA (embarcado ou servidor próprio), sha256-pinado, pelo mesmo `gerenciador_modelos` do whisper. Usuário nunca toca no HuggingFace. 100% offline (alinha com LGPD/zero-cloud). **CONDIÇÃO:** o CLO confirmar que a CC-BY-4.0 do community-1 permite redistribuir (§10). **Opcional:** o usuário traz o próprio token HF (configurável, via carteira).

## 8. Error handling

- **Sidecar crash/timeout:** é outro processo → o app C++ não cai. Timeout de guarda; se o sidecar falhar, a sessão fica com a transcrição ao vivo (sem diarização) + alarme de UI (ID-375: distingue "diarização ausente" de "atribuição errada").
- **WAV temporário:** apagado com zeroing após o JSON (LGPD; PII não persiste em `/tmp`).
- **Sidecar ausente/venv quebrado:** wizard valida na primeira execução; degrada para "só transcrição ao vivo" com aviso claro (não-bloqueante).
- **Modelo não baixado:** o `gerenciador_modelos` já trata (sha256, retry, path confinado).

## 9. O que é aposentado (a virada torna obsoleto)

- `motor_diarizacao_sherpa.cpp` (197), `segmentador_pyannote.cpp` (460), `motor_diarizacao_pyannote.cpp` (374), `motor_sherpa_whisper.cpp` (325), `gerenciador_embeddings.cpp` CAM++/fbank (736, ID-288 — só alimentava a diarização C++).
- `sherpa-onnx` como dependência (se nada mais usa — verificar).
- **Itens de TODO CANCELADOS:** ID-370 (whisperX faz), ID-381, ID-382, ID-376, ID-391 (eval Python), e parte de 383/384/393 (viram config do pyannote). ID-398 (recomendador morto) — limpar.
- **Saldo:** remove ~1.800-2.400 LOC C++; troca "construir SOTA" por "usar SOTA".

## 10. Testing

- **C++ (inalterado):** as 46 suítes `tests/` do shell continuam (cripto, banco, export, VAD, whisper.cpp ao vivo, formatadores). Build cercado `-j4`.
- **Sidecar Python:** testes de contrato (WAV de fixture → JSON esperado), rodados no **CI local `claudio`** (container fedora:42), não no dev-loop do laptop (o stack ML é pesado de instalar/rodar).
- **Eval end-to-end:** WER/DER/cpWER contra o golden (voz do líder + a gravação de 2 vozes pendente), Python, dev/CI.
- **Reconciliação C++:** o casamento novo (falante-antes-do-texto) testável com JSON sintético do sidecar.

## 11. Decisões, deferidos e riscos

- **Deferido (o líder pediu):** distribuição/empacotamento do app+venv Python (venv gerenciado / PyInstaller-uv / container / Python do sistema). Habilitador: CI local em container builda pacotes off-laptop. É onde o antigo zero-Python ainda tem argumento.
- **Spec própria em seguida (opt-in):** "transcrição → LLM → prontuário SOAP" (APIs cloud vs LLM local Ollama; consentimento LGPD). **REQUISITO VINCULANTE: o pipe direto pra LLM nasce DESLIGADO (opt-in explícito)** — mandar dado de paciente pra fora só com o médico ativando.
- **Jurídico — PARECER FEITO 2026-07-16 (`2026-07-16-parecer-legal-pyannote-whisperx.md`): GO CONDICIONAL.** Redistribuir o pyannote community-1 embarcado (usuário sem token) = OK: CC-BY-4.0 (comercial ok) + o gate é só consentimento de e-mail (sem "do not redistribute"). Cadeia de código toda permissiva (CTranslate2/faster-whisper MIT, whisperX BSD-2, wav2vec2 PT `jonatasgrosman/...-portuguese` Apache-2.0 e NÃO-gated) — compatível com AGPL-3.0. **Condições vinculantes:** (1) atribuição CC-BY-4.0 no pacote+tela "Sobre" (reusar ID-298); (2) EULA segrega código AGPL × pesos CC-BY (sem downstream restrictions); (3) **runtime offline forçado** (`HF_HUB_OFFLINE=1` + `TRANSFORMERS_OFFLINE=1` + pesos por path local) + teste de ausência de egress (evidência LGPD); (4) arquivar print datado do gate; (5) **advogado humano ratifica antes do lançamento comercial** + **enquadramento ANVISA/SaMD** (software em saúde — fora de licenças, mas obrigatório pró go-to-market). **Spike interno = GO sem ressalva.**
- **Risco de perf:** a diarização pyannote com overlap é a etapa mais lenta/menos confiável em fala sobreposta — ainda melhor que o atual, mas medir DER no áudio de 2 vozes.
- **Dependência-mãe aceita:** o app passa a depender de um venv Python instalado. Habilita todo o resto.

## 12. Achados do SPIKE (2026-07-16) — validação na voz real do líder

Spike descartável (container podman, CPU, pyannote community-1) na gravação de 3 vozes com overlap. **Veredito: GO** (o líder confirmou a migração). Achados que a migração deve incorporar:
- **Qualidade:** separa os 2 falantes dominantes (médico×paciente); no auto subestimou (2 de 3, fundiu o acompanhante marginal), mas com `num_speakers=3` achou os 3. **Overlap detectado** (2,5s) — o sherpa descartava. Escala: sherpa dava 87 p/ 2; pyannote dá 2-3 conforme a pista. Salto enorme.
- **`num_speakers`/`min_speakers`/`max_speakers`:** o controle certo do nº de falantes (supersede o hack `num_clusters` do sherpa/ID-355). UX "pessoas na consulta" → `min/max_speakers`.
- **Device: pyannote → GPU** (CPU RTF 1,55 = inviável; ver §4 corrigida).
- **Embedding = WeSpeaker** (não CAM++ — o community-1 usa WeSpeaker + clustering VBx). A âncora do médico (§5) DEVE extrair o embedding de enrollment pelo mesmo WeSpeaker do sidecar.
- **`output.exclusive_speaker_diarization`** (sem overlap) = o modo que casa com a transcrição (whisperX word-assignment). `output.speaker_diarization` (com overlap) = o marcador de fala simultânea. Usar os dois: exclusive p/ atribuir palavra→falante; speaker_diarization p/ marcar `[falando_juntos]`.
- **Offline documentado:** `git clone` o modelo p/ disco + `Pipeline.from_pretrained('/path/local')` roda sem internet — cumpre a condição do CLO (§11) sem trabalho extra. Atribuição CC-BY (§11): citar Plaquet23 (segmentação) + Wang2023/WeSpeaker (embedding) + Landini2022 (VBx clustering).
- **Pendência de medição rigorosa:** só medimos contagem + overlap, não DER real. Uma gravação anotada (quem-falou-quando) + jiwer/pyannote.metrics dá o DER/cpWER de verdade — vira wave inicial do plano de migração, não bloqueio.
- **Infra do spike:** container `podman` (Python 3.11, `--memory=8g`, CPU), whisperX + pyannote instalados; scripts em `/var/tmp/transcritor-spike/`; áudio+gabarito em `~/.local/share/transcritor-golden/`. Reutilizável.
