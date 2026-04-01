# Arquitetura do Sistema - Transcritor Médico

## Visão Geral

O **voice-medical-transcriber** segue **Clean Architecture** com 3 camadas bem definidas, garantindo separação de responsabilidades, testabilidade e manutenção.

```
┌─────────────────────────────────────────────────────────────┐
│                    FRONTEND (Qt6 Widgets)                    │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ MainWindow  │  │ ConfigPanel │  │ LiveAudioPreview    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ SpeakerList │  │ MiniPanel   │  │ Help/About Dialogs  │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
                              ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    MIDDLEWARE (Processamento)                │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ VADProcessor│  │ AudioNorm   │  │ NoiseSupressor (RNN)│  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ CommandProc │  │ MedSanitizer│  │ LGPDAnonimizer      │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ PromptMgr   │  │ DictManager │  │ GPUDetector         │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
                              ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    BACKEND (Infraestrutura)                  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │AudioCapture │  │Whisper (CPP)│  │ Diarization (ONNX)  │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐                           │
│  │  FileIO     │  │  ModelMgr   │                           │
│  └─────────────┘  └─────────────┘                           │
└─────────────────────────────────────────────────────────────┘
```

## Princípios SOLID Aplicados

- **SRP (Single Responsibility):** O `ProcessadorComandos` cuida apenas da lógica de voz, enquanto o `InjetorTexto` cuida apenas da escrita no sistema.
- **OCP (Open/Closed):** O sistema de formatadores (`IFormatador`) permite adicionar novos formatos (PDF, SRT, etc.) sem alterar o núcleo da `JanelaPrincipal`.
- **DIP (Dependency Inversion):** O Frontend interage com abstrações de motores de IA, permitindo trocar o backend (ex: CPU para GPU) de forma transparente.

## Camadas e Componentes Recentes

### Frontend (Qt6)
- **JanelaAjuda:** Renderizador de Markdown interno para o `README.md` (F1).
- **Monitor de Hardware:** Timer integrado que monitora CPU (`/proc/stat`) e GPU.
- **Modo Stealth:** Filtro de desfoque neural (`QGraphicsBlurEffect`) para privacidade.

### Middleware (Inteligência)
- **ProcessadorComandos:** Regex engine para comandos estruturais (seções, listas e ações).
- **SupressorRuido:** Integração RNNoise para filtragem de ruído de fundo em tempo real.

### Backend (Motores)
- **MotorWhisper:** Inferência local utilizando `whisper.cpp`.
- **MotorDiarizacao:** Inferência ONNX (ECAPA-TDNN) para identificação biométrica de falantes.

## Fluxo de Dados

```
Microfone → RNNoise → Normalizador → VAD → Buffer → Whisper (c/ Prompt Médico)
                                                      ↓
                                            Processador de Comandos
                                                      ↓
                                            Sanitizador (Siglas)
                                                      ↓
                                            Anonimizador (LGPD)
                                                      ↓
                                            Injetor de Texto / UI
```

## Considerações Wayland (Fedora 43)
O sistema utiliza `org.kde.KWin.FakeInput` via DBus para garantir que a injeção de texto funcione nativamente no Wayland, evitando dependências obsoletas do X11.
