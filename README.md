# Transcritor Médico (voice-medical-transcriber)

Transcritor médico local de alta performance com separação de vozes (diarização), focado em privacidade (LGPD) e produtividade no ambiente Fedora 43 + KDE Plasma 6 (Wayland).

## 🚀 Status do Projeto (Sprint 4 Concluída)

O sistema já está funcional e inclui as seguintes tecnologias:
- **IA de Transcrição:** whisper.cpp (Inference engine local).
- **IA de Áudio:** RNNoise (Supressão de ruído ativa).
- **IA de VAD:** Detecção de voz vs silêncio.
- **Injeção Wayland:** Escrita direta via DBus FakeInput do KWin.
- **Segurança:** Anonimização LGPD e Criptografia AES-256-GCM.
- **Vocabulário:** Editor de dicionário CRUD com 2200+ siglas e 800+ medicamentos pré-carregados.

## 🛠 Arquitetura (SOLID)

Seguimos Clean Architecture com camadas bem definidas:
1. **Frontend:** Qt6 Widgets (Wayland-native).
2. **Middleware:** Lógica de negócio, Sanitização, Anonimização, Prompting.
3. **Backend:** Drivers de áudio (PipeWire), Motores de IA (Whisper/RNNoise/ONNX), DB (SQLite).

## 📦 Como Instalar (Fedora)

### Dependências
```bash
sudo dnf install qt6-qtmultimedia-devel qt6-qtwayland-devel cmake gcc-c++ portaudio-devel fftw-devel
```

### Build
```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

## ⌨️ Atalhos Úteis
- **Barra de Espaço:** Pausar/Continuar gravação (quando o widget estiver focado).
- **Injeção Direta:** O texto é injetado automaticamente no campo de prontuário ativo via DBus.

## 📄 Licença
Consulte `LICENSE.md` para detalhes.
