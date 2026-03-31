# TODO.md - Lista de Tarefas

## ✅ Sprint 1: Estrutura Básica (Semana 1) - CONCLUÍDO

### Backend
- [x] Criar `CapturadorAudio` (QtMultimedia)
- [x] Criar `MotorWhisper` (wrapper whisper.cpp)
- [x] Criar `LeitorEscritorArquivos` (WAV/MP3 via FFmpeg)
- [x] Criar `GerenciadorModelos` (download)
- [x] Implementar `ModelChecksum` (Validação SHA-256)
- [x] Implementar `AudioRAII` (Gestão de recursos de hardware)

### Middleware
- [x] Criar `ProcessadorVAD` (Energia RMS + Hysteresis)
- [x] Criar `NormalizadorAudio` (RMS, ganho)
- [x] Criar `ThreadPool` (thread pool)
- [x] Implementar `SecureBuffer` (Limpeza de RAM para LGPD)
- [x] Implementar `HotSwapModel` (Troca de modelos em runtime)

### Frontend
- [x] Criar `JanelaPrincipal` ( QMainWindow )
- [x] Criar `PainelConfiguracoes` (QDialog)
- [x] Criar widgets básicos (botões, labels)
- [x] Implementar `DoctorLock` (Calibração de voz)

### Infra
- [x] CMakeLists.txt funcional
- [x] whisper.cpp FetchContent
- [x] Script build-fedora.sh
- [x] .gitignore

---

## ✅ Sprint 2: Transcrição Básica (Semana 2) - CONCLUÍDO

### Backend
- [x] Integrar whisper.cpp inference
- [x] Implementar carregamento de modelos
- [x] Suporte a WAV (leitura/escrita)
- [x] Suporte a MP3 (via ffmpeg)
- [ ] **Inteligência Contextual (Medical Prompting)**

### Middleware
- [x] VAD com RMS (Energia)
- [x] Normalização RMS-16dB
- [x] Buffer circular thread-safe

### Frontend
- [x] Botão gravar/parar
- [x] Label com status
- [x] Exibir transcrição em tempo real

### Integração
- [x] Fluxo: Mic → VAD → Whisper → Texto
- [x] Salvamento em .md simples

---

## 🚀 Sprint 3: Diarização (Semana 3-4) - EM ANDAMENTO

### Backend
- [x] MotorDiarizacao (clustering básico via heurística spectral)
- [ ] Extração de embeddings (ONNX) - *Pendente: trocar heurística por modelo real*
- [x] Comparação de embeddings (Similaridade de Cosseno)

### Middleware
- [ ] GerenciadorEmbeddings
- [ ] Clustering online (DBSCAN)
- [x] Identificação "médico" vs "paciente" (Lógica DoctorLock)

### Frontend
- [x] ListaFalantes (QListWidget)
- [ ] Cores por falante
- [ ] Label [médico], [pessoa1], etc.

### Saída
- [x] FormatadorMarkdown com timestamps
- [x] JSON sidecar com metadados
- [x] Formato: `[HH:MM:SS.mmm] [falante] texto`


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
- [ ] **Anonimização Dinâmica (LGPD Plus)**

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
- [ ] **Dashboard de métricas WER/DER**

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
