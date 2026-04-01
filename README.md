# 🩺 Transcritor Médico (voice-medical-transcriber)

O **Transcritor Médico** é uma ferramenta de alta performance para transcrição local de consultas e procedimentos, desenvolvida com foco total em **privacidade (LGPD)** e **produtividade**. O sistema utiliza inteligência artificial de ponta (Whisper e ONNX) para garantir precisão técnica em ambiente **Fedora 43 + KDE Plasma 6 (Wayland)**.

---

## 📖 Guia de Ajuda e Comandos (F1)

### 🎤 Como Usar
1.  **Iniciar Gravação:** Clique no ícone de microfone ou use `Ctrl+R`.
2.  **Pausar/Retomar:** Pressione a **Barra de Espaço** (atalho rápido) ou use comandos de voz.
3.  **Encerrar:** Clique no ícone de parar ou use `Ctrl+T`.
4.  **Exportar:** O texto é injetado automaticamente no prontuário (via DBus/Wayland) e pode ser salvo em Markdown, PDF ou JSON via `Ctrl+S`.

### 🗣️ Comandos de Voz Estruturais
Você pode formatar o texto enquanto fala:
*   **Pontuação:** "ponto", "vírgula", "dois pontos", "interrogação", "exclamação".
*   **Parágrafos:** "nova linha", "novo parágrafo", "pular linha".
*   **Seções Médicas:** 
    *   "Nova seção [Nome]" (ex: "Nova seção Identificação").
    *   "Queixa principal", "Histórico da doença" (HDA).
    *   "Antecedentes pessoais", "Antecedentes familiares".
    *   "Exame físico", "Hipótese diagnóstica", "Conduta", "Prescrição".
*   **Listas:** 
    *   "Iniciar lista" ou "Começar lista".
    *   "Próximo item" ou "Novo item".
    *   "Encerrar lista".
*   **Ações:** 
    *   "Apagar última frase" ou "Corrigir anterior" (remove o último bloco falado).
    *   "Pausar gravação", "Continuar gravação".
    *   "Copiar transcrição", "Limpar tudo", "Salvar transcrição".

### ⌨️ Atalhos de Teclado
*   `Espaço`: Pausar / Retomar Gravação (alterna estado).
*   `Ctrl+R`: Iniciar Gravação.
*   `Ctrl+T`: Parar Gravação.
*   `Ctrl+S`: Salvar / Exportar Transcrição.
*   `Ctrl+P`: **Modo Stealth** (Borrar texto na tela para privacidade rápida).
*   `Ctrl+D`: Abrir Editor de Dicionário (Siglas/Medicamentos).
*   `F1`: Abrir esta Ajuda.

---

## 🛠 Instalação e Requisitos (Fedora 43+)

### Dependências do Sistema
```bash
sudo dnf install qt6-qtmultimedia-devel qt6-qtwayland-devel cmake gcc-c++ \
                 portaudio-devel fftw-devel openssl-devel onnxruntime-devel \
                 rnnoise-devel ffmpeg-devel
```

### Compilação
```bash
git clone --recursive https://codeberg.org/drpetrus/voice-medical-transcriber.git
cd voice-medical-transcriber
mkdir build && cd build
cmake ..
make -j$(nproc)
./transcritor
```

---

## 🛡️ Privacidade e IA
*   **Transcrição Offline:** O Whisper roda 100% local no seu hardware (GPU/CPU).
*   **Diarização ONNX:** Identifica Médico vs Paciente automaticamente usando ECAPA-TDNN.
*   **Anonimização LGPD:** Remove automaticamente nomes, CPFs e dados sensíveis se ativado.
*   **Criptografia:** Backups e arquivos salvos são protegidos com AES-256-GCM.

---

## 👨‍⚕️ Créditos e Licença
*   **Autor:** Dr. Petrus Silva Costa.
*   **Início do Projeto:** 29/03/2026.
*   **Tecnologias:** C++20, Qt6, Whisper.cpp, RNNoise, ONNX Runtime.
*   **Licença:** PolyForm Noncommercial License 1.0.0 (Uso restrito para o Dr. Petrus Silva Costa).
*   **Contato:** [psilva.md@gmail.com](mailto:psilva.md@gmail.com)
*   **Repositório:** [Codeberg/drpetrus/voice-medical-transcriber](https://codeberg.org/drpetrus/voice-medical-transcriber)

---
*Forks, sugestões e PRs são bem-vindos via Codeberg.*
