# 🩺 Transcritor Médico (voice-medical-transcriber)

O **Transcritor Médico** é uma solução de ponta para transcrição clínica local, desenvolvida para unir **privacidade absoluta (LGPD)**, **precisão técnica** e **produtividade extrema**. Projetado especificamente para o ecossistema **Fedora 43 + KDE Plasma 6 (Wayland)**.

---

## 🌟 Diferenciais Tecnológicos

*   **Identificação Biométrica (Diarização):** Motor ONNX (ECAPA-TDNN) que distingue automaticamente o médico do paciente com alta precisão.
*   **Privacidade Stealth (Ctrl+P):** Filtro de desfoque neural instantâneo para ocultar dados sensíveis em ambientes compartilhados.
*   **Comandos de Voz Estruturais:** Formatação de seções médicas (HDA, Conduta, Exame Físico) e listas inteligentes por voz.
*   **Injeção Nativa Wayland:** Integração via DBus com o KWin para escrita direta em qualquer prontuário eletrônico.
*   **Processamento 100% Offline:** Nenhuma amostra de áudio ou texto sai do seu computador.

---

## 💻 Stack Tecnológica

*   **Linguagem:** C++20 (Modern C++, Smart Pointers, RAII).
*   **Interface:** Qt6 (Widgets) com suporte nativo a Wayland.
*   **IA de Transcrição:** `whisper.cpp` (OpenAI Whisper local).
*   **IA de Biometria:** `ONNX Runtime` (Modelo ECAPA-TDNN).
*   **Processamento de Áudio:** `RNNoise` (Supressão), `FFmpeg` (libav), `FFTW3`.
*   **Injeção de Texto:** `DBus` (`org.kde.KWin.FakeInput`).
*   **Segurança:** `OpenSSL` (AES-256-GCM), `SQLite` (Persistência Criptografada).
*   **Build System:** `CMake`.

---

## 📖 Guia Rápido de Uso (F1)

### 🎤 Operação Básica
1.  **Iniciar:** `Ctrl+R` ou ícone de microfone.
2.  **Pausar/Retomar:** `Barra de Espaço` (atalho tátil) ou comando de voz "Pausar gravação".
3.  **Encerrar:** `Ctrl+T` ou ícone de parar.
4.  **Limpeza:** Comando de voz "Limpar tudo" ou "Apagar última frase".

### 🗣️ Comandos de Voz Médicos
*   **Seções:** "Nova seção Exame Físico", "Histórico da doença", "Hipótese diagnóstica".
*   **Listas:** "Iniciar lista", "Próximo item", "Encerrar lista".
*   **Pontuação:** "ponto", "vírgula", "interrogação", "novo parágrafo".

### ⌨️ Atalhos Principais
*   `F1`: Abre este guia de Ajuda integrado.
*   `Ctrl+S`: Salva a transcrição (Markdown, PDF, JSON).
*   `Ctrl+P`: Ativa/Desativa o **Modo Stealth** (Desfoque).
*   `Ctrl+D`: Abre o **Editor de Dicionário** (Siglas e Medicamentos).
*   `🌗 Click`: Alterna entre temas Light, Dark e Automático.

---

## 🛠 Instalação (Fedora 43+)

### 1. Dependências Críticas
```bash
sudo dnf install qt6-qtmultimedia-devel qt6-qtwayland-devel cmake gcc-c++ \
                 portaudio-devel fftw-devel openssl-devel onnxruntime-devel \
                 rnnoise-devel ffmpeg-devel
```

### 2. Compilação e Execução
```bash
git clone --recursive https://codeberg.org/drpetrus/voice-medical-transcriber.git
cd voice-medical-transcriber
mkdir build && cd build
cmake .. && make -j$(nproc)
./transcritor
```

---

## 📊 Monitoramento de Hardware
A Barra de Status exibe em tempo real:
*   **CPU:** Carga atual do processador (via `/proc/stat`).
*   **GPU:** Backend ativo (CUDA, Vulkan ou CPU) para inferência do Whisper.

---

## 👨‍⚕️ Autor e Licença
*   **Autor:** Dr. Petrus Silva Costa.
*   **Início do Projeto:** 29 de março de 2026.
*   **Tecnologias:** C++20, Qt6, Whisper.cpp, RNNoise, ONNX Runtime.
*   **Licença:** PolyForm Noncommercial License 1.0.0.
*   **Contato:** [psilva.md@gmail.com](mailto:psilva.md@gmail.com)
*   **Repositório:** [Codeberg/drpetrus/voice-medical-transcriber](https://codeberg.org/drpetrus/voice-medical-transcriber)

---
*Forks e sugestões técnicas são bem-vindos via repositório oficial.*
