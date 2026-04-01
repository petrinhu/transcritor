# TODO.md - Lista de Tarefas

## ✅ Sprint 1 & 2: Estrutura e IA Base (Concluído)
- [x] Criar `CapturadorAudio` (QtMultimedia/PipeWire)
- [x] Criar `MotorWhisper` (wrapper whisper.cpp)
- [x] Implementar `DetectorGPU` (Detecção dinâmica CUDA/Vulkan/CPU)
- [x] Camada de Persistência SQLite (`GerenciadorBanco`)
- [x] Criptografia AES-256-GCM para arquivos e backup

## ✅ Sprint 3: Inteligência e Segurança (Concluído)
- [x] **Supressão de Ruído Ativa:** Integração `RNNoise` (ID 45)
- [x] **Sanitização Médica:** Expansão de siglas via JSON dinâmico (ID 36)
- [x] **Anonimização LGPD:** Remoção de nomes, CPFs e IDs (ID 38)
- [x] **Medical Prompting:** Especialidades médicas (ID 42)
- [x] **Injeção Wayland:** Escrita direta via DBus KWin/FakeInput (ID 34)

## ✅ Sprint 4: UX e Vocabulário (Concluído)
- [x] **Mini-UI:** Widget flutuante Always-on-top para Wayland (ID 46)
- [x] **Atalho Inteligente:** Barra de Espaço para Pausar/Retomar (ID 48)
- [x] **Editor de Dicionário:** CRUD de termos via App (ID 49)
- [x] **Vocabulário Médico:** 2200+ siglas e 800+ medicamentos integrados

## ⏳ Sprint 5: Refatoração de Interface (Próximo)
- [ ] Implementar `QToolBar` profissional com ícones (ID 50)
- [ ] Expandir `QMenuBar` (Editar, Configurar, Help) (ID 51)
- [ ] Criar Painel de Configurações Completo (Tabs HW/AI/UI) (ID 52)
- [ ] Vincular atalhos padrão (Ctrl+S, Ctrl+Z, F1) (ID 53)

## 🔴 Pendências de Longo Prazo
- [x] Diarização Real via ONNX (ECAPA-TDNN) (ID 47)
- [x] Comandos de Voz Estruturais (ID 37)
- [ ] Dashboard de métricas WER/DER (ID 44)
- [ ] Suíte de Auditoria Final (T1-A10)
