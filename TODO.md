# TODO.md - Lista de Tarefas

## 🚀 Sprint 1: Estrutura Básica (Semana 1)

### Backend
- [ ] Criar `CapturadorAudio` (QtMultimedia)
- [ ] Criar `MotorWhisper` (wrapper whisper.cpp)
- [ ] Criar `LeitorEscritorArquivos` (WAV/MP3)
- [ ] Criar `GerenciadorModelos` (download)
- [ ] Implementar `ModelChecksum` (Validação SHA-256)
- [ ] Implementar `AudioRAII` (Gestão de recursos de hardware)

### Middleware
- [ ] Criar `ProcessadorVAD` (detecção voz)
- [ ] Criar `NormalizadorAudio` (RMS, ganho)
- [ ] Criar `ThreadPool` (thread pool)
- [ ] Implementar `SecureBuffer` (Limpeza de RAM para LGPD)
- [ ] Implementar `HotSwapModel` (Troca de modelos em runtime)

### Frontend
- [ ] Criar `JanelaPrincipal` ( QMainWindow )
- [ ] Criar `PainelConfiguracoes` (QDialog)
- [ ] Criar widgets básicos (botões, labels)
- [ ] Implementar `DoctorLock` (Calibração de voz)

### Infra
- [ ] CMakeLists.txt funcional
- [ ] whisper.cpp FetchContent
- [ ] Script build-fedora.sh
- [ ] .gitignore

---

## 🚀 Sprint 2: Transcrição Básica (Semana 2)

### Backend
- [ ] Integrar whisper.cpp inference
- [ ] Implementar carregamento de modelos
- [ ] Suporte a WAV (leitura/escrita)
- [ ] Suporte a MP3 (via ffmpeg)

### Middleware
- [ ] VAD com WebRTC (simples)
- [ ] Normalização RMS-16dB
- [ ] Buffer circular thread-safe

### Frontend
- [ ] Botão gravar/parar
- [ ] Label com status
- [ ] Exibir transcrição em tempo real

### Integração
- [ ] Fluxo: Mic → VAD → Whisper → Texto
- [ ] Salvamento em .md simples

---

## 🚀 Sprint 3: Diarização (Semana 3-4)

### Backend
- [ ] MotorDiarizacao (clustering)
- [ ] Extração de embeddings (ONNX)
- [ ] Comparação de embeddings

### Middleware
- [ ] GerenciadorEmbeddings
- [ ] Clustering online (DBSCAN)
- [ ] Identificação "médico" vs "paciente"

### Frontend
- [ ] ListaFalantes (QListWidget)
- [ ] Cores por falante
- [ ] Label [médico], [pessoa1], etc.

### Saída
- [ ] FormatadorMarkdown com timestamps
- [ ] JSON sidecar com metadados
- [ ] Formato: `[HH:MM:SS.mmm] [falante] texto`

---

## 🚀 Sprint 4: GPU e Performance (Semana 5)

### Backend
- [ ] DetectorGPU (CUDA)
- [ ] DetectorGPU (Vulkan)
- [ ] Fallback CPU automático

### Middleware
- [ ] Otimizar ThreadPool
- [ ] Pipeline assíncrono
- [ ] Reduzir latência

### Frontend
- [ ] Indicator GPU ativa (CUDA/Vulkan/CPU)
- [ ] PreviewAudio (waveform QGraphicsView)
- [ ] Progresso em tempo real

### Performance
- [ ] Benchmark large-v3 tempo real
- [ ] Memory profiling
- [ ] Reduzir alocações

---

## 🚀 Sprint 5: Polimento (Semana 6)

### Frontend
- [ ] Ícones (resources/icons)
- [ ] Temas (claro/escuro)
- [ ] Acessibilidade (tab order, atalhos)

### Configuração
- [ ] Salvar settings (~/.config/)
- [ ] Microfone preferido
- [ ] Modelo preferido
- [ ] Pasta saída padrão

### Tratamento Erros
- [ ] Mensagens amigáveis
- [ ] Recuperação de falhas
- [ ] Logs (sem áudio)

### Documentação
- [ ] README.md completo
- [ ] Doxygen comments
- [ ] ARCHITECTURE.md atualizado

---

## 🚀 Sprint 6: QA e Release (Semana 7-8)

### Testes
- [ ] Testes unitários (gtest)
- [ ] Testes integração
- [ ] Valgrind (memory leaks)
- [ ] AddressSanitizer
- [ ] ThreadSanitizer

### Segurança
- [ ] CVE scan (trivy)
- [ ] Hardening (checksec)
- [ ] Dependências atualizadas

### QA
- [ ] Teste Fedora 43+
- [ ] Teste Debian 12/13
- [ ] Teste Arch/Manjaro
- [ ] WER/DER com dataset médico

### Release
- [ ] Tag v0.1.0-beta
- [ ] CHANGELOG.md
- [ ] Codeberg release
- [ ] Anúncio comunidade

---

## 📊 Métricas de Qualidade

| Métrica | Meta | Atual |
|---------|------|-------|
| Test Coverage | 70% | 0% |
| WER (médico) | <5% | - |
| DER (diarização) | <10% | - |
| Latência | <500ms | - |
| Memory Leaks | 0 | - |
| clang-tidy warnings | 0 | - |

---

## 🐛 Bugs Conhecidos

*Nenhum registrado ainda (projeto inicial)*

---

## 💡 Ideas / Backlog

- [ ] Suporte a múltiplos idiomas
- [ ] Export HL7 FHIR
- [ ] Integração prontuário eletrônico
- [ ] Comandos de voz ("novo paciente", "pausar")
- [ ] Plugin system para pós-processamento
- [ ] Mobile companion app (KDE Connect?)
