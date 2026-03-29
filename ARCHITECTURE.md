# Arquitetura do Sistema

## Visão Geral

O **voice-medical-transcriber** segue **Clean Architecture** com 3 camadas bem definidas, garantindo separação de responsabilidades, testabilidade e manutenção.

```
┌─────────────────────────────────────────────────────────────┐
│                    FRONTEND (Qt6 Widgets)                    │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ MainWindow  │  │ ConfigPanel │  │ LiveAudioPreview    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐                           │
│  │ SpeakerList │  │ Transcriber │                           │
│  └─────────────┘  └─────────────┘                           │
└─────────────────────────────────────────────────────────────┘
                              ↓ (interfaces)
┌─────────────────────────────────────────────────────────────┐
│                    MIDDLEWARE (Processamento)                │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │ VADProcessor│  │ AudioNorm   │  │ SpeakerEmbedding    │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
│  ┌─────────────┐  ┌─────────────┐                           │
│  │ ThreadPool  │  │ GPUDetector │                           │
│  └─────────────┘  └─────────────┘                           │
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

### 1. Single Responsibility Principle (SRP)

Cada classe tem **uma única responsabilidade**:

- `CapturadorAudio`: apenas captura áudio do microfone
- `ProcessadorVAD`: apenas detecta voz vs silêncio
- `TranscritorWhisper`: apenas executa inferência
- `JanelaPrincipal`: apenas gerencia UI
- `GerenciadorModelos`: apenas baixa/gerencia modelos Whisper

**Exemplo:**
```cpp
// ❌ VIOLA SRP
class Transcritor {
    void capturarAudio();
    void transcrever();
    void salvarArquivo();
    void mostrarUI();
};

// ✅ SEGUE SRP
class CapturadorAudio { void capturar(); };
class TranscritorWhisper { std::string transcrever(); };
class GerenciadorArquivos { void salvar(); };
```

### 2. Open/Closed Principle (OCP)

Classes abertas para extensão, fechadas para modificação:

```cpp
// Base abstrata para backends de GPU
class BackendGPU {
public:
    virtual bool detectarSuporte() = 0;
    virtual void executarInferencia() = 0;
};

// Extensões sem modificar base
class BackendCUDA : public BackendGPU { /* ... */ };
class BackendVulkan : public BackendGPU { /* ... */ };
class BackendCPU : public BackendGPU { /* ... */ };
```

### 3. Liskov Substitution Principle (LSP)

Subclasses devem ser substituíveis pelas bases:

```cpp
// Todas as implementações de VAD são intercambiáveis
class DetectorVAD {
public:
    virtual bool detectarVoz(const std::vector<float>& amostras) = 0;
};

// SileroVAD e WebRTCVAD podem ser usados no mesmo lugar
class SileroVAD : public DetectorVAD { /* ... */ };
class WebRTCVAD : public DetectorVAD { /* ... */ };
```

### 4. Interface Segregation Principle (ISP)

Interfaces pequenas e específicas:

```cpp
// ❌ Interface "gorda"
class ProcessadorAudio {
    virtual void capturar() = 0;
    virtual void transcrever() = 0;
    virtual void salvar() = 0;
    virtual void mostrarProgresso() = 0;
};

// ✅ Interfaces segregadas
class Capturavel { virtual void capturar() = 0; };
class Transcrivavel { virtual std::string transcrever() = 0; };
class Salvavel { virtual void salvar() = 0; };
```

### 5. Dependency Inversion Principle (DIP)

Depender de abstrações, não implementações:

```cpp
// ❌ Depende de implementação concreta
class ServicoTranscricao {
    TranscritorWhisper* transcritor;  // Concreto!
};

// ✅ Depende de abstração
class ServicoTranscricao {
    Transcrivavel* transcritor;  // Abstração!
    
public:
    ServicoTranscricao(Transcrivavel* t) : transcritor(t) {}
};
```

## Camadas

### Frontend (Qt6 Widgets)

**Responsabilidade:** Interface com usuário, exibição, interação.

**Componentes:**
- `MainWindow`: janela principal, menus, ações
- `PainelConfiguracoes`: configurações de modelo, microfone, GPU
- `PreviewAudio`: visualização de waveform em tempo real
- `ListaFalantes`: mostra falantes detectados (médico, paciente1, etc.)
- `TranscritorWidget`: exibe transcrição em tempo real

**NÃO faz:** Processamento de áudio, inferência, I/O de arquivos.

### Middleware (Processamento)

**Responsabilidade:** Transformação, normalização, orquestração.

**Componentes:**
- `ProcessadorVAD`: detecta segmentos de voz
- `NormalizadorAudio`: aplica ganho, normalização RMS
- `GerenciadorEmbeddings`: compara embeddings de falantes
- `ThreadPool`: gerencia threads para processamento paralelo
- `DetectorGPU`: detecta CUDA/Vulkan disponível

**NÃO faz:** Captura direta de hardware, inferência Whisper, UI.

### Backend (Infraestrutura)

**Responsabilidade:** Acesso a hardware, bibliotecas externas, I/O.

**Componentes:**
- `CapturadorAudio`: QtMultimedia + PipeWire
- `MotorWhisper`: wrapper do whisper.cpp
- `MotorDiarizacao`: clustering de embeddings
- `LeitorEscritorArquivos`: WAV, MP3, Markdown, JSON
- `GerenciadorModelos`: download de modelos Whisper

**NÃO faz:** Lógica de negócio, UI, decisões de orchestration.

## Fluxo de Dados

```
Microfone → CapturadorAudio → BufferCircular → ProcessadorVAD
                                              ↓
                                    (segmentos de voz)
                                              ↓
                                    NormalizadorAudio
                                              ↓
                                    MotorWhisper (inferência)
                                              ↓
                                    MotorDiarizacao (speaker ID)
                                              ↓
                                    FormatadorMarkdown
                                              ↓
                                    Arquivo .md + .json
```

## Thread Safety

- **UI Thread:** Apenas Qt Widgets
- **Audio Thread:** Captura em tempo real (alta prioridade)
- **Worker Thread:** Inferência Whisper (CPU/GPU intensivo)
- **I/O Thread:** Escrita de arquivos

**Comunicação:** Filas thread-safe com `std::mutex` e `std::condition_variable`.

## Padrões de Projeto

| Padrão | Uso |
|--------|-----|
| Observer | UI atualiza quando transcrição chega |
| Strategy | Backend GPU (CUDA/Vulkan/CPU) |
| Factory | Criação de modelos Whisper |
| Singleton | Configurações globais |
| Producer-Consumer | Buffer de áudio → Processamento |

## Estrutura de Diretórios

```
transcritor/
├── src/
│   ├── main.cpp                    ← Entry point
│   ├── backend/
│   │   ├── capturador_audio.cpp
│   │   ├── motor_whisper.cpp
│   │   ├── motor_diarizacao.cpp
│   │   └── gerenciador_modelos.cpp
│   ├── middleware/
│   │   ├── processador_vad.cpp
│   │   ├── normalizador_audio.cpp
│   │   ├── gerenciador_embeddings.cpp
│   │   └── thread_pool.cpp
│   ├── frontend/
│   │   ├── janela_principal.cpp
│   │   ├── painel_configuracoes.cpp
│   │   ├── preview_audio.cpp
│   │   └── lista_falantes.cpp
│   └── utils/
│       ├── formatador_markdown.cpp
│       └── logger.cpp
├── include/
│   ├── backend/
│   ├── middleware/
│   ├── frontend/
│   └── utils/
├── cmake/
│   └── FindWhisper.cmake
├── resources/
│   └── icons/
├── tests/
├── scripts/
│   └── build-fedora.sh
└── CMakeLists.txt
```

## Considerações Médicas

- **Precisão > Velocidade:** Erros de transcrição podem levar a erros médicos
- **Auditabilidade:** JSON sidecar permite rastreabilidade completa
- **Privacidade:** Tudo local, sem nuvem (LGPD compliance)
- **Backup:** Arquivos salvos imediatamente, sem cache volátil
