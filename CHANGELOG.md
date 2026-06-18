# Changelog

Todas as mudanças notaveis do projeto sao documentadas aqui.

Formato baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/).
Versionamento segue [Semantic Versioning](https://semver.org/lang/pt-BR/).

---

## [Nao lancado]

### Adicionado

- **Export diarizado SRT:** acao "Exportar diarizado" gera arquivo `.srt` com timecode
  relativo `HH:MM:SS,mmm` e rotulo de falante por bloco. Especificacao:
  [`docs/superpowers/specs/2026-06-18-export-diarizado-srt-txt-design.md`](docs/superpowers/specs/2026-06-18-export-diarizado-srt-txt-design.md).
- **Export diarizado TXT:** mesmo export gera arquivo `.txt` com formato
  `dd/MM/yyyy - HH:mm:ss.zzz | [falante]: texto` (data-hora absoluta, 24h). Insumo
  direto para colar numa LLM externa e gerar prontuario SOAP.
- **Decode intermediario (linha provisoria ao vivo):** durante a gravacao, a UI exibe
  a transcricao parcial do chunk em processamento antes de confirmar o segmento.

### Alterado

- **Migracao STT: whisper.cpp → sherpa-onnx v1.13.3 + Whisper large-v3 ONNX.**
  O engine anterior (whisper.cpp) foi substituido pela integracao via sherpa-onnx com
  modelo Whisper large-v3 em formato ONNX rodando na GPU via CUDA (onnxruntime).
  Motivo: distribuicao rpm/deb/aur sem bundle cuBLAS/cuDNN e sem restricao de licenca
  NVIDIA. Ver ADR-0005 em [`docs/adr/`](docs/adr/).
- **Migracao diarizacao: ECAPA-TDNN → sherpa-onnx OfflineSpeakerDiarization.**
  Motor anterior (ECAPA-TDNN standalone) substituido por
  `sherpa-onnx::OfflineSpeakerDiarization` = pyannote-segmentation-3.0 +
  embedding CAM++ advanced (Apache-2.0, EER 0.50%) + FastClustering. Zero Python.
- **Rotulos de diarizacao genericos (`pessoa_0`, `pessoa_1`, ...):** o app nao assume
  automaticamente quem e o medico. O medico renomeia os rotulos manualmente via
  ListaFalantes na UI. Elimina falso-positivo de identidade clinica.
- **Diarizacao movida para CPU multi-thread em lote pos-stop:** a diarizacao roda
  de forma assincrona apos o encerramento da gravacao, sem travar o app durante a
  consulta. Suporta sessoes de ate 1h sem degradacao.
- **Cadencia de finalizacao do ditado continuo: 28s → 10s** (chunking VAD-driven).
  Melhora a responsividade da linha provisoria ao vivo.
- **Remocao de RNNoise/NormalizadorAudio do pipeline STT:** o modelo Whisper
  large-v3 dispensa pre-processamento de supressao de ruido externo. A cadeia de
  audio foi simplificada (HPF + VAD).

### Corrigido

- **Timecode SRT agora e relativo (era epoch absoluto):** o arquivo `.srt` gerado
  usava timestamp epoch Unix como timecode, quebrando players SRT padrao. Agora usa
  `HH:MM:SS,mmm` relativo ao inicio da gravacao.
- **Status da UI nao ficava mais preso apos a diarizacao:** o sinal `statusAlterado`
  estava desconectado do `labelStatus` na `JanelaPrincipal`; a UI permanecia com
  "Diarizando..." mesmo apos a conclusao. Sinal reconectado (commit `62b9eb0`).

---

<!-- Template de versao futura:
## [X.Y.Z] - YYYY-MM-DD

### Adicionado
### Alterado
### Descontinuado
### Removido
### Corrigido
### Seguranca
-->
