// ╔══════════════════════════════════════════════════════════════════════════╗
// ║ sherpa_smoke.cpp — smoke de integração do engine sherpa-onnx (R1.1)        ║
// ╠══════════════════════════════════════════════════════════════════════════╣
// ║ Prova reprodutível de que a lib sherpa-onnx CXX (com CUDA) está integrada  ║
// ║ ao build: COMPILA contra o header, LINKA contra as .so, e em RUNTIME       ║
// ║ carrega a cadeia de bibliotecas (libsherpa-onnx-cxx-api → -c-api →          ║
// ║ libonnxruntime) e monta um OfflineRecognizerConfig com provider="cuda".    ║
// ║                                                                             ║
// ║ NÃO faz inferência pesada (não baixa modelo de ~1.7 GB). Dois modos:        ║
// ║   • default   — valida link+load+config; tenta Create() SEM modelo, em que  ║
// ║                 handle nulo é o resultado ESPERADO (prova que a lib parseou ║
// ║                 o config sem crashar). Imprime "[SMOKE] OK" e sai 0.        ║
// ║   • SHERPA_SMOKE_WHISPER_DIR=<dir> — se a env apontar p/ um diretório com   ║
// ║                 large-v3-{encoder,decoder}.int8.onnx + tokens, cria o       ║
// ║                 recognizer DE VERDADE na GPU (exercita o dlopen do provider ║
// ║                 CUDA). Opcional — fora do ctest por default.                ║
// ╚══════════════════════════════════════════════════════════════════════════╝

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

#include "sherpa-onnx/c-api/cxx-api.h"

int main() {
    using namespace sherpa_onnx::cxx;

    // (1) Força carregar a cadeia de .so em runtime (libsherpa-onnx-c-api →
    //     libonnxruntime). Se o rpath/LD_LIBRARY_PATH estiver errado, falha aqui.
    const std::string version = GetVersionStr();
    std::cout << "[SMOKE] sherpa-onnx runtime version: " << version << "\n";

    // (2) Monta um OfflineRecognizerConfig com Whisper + provider="cuda".
    //     Caminhos só preenchidos de verdade no modo opcional (env).
    OfflineRecognizerConfig config;
    config.model_config.num_threads = 4;
    config.model_config.provider = "cuda"; // <<< CUDAExecutionProvider
    config.model_config.whisper.language = "pt";
    config.model_config.whisper.task = "transcribe";

    const char* whisper_dir = std::getenv("SHERPA_SMOKE_WHISPER_DIR");
    const bool do_real_create = (whisper_dir != nullptr && whisper_dir[0] != '\0');

    if (do_real_create) {
        const std::string dir = whisper_dir;
        config.model_config.whisper.encoder = dir + "/large-v3-encoder.int8.onnx";
        config.model_config.whisper.decoder = dir + "/large-v3-decoder.int8.onnx";
        config.model_config.tokens = dir + "/large-v3-tokens.txt";
        std::cout << "[SMOKE] modo GPU real: criando recognizer de " << dir << " (provider=cuda)\n";
    } else {
        std::cout << "[SMOKE] modo link-only: provider=\"" << config.model_config.provider
                  << "\" (sem modelo; handle nulo é esperado)\n";
    }

    // (3) Tenta criar o recognizer. A API é MoveOnly; sucesso = Get() != nullptr.
    OfflineRecognizer recognizer = OfflineRecognizer::Create(config);
    const bool created = (recognizer.Get() != nullptr);

    if (do_real_create) {
        if (!created) {
            std::cerr << "[SMOKE] FALHA: provider=cuda com modelo real não criou "
                         "o recognizer. Verifique modelos e libs CUDA (RUNTIME_GPU.md).\n";
            return 2;
        }
        std::cout << "[SMOKE] recognizer criado na GPU (provider=cuda) — OK\n";
    } else {
        // Sem modelo, a criação DEVE falhar (handle nulo). Se por acaso criar,
        // também não é erro — o que importa é a lib ter carregado e processado.
        std::cout << "[SMOKE] Create() retornou handle "
                  << (created ? "não-nulo" : "nulo (esperado sem modelo)") << "\n";
    }

    std::cout << "[SMOKE] OK\n";
    return 0;
}
