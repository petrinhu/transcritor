#include "backend/motor_whisper.hpp"
#include <QDebug>
#include <QFile>
#include <vector>
#include <string>
#include <algorithm>

// Headers do whisper.cpp
#include "whisper.h"

/**
 * @file motor_whisper.cpp
 * @brief Implementação do motor de transcrição Whisper via whisper.cpp
 * 
 * Camada: Backend
 * Responsabilidade: Wrapper C++ para inferência STT usando whisper.cpp
 */

// Estrutura interna (pimpl pattern)
struct MotorWhisper::Impl {
    struct whisper_context* ctx = nullptr;
    whisper_full_params params;
    std::vector<std::pair<int64_t, QString>> segmentos;
    QString backend = "CPU";

    Impl() {
        // Inicializa parâmetros padrão
        params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        
        // Configurações recomendadas para transcrição médica/geral
        params.print_progress   = false;
        params.print_special    = false;
        params.print_realtime   = false;
        params.print_timestamps = true;
        params.translate        = false;
        params.no_context       = true;  // Reduz alucinações em silêncio
        params.single_segment   = false;
        params.max_tokens       = 0;
        params.audio_ctx        = 0;
        
        // Detecção de GPU automática pelo whisper.cpp se compilado com suporte
#if defined(HAS_CUDA)
        backend = "NVIDIA CUDA";
#elif defined(HAS_VULKAN)
        backend = "Vulkan";
#endif
    }

    ~Impl() {
        if (ctx) {
            whisper_free(ctx);
        }
    }
};

MotorWhisper::MotorWhisper() : pimpl_(std::make_unique<Impl>()) {
}

MotorWhisper::~MotorWhisper() = default;

bool MotorWhisper::carregarModelo(const QString& caminhoModelo) {
    if (caminhoModelo.isEmpty() || !QFile::exists(caminhoModelo)) {
        qCritical() << "MotorWhisper: Caminho do modelo inválido ou inexistente:" << caminhoModelo;
        return false;
    }

    descarregarModelo();

    qDebug() << "MotorWhisper: Carregando modelo GGML de" << caminhoModelo;
    
    // Inicializa o contexto do whisper.cpp
    // O whisper.cpp gerencia internamente a GPU se as flags de compilação estiverem ativas
    pimpl_->ctx = whisper_init_from_file(caminhoModelo.toStdString().c_str());
    
    if (!pimpl_->ctx) {
        qCritical() << "MotorWhisper: Falha crítica ao carregar modelo GGML";
        return false;
    }

    qDebug() << "MotorWhisper: Modelo carregado com sucesso. Backend ativo:" << backendAtivo();
    return true;
}

void MotorWhisper::descarregarModelo() {
    if (pimpl_->ctx) {
        whisper_free(pimpl_->ctx);
        pimpl_->ctx = nullptr;
    }
    pimpl_->segmentos.clear();
}

bool MotorWhisper::modeloCarregado() const {
    std::optional<MotorWhisper::ResultadoTranscricao> MotorWhisper::transcrever(
        const std::vector<float>& amostras,
        const QString& idioma
    ) {
        if (!modeloCarregado()) {
            qWarning() << "MotorWhisper: Tentativa de transcrição sem modelo carregado";
            return std::nullopt;
        }

        if (amostras.empty()) {
            // Retornar um resultado com texto vazio e confiança máxima (1.0) para entrada vazia.
            return MotorWhisper::ResultadoTranscricao{"", 1.0f};
        }

        // Configura o idioma para esta inferência
        pimpl_->params.language = idioma.toStdString().c_str();

        // Executa a inferência
        if (whisper_full(pimpl_->ctx, pimpl_->params, amostras.data(), static_cast<int>(amostras.size())) != 0) {
            qCritical() << "MotorWhisper: Falha na inferência whisper_full";
            return std::nullopt;
        }

        pimpl_->segmentos.clear();
        QString textoCompleto;
        float somaProbabilidade = 0.0f;
        int totalSegmentosComTexto = 0;

        const int n_segmentos = whisper_full_n_segments(pimpl_->ctx);
        for (int i = 0; i < n_segmentos; ++i) {
            const char* texto = whisper_full_get_segment_text(pimpl_->ctx, i);
            // Nota: whisper_full_get_segment_probs() não está disponível na API atual do whisper.cpp.
            // Usaremos uma confiança placeholder de 0.9f para manter a estrutura.
            const float prob = 0.9f; 
            const int64_t t0 = whisper_full_get_segment_t0(pimpl_->ctx, i) * 10; // converte para ms

            QString segmentoStr = QString::fromUtf8(texto).trimmed();
            pimpl_->segmentos.emplace_back(t0, segmentoStr);

            if (!segmentoStr.isEmpty()) {
                if (!textoCompleto.isEmpty()) textoCompleto += " ";
                textoCompleto += segmentoStr;
                somaProbabilidade += prob;
                totalSegmentosComTexto++;
            }
        }

        // Calcula a confiança média se houver segmentos com texto, caso contrário, usa 1.0 (confiança máxima para texto vazio).
        float confiancaMedia = (totalSegmentosComTexto > 0) ? (somaProbabilidade / totalSegmentosComTexto) : 1.0f;

        return MotorWhisper::ResultadoTranscricao{textoCompleto, confiancaMedia};
    }
    // Por enquanto, a confiança média não pode ser calculada com a API atual.
    // Retorna apenas o texto. O ID 60 fica parcialmente implementado.

    return textoCompleto;
}

std::optional<QString> MotorWhisper::transcreverArquivo(
    const QString& caminhoArquivo,
    const QString& idioma
) {
    // Nota: A conversão de arquivo (WAV/MP3 -> float32 16kHz) será tratada 
    // pela camada de Middleware ou outro módulo do Backend (LeitorEscritorArquivos).
    // Aqui apenas chamamos a transcrição se os dados forem válidos.
    
    qDebug() << "MotorWhisper: Transcrever arquivo" << caminhoArquivo << "em implementação via Middleware";
    
    // Placeholder - na implementação final, o MotorWhisper não carrega arquivos diretamente
    // para manter o SRP. Ele transcreve buffers de memória.
    return std::nullopt; 
}

std::vector<std::pair<int64_t, QString>> MotorWhisper::obterSegmentos() const {
    return pimpl_->segmentos;
}

QString MotorWhisper::backendAtivo() const {
    // whisper.cpp não expõe uma string direta do backend de forma simples sem checar flags
    // Usamos a detecção feita no construtor do Impl
    return pimpl_->backend;
}

void MotorWhisper::definirPromptInicial(const QString& prompt) {
    if (prompt.isEmpty()) {
        pimpl_->params.initial_prompt = nullptr;
    } else {
        // whisper_full_params.initial_prompt deve persistir até a inferência.
        // Usamos uma variável membro ou estática para garantir persistência do ponteiro.
        static std::string prompt_buffer;
        prompt_buffer = prompt.toStdString();
        pimpl_->params.initial_prompt = prompt_buffer.c_str();
    }
    qDebug() << "MotorWhisper: Prompt inicial médico configurado.";
}
