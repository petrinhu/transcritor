# FEATURES.md - Transcritor Médico (voice-medical-transcriber)

Este documento detalha todas as funcionalidades reais e auditadas do sistema **Transcritor Médico** (v0.1.0).

---

## 🎤 1. Motores de IA e Processamento de Áudio
- **Motor de Transcrição (Whisper):** Inferência local e offline utilizando `whisper.cpp`. Suporta múltiplos modelos com detecção automática de hardware.
- **Processamento Assíncrono (Multithreading):** A inferência da IA roda em threads separadas via `QtConcurrent`, garantindo que a interface gráfica (UI) nunca congele durante o processamento.
- **Identificação Biométrica (Diarização):** Utiliza ONNX Runtime com modelo ECAPA-TDNN para distinguir falantes automaticamente.
- **Supressão de Ruído Ativa:** Filtro RNNoise integrado para remoção de ruídos de ambiente em tempo real.
- **Processamento de Áudio Avançado:**
    - VAD (Voice Activity Detection): Detecção de silêncio inteligente.
    - Buffer Inteligente: Acúmulo de 3 segundos de áudio para maior precisão do Whisper Large.
    - Visualizador Espectrograma (FFT): Representação visual via FFTW3.

---

## 🏛 2. Inteligência Médica e Sanitização
- **Comandos de Voz Estruturais:**
    - Pontuação automática e Seções Médicas (H.D.A., Conduta, etc).
    - **Comando de Ação (ID 65):** "Abrir ajuda" ou "Mostrar manual" via voz.
- **Sanitização Médica Inteligente:** Conversão automática de siglas e termos via dicionário JSON.
- **Animação de Fala (ID 66):** Feedback visual pulsante na lista de falantes para indicar quem está sendo identificado pela IA no momento.

---

## 🔒 3. Segurança e Privacidade (LGPD)
- **Modo Stealth (Ctrl+P):** Desfoque instantâneo da interface.
- **Criptografia AES-256-GCM:** Proteção de buffers e backups locais.
- **Anonimizador LGPD:** Remoção automática de PII (CPF, nomes, e-mails).
- **Processamento 100% Local:** Conformidade total com sigilo médico.

---

## 💻 4. Integração Wayland e Fedora 43
- **Injeção de Texto Nativa:** Módulo `InjetorTexto` via DBus `org.kde.KWin.FakeInput`.
- **Assistente de Configuração (ID 64):** Wizard completo para primeira execução (Microfone, Download de Modelos e Termos).
- **Linkagem Robusta:** Configuração de RPATH ($ORIGIN) para garantir que o binário encontre todas as bibliotecas em qualquer diretório de build.

---

## 🛠 5. Ferramentas e UI/UX
- **Janela Principal:** Controle completo, lista de falantes e status de hardware.
- **Mini-UI Flutuante:** Modo compacto para produtividade extrema.
- **Ajuda Integrada (F1):** Visualizador de Markdown interno.
- **Exportação Multiformato:** Markdown, PDF, JSON, SRT e TXT.

---
*Relatório de Funcionalidades v1.0 - Alpha Estável (Auditado em 03/04/2026).*
