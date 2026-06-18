# Diarização por Timbre: Enrollment do Médico + Nº de Falantes Limitado — Design

**Goal:** Acabar com o over-clustering (medido: 87 falantes para 2 pessoas) tornando a diarização determinística e auto-rotulada por timbre: o médico calibra a voz uma vez (enrollment), informa quantas pessoas há na consulta (2 a 4), e a diarização produz exatamente esse número de falantes, rotulando automaticamente qual é o "Médico".

**Architecture:** Reaproveita infra existente — `DoctorLock` (UI de calibração), `registrarMedico`/`embeddingMedico` (Foundation), `GerenciadorEmbeddings`, `gate_revisao_falantes`, `MotorDiarizacaoSherpa`, e a API sherpa `SpeakerEmbeddingExtractor`/`SpeakerEmbeddingManager` (`Register`/`Search`). É resgate + religação do que o R2-T1 desativou, não greenfield.

**Tech Stack:** C++23/Qt6, sherpa-onnx v1.13.3 (OfflineSpeakerDiarization pyannote-3.0 + CAM++ 192-dim), AES-256-GCM, keystore. 100% zero-Python.

## Global Constraints

- **100% zero-Python** (vinculante). Sem NeMo/PyTorch/WPE-python.
- C++23, RAII, `std::expected<T,E>` para falhas; sem raw owning pointers.
- LGPD: o embedding de voz do médico é **biométrico** → cifrado em repouso (AES-256-GCM, como `nome_medico_enc`); zerado na memória após uso (SecureVec/OPENSSL_cleanse).
- Invariante do líder PRESERVADA: NUNCA assumir o médico pela ORDEM de fala. O médico é identificado por **timbre registrado** (enrollment explícito) — não por aparição.
- Hexagonal: UI/infra como adaptadores; zero violação de camada.
- Sem em-dash; pt-br nos identificadores/comentários.
- Build+ctest verde antes de cada commit (thread principal integra+commita; agentes editam).

## Causa-raiz (medida)
Log real: `MotorDiarizacaoSherpa: diarizacao concluida - 377 segmentos, 87 falante(s) distintos`. O `num_clusters=0` (clustering não-supervisionado) trata a deriva do timbre na sala real (eco, distância, volume) como vozes novas. Pesquisa 2026 confirma: enrollment do alvo + limite de clusters são os fixes robustos; denoise agressivo PIORA (distorce timbre) — por isso só melhora de áudio SUAVE (AGC/HPF).

---

## Componentes (mudanças)

### C1 — Enrollment do médico (resgate)
`DoctorLock` (`src/frontend/doctor_lock.cpp`) já grava ~5-10s e chama `registrarMedico`. Garantir o ciclo completo:
- Ao calibrar: extrair embedding CAM++ (via `GerenciadorEmbeddings`/sherpa `SpeakerEmbeddingExtractor`) da voz gravada → `embeddingMedico`.
- Persistir CIFRADO em disco (AES-256-GCM, padrão do `nome_medico_enc`); chave no keystore.
- `carregarEmbeddingMedico()` no boot (composition root) → `embeddingMedico` disponível em runtime.
- Ação de menu/Configurações "Calibrar minha voz" abre o `DoctorLock` (hoje a ação pode estar ausente — ID-338 cancelado; religar).

### C2 — Nº de falantes configurável (2-4)
- Configurações: "Pessoas na consulta" = Médico (fixo) + Paciente (fixo) + Acompanhantes (0, 1 ou 2) → total `nFalantes` ∈ {2,3,4}. `QSettings["diarizacao/n_falantes"]`, default 2.
- `MotorDiarizacaoSherpa::diarizar`: passar `nFalantes` → `config.clustering.num_clusters = nFalantes` (em vez de 0). Mantém threshold/min_duration atuais como fallback se `nFalantes<=0`.
- Estender `IDiarizadorLote::diarizar` com o parâmetro de contagem (ou ler do QSettings no adapter, padrão ID-17). Decisão: ler do QSettings no adapter (config = infra, não polui a porta) — `nFalantes` lido em runtime.

### C3 — Auto-rótulo do médico por timbre
Após `OfflineSpeakerDiarization` produzir `nFalantes` clusters:
- Para cada cluster, obter um embedding representativo (média dos embeddings dos segmentos do cluster, ou re-extrair de um trecho do cluster via `SpeakerEmbeddingExtractor`).
- Usar `SpeakerEmbeddingManager` (com o `embeddingMedico` registrado) ou similaridade de cosseno direta: o cluster de MAIOR similaridade com `embeddingMedico` (acima de `THRESHOLD_MEDICO` ~0.5) vira `pessoa_id = "MEDICO"`; os demais `pessoa_0/1/2` (ou `paciente`, `acompanhante_1/2`).
- Se não há `embeddingMedico` (médico não calibrou): degrada para `pessoa_x` genérico (comportamento atual; nenhum auto-rótulo). Sem crash.
- Mapeamento de `pessoa_x` por ordem de aparição preservado para os não-médicos.

### C4 — Melhora de áudio SUAVE para diarização (refina ID-349)
- **AGC / normalização de nível** (RMS/peak target) + **high-pass filter** (~80 Hz, corta rumble) aplicados ao PCM ANTES da extração de embedding na diarização em lote. Estabiliza o timbre entre distâncias/volumes.
- NÃO denoise espectral (pesquisa: distorce embedding). NÃO afeta o PCM do whisper (STT é robusto a nível) — só o caminho de diarização.
- WPE dereverberation: FORA (Python/pesado) → ID de pesquisa futura.

### C5 — UX fixes (o que travou o teste)
- **Gate de revisão exporta SEM renomear**: `gate_revisao_falantes` deve permitir prosseguir mantendo `pessoa_x`/auto-rótulos (não exigir nomear todos). Com C1-C3, o gate terá ≤4 nomes e o médico já vem rotulado.
- **Menu com hover**: QSS do `QMenu`/`QMenuBar` com estado `:hover`/`:selected` (hoje sem feedback visual → parece quebrado).
- **Falante pendente não-vazio no export**: `kFalantePendente` (vazio) deve renderizar como `pessoa_0`/placeholder legível no SRT/TXT, não `: texto` (linha sem nome).

---

## Data Flow
```
[1x] Calibrar minha voz (DoctorLock) → embedding CAM++ → cifra → disco
[boot] carregarEmbeddingMedico → embeddingMedico em runtime
[config] n_falantes (2-4)
Gravação → finais ao vivo (falante pendente)
  ↓ Parar
diarizarLote (CPU async): AGC/HPF no PCM → OfflineSpeakerDiarization(num_clusters=n_falantes)
  → para cada cluster: embedding repr. → similaridade com embeddingMedico
  → cluster mais próximo = "MEDICO"; resto = paciente/acompanhante_N
  → atribuirFalantesPorSobreposicao → UPDATE banco → sessaoCarregada (re-render)
  ↓ Exportar diarizado (SRT+TXT) → gate permite sem renomear → 2 arquivos
```

## Error Handling
- Sem `embeddingMedico`: diarização degrada para `pessoa_x` genérico (sem auto-rótulo). Export funciona.
- `n_falantes` inválido/ausente: default 2.
- Falha ao decifrar embedding do médico: trata como "não calibrado" (degrada), loga sem PII.
- AGC/HPF com áudio vazio/silêncio: no-op.

## Testing
- `MotorDiarizacaoSherpa`: com `num_clusters=2` numa fixture de 2 vozes → exatamente 2 falantes (não 87). Com `embeddingMedico` plantado, o cluster certo vira "MEDICO".
- Auto-rótulo: função pura de "escolher cluster mais próximo do embedding do médico" testável com vetores manuais.
- AGC/HPF: função pura testável (nível normalizado; DC/rumble removido).
- Enrollment: persistência cifra→decifra round-trip do embedding (sem vazar plaintext).
- UX: gate permite export sem renomear (teste do gate); falante pendente vira placeholder no formatador.
- Build completo + ctest verde.

## Waves
- **W1 — núcleo determinístico:** C2 (num_clusters configurável) + C3 (auto-rótulo por timbre). Mata os 87. Depende de C1 p/ o auto-rótulo (mas C2 sozinho já limita a contagem).
- **W2 — enrollment:** C1 (DoctorLock → embedding cifrado + boot + ação de menu).
- **W3 — robustez/UX:** C4 (AGC/HPF) + C5 (gate/menu/pendente).
- **Futuro (fora):** WPE dereverberation (pesquisa); SP2 LLM; SP3 Sortformer.

Ordem: W2 (enrollment) habilita o auto-rótulo de W1 — mas C2 (limitar clusters) já entrega valor sozinho. Sequência sugerida: C2 → C1 → C3 → C4 → C5.
