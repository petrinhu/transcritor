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

## ✅ Sprint 5: Refatoração de Interface (Concluído)
- [x] Implementar `QToolBar` profissional com ícones (ID 50)
- [x] Expandir `QMenuBar` (Editar, Configurar, Help) (ID 51)
- [x] Criar Painel de Configurações Completo (Tabs HW/AI/UI) (ID 52)
- [x] Vincular atalhos padrão (Ctrl+S, Ctrl+Z, F1) (ID 53)
- [x] Diarização Real via ONNX (ECAPA-TDNN) (ID 47)
- [x] Comandos de Voz Estruturais (ID 37)

## ⏳ Sprint 6: Polimento, UX e Documentação (Próximo)
- [x] **Ícone Dinâmico:** Alternar ícone do tema (Light/Dark) (ID 54)
- [ ] **Exportação Inteligente:** Opções de pasta (Default/Custom) via RadioButtons (ID 55)
- [ ] **Feedback UI:** Hover effects em menus e Tooltips em botões (ID 56)
- [ ] **Modo Privacidade:** Atalho Ctrl+P para borrar texto (ID 59)
- [ ] **Status Bar:** Monitor de hardware (CPU/GPU) (ID 63)
- [ ] **Ajuda Interna:** Visualizador de README (F1) e Menu Ajuda (ID 67)
- [ ] **Refatoração Sobre:** Dados Dr. Petrus e projeto (ID 57)
- [x] **README.md:** Guia de ajuda e instalação integrado (ID 58)

## 🔴 Pendências de Longo Prazo e IA Avançada
- [ ] Indicador de Confiança da Transcrição (Whisper) (ID 60)
- [ ] Visualizador FFT / Espectrograma (ID 61)
- [ ] Auto-Save Inteligente com Buffer Criptografado (ID 62)
- [ ] Quick Setup Wizard para usuários novos (ID 64)
- [ ] Comando de Voz: "Abrir Ajuda" (ID 65)
- [ ] Animação "Falando agora" na Lista de Falantes (ID 66)
- [ ] Dashboard de métricas WER/DER (ID 44)
- [ ] Suíte de Auditoria Final (T1-A10)
