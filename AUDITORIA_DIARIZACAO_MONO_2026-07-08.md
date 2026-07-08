# Relatório de Auditoria: Paridade de Transcrição + Diarização Mono-Mic

**Projeto:** transcritor (voice-medical-transcriber) | **Data:** 2026-07-08 | **Orquestrador:** Fable, consolidando 5 trilhas (A a E)
**Escopo:** por que a transcrição está PIOR que o Speech Note usando o MESMO modelo Whisper, e por que a diarização de consulta médica com microfone mono falha (falantes trocados, tudo num falante, bloco atravessa a troca).

---

## 1. Sumário Executivo: Diagnóstico Central

### 1.1 Por que a transcrição está pior que o Speech Note com o MESMO modelo

O modelo é o mesmo; o pipeline não é. Cinco diferenças concretas, todas confirmadas com evidência arquivo:linha nos dois códigos-fonte:

1. **Janela de decode 6x menor que a do gabarito, por MISREAD do próprio gabarito.** Nosso `kTetoMs=10000` (foundation.cpp:939) foi calibrado citando "dsnote m_timeout=10s" (comentário ID-350, foundation.cpp:920). Mas `m_timeout` é um sentence-timer de modo MANUAL do dsnote (stt_engine.hpp:207); o teto real do modo automático (o comparável ao nosso) é `m_speech_max_size=60s` (stt_engine.hpp:205). O Whisper foi treinado com contexto de até 30s; entregamos janelas de até 10s, fragmentando frases.
2. **Áudio chega cru ao decoder.** O dsnote SEMPRE roda RNNoise (rnnoise-nu, 16kHz nativo) + hard-denoise + normalização a 75% do pico antes de qualquer decisão de VAD/STT (denoiser.cpp:20-33, 57-88, 139-143; whisper_engine.cpp:497). Nosso `SupressorRuido` vem DESLIGADO por default (supressor_ruido.cpp:13) e, mesmo ligado, usa a rnnoise.h vanilla (fixa em 48kHz) com um zero-pad 160→480 que o próprio comentário admite que "destrói a voz" (supressor_ruido.cpp:54-56). Não há nenhuma normalização de nível no pipeline.
3. **O gate de fim-de-fala corta no meio da fala do falante mais baixo.** O EMA de nível de voz é GLOBAL (não por-falante) e opera com margem de SNR quase zero: a própria calibração ID-350 mediu razão pausa/fala de 0.47 contra o limiar 0.50 (foundation.cpp:704-714). Quando o médico (mais perto do mic) calibra o EMA alto e o paciente (mais longe) fala em seguida, a voz do paciente é classificada como "pausa" e a janela fecha no meio da frase dele.
4. **Zero contexto entre janelas + decode greedy-only: teto estrutural do sherpa-onnx.** Verificado na fonte oficial (offline-recognizer-whisper-impl.h, offline-whisper-greedy-search-decoder.cc): o backend Whisper do sherpa SÓ suporta greedy_search (aborta com outro método), sem beam search, suppress_blank, suppress_non_speech_tokens, no_speech threshold, initial_prompt ou contexto entre chamadas. O dsnote usa todos esses recursos via whisper.cpp (whisper_engine.cpp:643-646, 658, 732-734). Nenhuma configuração nossa resolve isso; é decisão de arquitetura para o líder.
5. **Corte duro no teto, no meio de palavra, sem overlap.** `deveDespacharJanela` despacha aos 10s exatos sem procurar um vale de silêncio (foundation.cpp:653-660) e cada `transcrever()` cria um `OfflineStream` novo (motor_sherpa_whisper.cpp:275): a metade final da palavra cortada vira lixo na próxima janela, sem pista de recuperação.

Itens 1-3 e 5 são NOSSOS e corrigíveis já. O item 4 é limite da lib e exige decisão do líder.

### 1.2 Por que a diarização mono-mic falha

Cinco mecanismos, dois deles provados matematicamente:

1. **Eixo de tempo incompatível no casamento bloco-turno (determinístico).** `seg.ts_ms` é wall-clock capturado DEPOIS do decode terminar (foundation.cpp:613), não posição no áudio; os turnos da diarização são posição-no-PCM desde 0 (motor_diarizacao_sherpa.cpp:186-188). E `duracaoSegMs=3000` hardcoded (foundation.hpp:278) nunca reflete a duração real da janela (até 10000ms). Exemplo numérico da trilha D: janela real [0,10000]ms modelada como [16000,19000]ms (com decode de ~9s medido no hardware do líder), ZERO sobreposição com o conteúdo real, atribuindo ao paciente uma fala que era do médico. Estruturalmente inevitável enquanto ts_ms for pós-decode.
2. **num_clusters=2 FIXO racha monólogo em 2 falantes falsos.** Confirmado na fonte do sherpa (fast-clustering.cc): com num_clusters>0 o corte da árvore é FORÇADO em k clusters via cutree_k e o threshold é 100% ignorado. Uma anamnese de 3 minutos de uma pessoa só é obrigatoriamente particionada em 2 pela variação residual (prosódia, tosse, distância do mic). Mecanismo mais direto e provável do sintoma "falantes trocados".
3. **A API de diarização em lote do sherpa colapsa fala sobreposta num único falante.** O struct `OfflineSpeakerDiarizationSegment` não tem campo de overlap (cxx-api.h:1949-1956); confirmado externamente (issue #1708 do sherpa-onnx). Em conversa informal com interrupções, exatamente o trecho mais crítico é descartado. Nosso `SegmentadorPyannote` próprio JÁ decodifica as 7 classes powerset com overlap, mas hoje só alimenta o DoctorLock.
4. **Rotulagem pessoa_x por ordem de primeira aparição, sem âncora.** Se o paciente fala primeiro, os rótulos invertem em relação a outra sessão (motor_diarizacao_sherpa.cpp:165-190). O embedding do médico (CAM++, DoctorLock) está MORTO no caminho de produção por decisão R2-T1, que foi tomada para o motor pyannote ao vivo e nunca revisitada para o lote sherpa. Precisa voltar ao líder.
5. **Bloco de até 10s casado a 1 único falante engole 2-4 trocas de turno.** `atribuirFalantesPorSobreposicao` escolhe o falante de maior sobreposição para o bloco INTEIRO (foundation.cpp:744-791). Um bloco que atravessa a troca é matematicamente irrecuperável. É exatamente a causa-raiz que o ID-370 (re-transcrição por turno no stop) ataca: a trilha B APROVA o ID-370 COM MODIFICAÇÃO OBRIGATÓRIA (merge de turnos adjacentes do mesmo falante em blocos de ~10-20s antes de re-transcrever, e resolver overlap primeiro).

Achado adicional que confunde o debug: diarização silenciosamente vazia (modelos ausentes/exceção) deixa TODOS os segmentos sem rótulo, produzindo o mesmo sintoma visual de "tudo num falante" sem nenhum alarme na UI.

### 1.3 Hipóteses refutadas (não gastar esforço)

- `threshold=0.5` / `min_duration_off=0.5s` NÃO são causa-raiz: são os valores do exemplo oficial do sherpa, e o threshold é ignorado enquanto num_clusters>0. Comparação com o threshold do pyannote 3.x (0.7153) é inválida (algoritmos de clustering diferentes).
- Penalidade de "encoder sempre custa 30s por turno curto" NÃO se aplica: o export ONNX do sherpa usa eixo temporal dinâmico e nosso `transcrever()` já passa o tamanho real. O merge de turnos segue justificado, mas por contexto/anti-alucinação/overhead por chamada, não por custo de encoder.
- Fallback "MEDICO" do CLAUDE.md (ID-15) está SUPERADO: o placeholder atual é string vazia (`kFalantePendente=""`, segmento_transcricao.hpp:20).
- Word-level timestamps estilo whisperX NÃO estão disponíveis no stack zero-Python atual (modelos publicados sem alignment heads; feature-request #3536 aberto). Não perseguir agora.

---

## 2. Trilha A: DIFF cirúrgico vs dsnote (gabarito vivo)

| # | Achado | Severidade | Evidência | Recomendação | Corrigível? |
|---|---|---|---|---|---|
| A1 | RNNoise desligado por default; lib incompatível com 16kHz nativo | CRÍTICO | supressor_ruido.cpp:13, 54-56 vs dsnote denoiser.cpp:20-33, 105-154 | Migrar rnnoise.h → rnnoise-nu (mesma lib do dsnote), reativar com hard-denoise + normalização de pico; checar licença antes (histórico AGPL do projeto) | SIM, esforço médio |
| A2 | kTetoMs=10s calibrado sobre o parâmetro ERRADO do dsnote (m_timeout de modo manual, não m_speech_max_size=60s) | CRÍTICO | foundation.cpp:919-939 vs stt_engine.hpp:205, 207 e stt_engine.cpp:522-526, 607-617 | Subir kTetoMs para ~28s (margem antes do clampAmostras30s, motor_sherpa_whisper.cpp:281); medir fragmentação/latência antes/depois; corrigir o comentário | SIM, esforço baixo |
| A3 | Sherpa Whisper é greedy-only hardcoded: sem beam, suppress_blank, suppress_non_speech, no_speech gate | CRÍTICO | motor_sherpa_whisper.cpp:174-180 vs whisper_engine.cpp:643-646; fonte oficial sherpa confirma | Limitação ESTRUTURAL da lib. Decisão de arquitetura para o líder: aceitar o teto ou reacionar whisper.cpp (motor_whisper.cpp já existe) | NÃO via sherpa |
| A4 | Zero contexto entre janelas (dsnote usa no_context=false) | IMPORTANTE | motor_sherpa_whisper.cpp:275 vs whisper_engine.cpp:658 | Não exposto pela CXX API. Mitigação: reduzir o NÚMERO de fronteiras (A2) | NÃO via sherpa |
| A5 | initial_prompt (vocabulário médico) guardado mas nunca usado | IMPORTANTE | motor_sherpa_whisper.cpp:312-317 vs whisper_engine.cpp:732-734; issues #1125/#2295 upstream | Acompanhar upstream; no curto prazo, pós-processamento léxico existente | NÃO hoje |
| A6 | Silêncio não removido da janela; teto duro corta fala contínua | IMPORTANTE | foundation.cpp:659-660, 936-938 vs vad.cpp:99-190 (remove_silence) | Viável mas quebra o mapeamento ts_ms do casamento atual; tratar após ID-370 | Parcial |
| A7 | Decode intermediário compete pelo mutex do final | MENOR | foundation.cpp:1063-1098 vs whisper_engine.cpp:478-616 | Intervalo adaptativo à carga | SIM, baixo |
| A8 | Gate VAD por RMS heurístico calibrado à mão (dsnote usa WebRTC VAD por frame com voto) | MENOR | processador_vad.cpp:26-45, 80-93 vs vad.cpp:76-191 | Avaliar libfvad ou Silero streaming (ver C2) | SIM, médio |

## 3. Trilha B: Arquitetura de diarização mono-mic + veredito ID-370

**VEREDITO ID-370: APROVAR COM MODIFICAÇÃO OBRIGATÓRIA.** Re-transcrever por turno no stop ataca a causa-raiz certa (elimina o casamento bloco-turno). Mas NÃO turno cru: (a) MERGE de turnos adjacentes do MESMO pessoa_id em blocos de ~10-20s com padding de 200-500ms antes de re-transcrever (turnos de 1-2s induzem alucinação no Whisper); (b) resolver primeiro o overlap colapsado do motor sherpa, senão o merge herda fronteiras erradas na raiz.

| # | Achado | Severidade | Evidência | Recomendação |
|---|---|---|---|---|
| B1 | API de diarização em lote do sherpa não expõe overlap: colapsa fala simultânea em 1 falante | CRÍTICO | cxx-api.h:1949-1956; IDiarizadorLote.hpp:50-54; issue #1708 | Usar nosso SegmentadorPyannote (powerset 7 classes, já detecta overlap 0b11) na segmentação; mudar agruparSegmentos (segmentador_pyannote.cpp:329-354) para emitir os DOIS falantes; clustering global próprio; resolver B7 antes |
| B2 | Casamento bloco-turno por sobreposição é a causa-raiz confirmada da troca de falantes | CRÍTICO | foundation.cpp:744-791, 762, 613; foundation.hpp:278 | Confirma o ID-370; ver veredito acima |
| B3 | Re-transcrição por turno CRU degrada texto e multiplica overhead | IMPORTANTE | Whisper alucina em clipes de 2-3s (arXiv 2505.12969); overhead por chamada de CreateStream+Decode | mergeTurnosMesmoFalante(turnos, janelaMaxMs, gapMaxMs) como função pura testável, no espírito de mergeSegmentos existente |
| B4 | Word-level timestamps indisponíveis no stack atual | IMPORTANTE | motor_sherpa_whisper.cpp:296-299; feature #3536 | Não perseguir; rota turno-mesclado usa só o que já existe no repo |
| B5 | min_duration_on=0.3s descarta backchannels; min_duration_off=0.5s funde gaps | IMPORTANTE | motor_diarizacao_sherpa.hpp:89-90 | Experimento MEDIDO (DER) com 0.15-0.2s, não chute |
| B6 | Enrollment do médico desativado por R2-T1; colide com a pergunta da ordem | MENOR | motor_diarizacao_pyannote.cpp:22-26, 245-252 | Decisão do líder via AskUserQuestion, não deste auditor |
| B7 | Dois structs SegmentoFalante homônimos em namespace global | MENOR | segmentador_pyannote.hpp:36-41 vs IDiarizadorLote.hpp:50-54 | Rename mecânico ANTES do trabalho de overlap (senão erro de compilação ao religar os módulos) |
| B8 | num_clusters fixo 2 não acomoda 3ª voz transiente (acompanhante) | MENOR | motor_diarizacao_sherpa.cpp:130-132 | UX/default (SK::kDiarizacaoNFalantes já existe, 2-4) |

Risco de UX: tempo total no stop = diarização (RTF NÃO medido) + N re-transcrições. MEDIR com áudio real de 30-45min antes de prometer número.

## 4. Trilha C: Defeitos concretos no pipeline STT interno

| # | Achado | Severidade | Evidência | Recomendação |
|---|---|---|---|---|
| C1 | EMA de nível de fala GLOBAL com margem de SNR quase-zero (0.47 medido vs limiar 0.50): fala mais baixa do 2º falante vira "pausa" e fecha a janela no meio da fala | CRÍTICO | foundation.cpp:704-714, 966-982 | Gate híbrido: pausa exige rms<0.5×EMA E rms próximo do ruído de fundo absoluto (estimativa lenta já existente no ProcessadorVAD); suavizar a inicialização do EMA |
| C2 | Silero neural carregado mas NUNCA consultado no caminho quente; a API incremental existe e não é usada | CRÍTICO | vad_silero_whisper.cpp:144-153; whisper.h:698-706 (whisper_vad_detect_speech_no_reset) | Reescrever o gate com detect_speech_no_reset + probs por bloco (estado LSTM persistente, O(bloco)), reset só no fim da frase. Resolve o O(n²) SEM jogar fora a qualidade neural |
| C3 | Teto de 10s corta no meio de palavra sem buscar vale de silêncio; cada janela em OfflineStream novo sem contexto | CRÍTICO | foundation.cpp:653-660; motor_sherpa_whisper.cpp:275, 312-318 | Perto do teto (>=9.3s equivalente pós-A2), cortar no bloco de menor RMS dos últimos ~700ms; overlap de 200-400ms pré-pendido à próxima janela com dedup textual |
| C4 | Resposta curta ("sim") retida até ~10s; janela quase-silenciosa induz alucinação | IMPORTANTE | foundation.cpp:666-672, 979-983 | 3º gatilho: houveFala && falaMs<250ms mas silêncio acumulado > ~2500-3000ms → despachar |
| C5 | Race de ordenação intermediário vs final insere linha provisória obsoleta na UI | IMPORTANTE | motor_sherpa_whisper.cpp:259; foundation.cpp:1145-1184; janela_principal.cpp:1163-1197 | Contador de geração de frase; slot descarta resultado de geração antiga |
| C6 | tail_paddings=-1 e token/segment timestamps não explorados | MENOR | motor_sherpa_whisper.cpp:174-184; cxx-api.h:448-463 | Item de investigação após C3 |
| C7 | decoding_method/hotwords/blank_penalty não se aplicam ao backend Whisper | MENOR | cxx-api.h:732-749 | Documentar como limitação; não gastar tuning |
| C8 | kMaxCaudaMs=30000 é código morto (comentário cita teto de 28s que não existe mais) | MENOR | foundation.cpp:1079-1085 vs :939 | Limpeza junto com A2 (o teto de 28s volta a existir) |

Os achados C1+C2+C3 se reforçam mutuamente e explicam diretamente as duas queixas do líder.

## 5. Trilha D: Por que a ATRIBUIÇÃO de falantes erra

| # | Achado | Severidade | Evidência | Recomendação |
|---|---|---|---|---|
| D1 | Eixo wall-clock pós-decode + duracaoSegMs=3000 hardcoded: inversão de rótulo determinística (prova numérica) | CRÍTICO | foundation.cpp:613, 744-791, 842, 942; foundation.hpp:278 | (a) capturar ts_ms no FECHAMENTO da janela (antes do decode); (b) persistir a duração REAL por segmento (novo campo em SegmentoTranscricao + coluna aditiva no schema) e usá-la no casamento |
| D2 | num_clusters fixo (2) força split via cutree_k; threshold 100% ignorado; racha monólogo | CRÍTICO | motor_diarizacao_sherpa.cpp:130-135; fast-clustering.cc oficial | Instrumentar primeiro (D7); depois opções ao líder: permitir nFalantes=1, ou auto+pós-filtro de fusão de centróides próximos (cuidado: histórico de over-cluster de 87 falantes documentado no próprio código) |
| D3 | Rótulo pessoa_x por ordem de primeira aparição; embedding do médico morto em produção | IMPORTANTE | motor_diarizacao_sherpa.cpp:165-190; motor_diarizacao_pyannote.cpp:245-252 | Perguntar ao líder sobre R2-T1. Sugestão não-invasiva: embedding médio por cluster vs embeddingMedico SÓ para sugerir rótulo exibido (editável), clustering continua fonte da verdade |
| D4 | Bloco de até 10s engole 2-4 trocas de turno; sem timestamps de palavra para re-fatiar | IMPORTANTE | foundation.cpp:741-791, 919-929; issues #2410/#2942 | Correção real é o ID-370 (re-arquitetura pós-stop). Não reduzir kTetoMs como mitigação (piora a transcrição, ver A2) |
| D5 | Diarização silenciosamente vazia = "tudo num falante" sem alarme; hipótese do fallback "MEDICO" SUPERADA | IMPORTANTE | foundation.cpp:752-753, 810-819; segmento_transcricao.hpp:20 | Emitir sinal de UI quando diarizarLote completa com turnos vazio E pcm não-vazio |
| D6 | threshold=0.5/min_duration_off=0.5 REFUTADOS como causa-raiz | MENOR | valores idênticos ao exemplo oficial; threshold ignorado com num_clusters>0 | Não-ação |
| D7 | Falta instrumentação para medir o desalinhamento em produção | MENOR | atribuirFalantesPorSobreposicao não loga overlap/distância | 2 contadores agregados por sessão (overlap<=0 com todos os turnos; turnos distintos por intervalo real de segmento), qInfo sem PII |

## 6. Trilha E: SOTA + arquitetura-alvo + plano de eval (re-rodada 2026-07-08)

> A 1ª execução da trilha E falhou (auditor devolveu stub "test"). Re-rodada em 2026-07-08 com ordem precisa; confirmou via leitura do FONTE do sherpa-onnx (não só docs) o mecanismo do bug de overlap já flagrado no ID-382 — reforça, não substitui.

### E.1 Achados (tabela)

| # | Achado | Severidade | Evidência (URL/paper) | Recomendação |
|---|---|---|---|---|
| E1 | **Mecanismo exato do colapso de overlap no sherpa confirmado no fonte**: `OfflineSpeakerDiarizationPyannoteImpl` decodifica o powerset multi-classe (`ToMultiLabel()`), mas `ExcludeOverlap()` zera todo frame com ≥2 falantes ativos antes do clustering, e `FinalizeLabels()`/`TopkIndex()` emite 1 falante por frame — a informação de overlap é computada e DESCARTADA. Causa precisa do issue #1708. | CRÍTICO | [offline-speaker-diarization-pyannote-impl.h](https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/master/sherpa-onnx/csrc/offline-speaker-diarization-pyannote-impl.h) · [#1708](https://github.com/k2-fsa/sherpa-onnx/issues/1708) | **Já coberto por ID-382.** Confirma: o bug está no WRAPPER `OfflineSpeakerDiarization`, não no modelo; qualquer checkpoint plugado nele herda o colapso. Bypassar a API em lote (o que o ID-382 faz) é a única correção. |
| E2 | **Whisper no sherpa é greedy-only por DECISÃO de projeto (mantenedores confirmaram, #671), não bug temporário.** Issue #2900 mede CER 0.81 (sherpa greedy) vs 0.25 (faster-whisper beam=1) no MESMO áudio/modelo — 3x mais erro só pelo decoder. | CRÍTICO | [#671](https://github.com/k2-fsa/sherpa-onnx/discussions/671) · [#2900](https://github.com/k2-fsa/sherpa-onnx/issues/2900) | **Já coberto por ID-380.** O CER 3x é evidência concreta a favor de "(b) reacionar whisper.cpp" (MIT, C/C++ puro, beam + no_speech + initial_prompt + VAD Silero + word-timestamps nativos — mesma stack do dsnote). |
| E3 | **pyannote community-1**: melhor DER open-source atual (CC-BY-4.0, comercial ok), mantém detecção de overlap Powerset do 3.1. Segmentação exportável a ONNX (`torch.onnx.export` padrão, demonstrado pela comunidade); embedding é mais difícil (torchaudio no grafo). DER absoluto não extraível em texto. | IMPORTANTE | [community-1](https://www.pyannote.ai/blog/community-1) · [HF](https://huggingface.co/pyannote/speaker-diarization-community-1) · [discussion #1929](https://github.com/pyannote/pyannote-audio/discussions/1929) | Candidato a upgrade de CHECKPOINT dentro do wrapper próprio do ID-382 — só DEPOIS dele rodar/medir com seg-3.0 (não trocar 2 variáveis). Novo ID-393. |
| E4 | **NVIDIA Sortformer (streaming v2.1)**: DER forte (CALLHOME 2spk 6.65%), avalia overlap. MAS export ONNX oficial FALHA (slicing dinâmico); só há export não-oficial de terceiro; licença NVIDIA Open Model (não-OSS, precisa CLO); zero dado de 4GB/CPU. | IMPORTANTE | [arXiv 2507.18446](https://arxiv.org/pdf/2507.18446) · [export #15077](https://github.com/NVIDIA-NeMo/NeMo/issues/15077) | **Não perseguir agora** (3 bloqueadores: ONNX quebrado + licença + sem validação 4GB). Reavaliar se o export oficial for corrigido. |
| E5 | **DiariZen (WavLM+Conformer+powerset+VBx)**: SOTA OSS (CC-BY-4.0, DER~7% em 5+ falantes) mas SEM caminho ONNX/C++ (WavLM ~330M via PyTorch). | IMPORTANTE | [arXiv 2604.21507](https://arxiv.org/pdf/2604.21507) | **Não viável hoje** (viola zero-Python, sem porte). Monitorar. |
| E6 | **Parakeet/Canary via sherpa-onnx**: já em ONNX+C++ (Apache-2.0). Cobertura PT-BR NÃO confirmada (Parakeet é EN-centric). | MENOR | [CHANGELOG](https://github.com/k2-fsa/sherpa-onnx/blob/master/CHANGELOG.md) | Não perseguir sem confirmar PT-BR; não é superior a whisper.cpp para o caso. |
| E7 | **CrispASR**: runtime C++/ggml (fork whisper.cpp) com beam real, forced-align CTC, **restauração de pontuação embutida** e diarização integrada (port GGUF do pyannote). MIT. MAS projeto jovem (v0.8.x), mantenedor único, sem SLA; overlap-handling não documentado. | IMPORTANTE | [CrispASR](https://github.com/CrispStrobe/CrispASR) | Não adotar como dependência de produção agora (supply-chain). Watch item, não bloqueia nada. |
| E8 | **Pontuação**: Whisper pontua nativamente (acurácia não medida na literatura; falhas documentadas são em chinês, não PT-BR). Nenhum punctuator ONNX PT-BR zero-Python CONFIRMADO (Silero cobre RU/EN/DE/ES, não PT). | MENOR | [Silero](https://github.com/snakers4/silero-models) · [whisper #103](https://huggingface.co/openai/whisper-large-v3/discussions/103) | Ver ID-395 (líder pediu achar alternativa C++ de legibilidade zero-Python). |
| E9 | **cpWER (concatenated min-permutation WER)** é a métrica fim-a-fim certa: diarização errada "vaza" pro WER via permutação ótima (húngaro) entre falantes ref/hip. Complementa DER (segmentação pura) e JER (Jaccard, pesa todo falante igual — protege contra "toda-voz-vira-MEDICO" mascarar erro num DER ponderado por duração). | IMPORTANTE | [arXiv 2008.04546](https://arxiv.org/pdf/2008.04546) · [pyannote eval](https://www.pyannote.ai/blog/how-to-evaluate-speaker-diarization-performance) | ID-376 hoje só mede DER; estender (ID-391). |
| E10 | **voxmap-studio**: anotação de diarização OSS self-hostable que SEEDa o canvas com hipótese automática (corrigir < desenhar); saída RTTM. | MENOR | [arXiv 2606.26842](https://arxiv.org/pdf/2606.26842) | Ferramenta p/ o líder anotar o golden do ID-376. Novo ID-392. |
| E11 | **Ref WER PT-BR**: ditado clínico limpo BR-PT Whisper≈0.37 (Wav2Vec2-PT 0.24); fala clínica desordenada (EN) WER 0.31-0.58; entrevista psiquiátrica comercial (EN) ≈8.9% vs humano 7.6%. **Nenhum benchmark de consulta psiquiátrica PT-BR mono-mic com overlap existe.** | MENOR | [arXiv 2107.11414](https://arxiv.org/pdf/2107.11414) · [PMC10646674](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC10646674/) | Só o golden próprio do líder fecha "que número é bom o suficiente". |

### E.2 Arquitetura-alvo recomendada

```
captura mono-mic
  → VAD/gate (ID-374 gate híbrido)
  → [AO VIVO] whisper.cpp decode incremental (troca de motor: ID-380 opção b)
  → no STOP:
      diarização overlap-aware própria (ID-382: SegmentadorPyannote powerset
        + clustering CAM++ próprio, bypassando OfflineSpeakerDiarization do sherpa)
      → merge de turnos do mesmo falante (ID-381)
      → re-transcrição por bloco mono-falante via whisper.cpp
        (beam + initial_prompt médico + no_speech + word-timestamps nativos)
      → falante conhecido ANTES do texto final (ID-370)
```

**Veredito ID-380:** a evidência (CER 3x no #2900 + mantenedores confirmando greedy-only definitivo) pesa a favor de **reacionar whisper.cpp no decode**, ao menos no re-transcribe do ID-370 (onde a qualidade chega ao usuário). Manter sherpa para VAD/embeddings CAM++ é a transição de menor risco. Decisão final = líder (ID-380).

**vs whisperX clássico:** o forced-alignment do whisperX depende de wav2vec2-CTC em PyTorch (sem porte ONNX/C++ conhecido) → quebraria zero-Python. O **ID-370 (diarizar → merge → re-transcrever) evita isso por construção** (whisper.cpp gera timestamps nativos via DTW). ID-370 é adaptação CORRETA ao zero-Python, não um whisperX "pobre".

**Overlap (E1):** nenhuma troca de checkpoint resolve o colapso — o bug está no wrapper do sherpa. **ID-382 é pré-requisito real do ID-370/381** (sem ele o merge herda fronteiras contaminadas na sobreposição, exatamente o cenário-alvo).

### E.3 Plano de medição (WER/DER, golden, zero-Python)

**Métricas:** DER (colar 0.25s, **overlap contado** — é o cenário-alvo) + JER (protege contra "toda-voz-vira-MEDICO") + WER por bloco + **cpWER** (permutação ótima falante-a-falante, o número mais próximo da experiência real do usuário).

**Golden:** voxmap-studio (RTTM nativo, seed automático) para o líder anotar ~20-30 gravações reais mono-mic com overlap; saída dupla RTTM (diarização) + transcrição por falante (ASR) para computar cpWER.

**C++ zero-Python (harness ID-376 estendido = ID-391):** parser RTTM → aritmética de intervalos → mapeamento ótimo falante-a-falante (≤4 falantes: permutação exaustiva, sem lib de húngaro) → DER/JER; Levenshtein por palavra → WER; concatenação por falante mapeado → cpWER. **Calibração única offline (dev/CI, nunca empacotada)** contra `dscore`/`jiwer`/NIST SCTK — não fere o zero-Python da DISTRIBUIÇÃO.

**Referência:** nenhum número é do cenário exato; só o golden próprio fecha a meta.

### E.4 Itens de TODO (integrados na tabela de pendências)

- **ID-391** (W23, BACKEND): estender o harness ID-376 para WER + cpWER (C++ zero-Python, calibrado offline).
- **ID-392** (W21, INFRA): adotar voxmap-studio (ou equiv.) para anotar o golden do ID-376.
- **ID-393** (W23 pós-382, BACKEND): experimento medido checkpoint pyannote community-1 vs seg-3.0.
- **ID-394** (backlog/watch, DESIGN): registrar "não perseguir agora" — Sortformer (ONNX quebrado + licença), DiariZen (sem zero-Python), CrispASR (supply-chain jovem) — com gatilho de reabertura.
- **ID-395** (W23, BACKEND): legibilidade/pontuação = **caminho A decidido pelo líder (2026-07-08)** — whisper.cpp native (beam, via ID-380) + cleanup C++ determinístico (capitalização/espaçamento/léxico médico); MEDIR o gap com ID-391, modelo ONNX PT-BR dedicado (opção B) só se sobrar déficit. Custo ~zero (vem junto do ID-380).

---

## 7. Plano de Resolução em Ondas

Princípios: (1) diarização mono-mic é o escopo PRINCIPAL; (2) "medir antes de corrigir" (lição canônica do projeto); (3) commit local livre, push só com autorização do líder; (4) decisões de arquitetura (D3/R2-T1, A3/whisper.cpp) SEMPRE via AskUserQuestion ao líder.

### Onda W21: destravar (paridade de transcrição + fundação da diarização correta)

Tudo aqui é nosso código, baixo/médio esforço, mensurável, e é pré-requisito do trabalho estrutural da W22:

1. **kTetoMs 10s → 28s** (A2): 1 constante + comentário corrigido; maior razão custo/benefício da auditoria inteira. Remedir fragmentação/latência.
2. **RNNoise via rnnoise-nu + normalização** (A1): fecha a diferença de condicionamento de sinal com o dsnote. Gate: verificar licença.
3. **Eixo de tempo do casamento** (D1): ts_ms no fechamento da janela + duração real por segmento. Mesmo com o ID-370 vindo aí, este fix conserta o AO VIVO e é aditivo.
4. **Gate de pausa híbrido** (C1): para de fechar janela no meio da fala do paciente. Ataca simultaneamente transcrição E diarização.
5. **Instrumentação + alarme** (D5+D7): contadores de desalinhamento, turnos-por-bloco, sinal de UI para diarização vazia. Sem isso, W22 opera às cegas.
6. **Harness de medição de diarização (DER) com áudio real**: pré-requisito para QUALQUER ajuste de hiperparâmetro (D2, B5).
7. **Rename SegmentoFalante** (B7): destrava a religação SegmentadorPyannote ↔ Foundation da W22.
8. **3º gatilho para fala curta** (C4): baixo esforço, tira o "sim" preso por 10s.

**Critério de saída da W21:** transcrição re-medida contra o Speech Note com o mesmo áudio (a paridade deve fechar substancialmente com 1+2+4); baseline de DER coletado.

### Onda W22: diarização mono-mic estrutural (escopo principal)

1. **Decisão do líder (DESIGN, bloqueante):** R2-T1 revisitada (âncora do médico como SUGESTÃO de rótulo?) + rotulagem por ordem de aparição (D3/B6).
2. **Decisão do líder (DESIGN):** teto estrutural do sherpa (greedy-only, sem contexto/prompt) vs reacionar whisper.cpp para o decode (A3/A4/A5). Impacta se o re-transcribe do ID-370 roda em sherpa ou whisper.cpp.
3. **mergeTurnosMesmoFalante** (B3): função pura testável, ~10-20s por bloco, padding 200-500ms.
4. **ID-370 MODIFICADO: re-transcrição por turno MESCLADO no stop** (B2/D4): usa os turnos da diarização para recortar o pcmSessao; o falante é conhecido ANTES de transcrever; deprecia atribuirFalantesPorSobreposicao. Medir tempo total do stop com áudio de 30-45min.
5. **Overlap-aware** (B1): SegmentadorPyannote powerset emitindo 2 falantes + clustering global próprio, substituindo a segmentação do MotorDiarizacaoSherpa.
6. **Experimentos MEDIDOS de hiperparâmetro** (D2, B5): num_clusters (permitir 1 / auto+pós-filtro) e min_duration_on 0.15-0.2s, ambos contra o harness DER da W21.

**Critério de saída da W22:** DER medido antes/depois em áudio real de consulta; zero blocos atravessando troca de falante (por construção do ID-370).

### Onda W23: refinos de paridade e robustez

1. **Corte no vale de RMS + overlap 200-400ms entre janelas com dedup** (C3): mitiga a perda de borda enquanto o sherpa não expõe contexto.
2. **Silero streaming incremental no gate** (C2): whisper_vad_detect_speech_no_reset; comparar com libfvad (A8) e com o gate híbrido da W21 antes de trocar produção.
3. **Contador de geração de frase** (C5): elimina a linha fantasma na UI.
4. **Decode intermediário: intervalo adaptativo + kMaxCaudaMs coerente** (A7/C8).
5. **Remoção de silêncio interno da janela** (A6): só após ID-370 (que deprecia o mapeamento ts_ms que ela quebraria).
6. **Experimento tail_paddings / token timestamps** (C6).

### O que NÃO fazer

- Não mexer em threshold/min_duration_off sem medição (D6, refutado).
- Não reduzir kTetoMs como mitigação de diarização (D4): piora a transcrição, e o ID-370 elimina a necessidade.
- Não perseguir word-level timestamps/forced alignment agora (B4): componente novo fora do stack, revisitar só se o turno-mesclado for insuficiente.
- Não citar a penalidade de 35x de encoder em estimativas do ID-370 (correção de pesquisa da trilha B).
