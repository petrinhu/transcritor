# Arquitetura do Sistema

## Visão Geral

O **voice-medical-transcriber** segue **Clean Architecture** com 3 camadas bem definidas, garantindo separação de responsabilidades, testabilidade e manutenção.

```
┌─────────────────────────────────────────────────────────────┐
│                    FRONTEND (Qt6 Widgets)                    │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ MainWindow  │  │ ConfigPanel │  │ LiveAudioPreview    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ SpeakerList │  │ MiniPanel   │  │ DictionaryEditor    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
                              ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    MIDDLEWARE (Processamento)                │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ VADProcessor│  │ AudioNorm   │  │ NoiseSupressor (RNN)│  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ TextInjector│  │ MedSanitizer│  │ LGPDAnonimizer      │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ PromptMgr   │  │ DictManager │  │ GPUDetector         │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
                              ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    BACKEND (Infraestrutura)                  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │AudioCapture │  │WhisperInfer │  │  DiarizationEngine  │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐                           │
│  │  FileIO     │  │  ModelMgr   │                           │
│  └─────────────┘  └─────────────┘                           │
└─────────────────────────────────────────────────────────────┘
```

## Princípios SOLID

O projeto segue rigorosamente os princípios SOLID, com destaque para:
- **SRP (Single Responsibility):** Cada classe do Middleware (ex: `SupressorRuido`) resolve apenas um problema técnico.
- **DIP (Dependency Inversion):** O Frontend não conhece detalhes da implementação do Whisper ou do RNNoise.

## Camadas e Novos Componentes

### Frontend (Qt6 Widgets)
- **JanelaPrincipal:** Orquestrador da interface.
- **MiniPainel:** Widget flutuante (Always-on-top) para uso discreto em Wayland.
- **PreviewAudio:** Visualização de forma de onda em tempo real.

### Middleware (Lógica de Negócio e IA)
- **SupressorRuido (RNNoise):** Limpeza neural de áudio para ambientes barulhentos.
- **InjetorTexto:** Automação de escrita via DBus/FakeInput (compatível com Wayland/Plasma).
- **SanitizadorMedico:** Expansão de siglas e correção de pontuação baseada em JSON.
- **AnonimizadorLGPD:** Remoção automática de PII (CPF, Nomes, IDs) do texto.
- **GerenciadorPrompts:** Injeção de contexto técnico para especialidades médicas.
- **GerenciadorDicionario:** Gerencia a persistência de termos customizados no diretório de dados local.

### Backend (Hardware e Motores)
- **MotorWhisper:** Wrapper de inferência para o whisper.cpp.
- **MotorDiarizacao:** Identificação de quem está falando.
- **CapturadorAudio:** Interface com PipeWire via QtMultimedia.

## Fluxo de Dados Atualizado

```
Microfone → RNNoise → Normalizador → VAD → Buffer → Whisper (c/ Prompt Médico)
                                                      ↓
                                            Sanitizador (Siglas)
                                                      ↓
                                            Anonimizador (LGPD)
                                                      ↓
                                            Injetor de Texto (DBus) / UI
```

## Estrutura de Diretórios

```
transcritor/
├── src/
│   ├── backend/      (Motores e Hardware)
│   ├── middleware/   (Processamento e Segurança)
│   ├── frontend/     (UI e Widgets)
│   └── utils/        (Formatadores e Logs)
├── include/          (Headers organizados por camadas)
├── resources/        (QSS, Ícones e JSONs de Vocabulário)
└── tests/            (Suíte de auditoria e unitários)
```

## Considerações Wayland
Devido ao ambiente Fedora 43, componentes que exigem interação com o sistema (Injeção de Texto e Global Shortcuts) utilizam protocolos nativos do Wayland ou interfaces DBus do KWin, evitando o uso do X11/xdotool.
