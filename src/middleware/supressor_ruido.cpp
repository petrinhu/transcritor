#include "middleware/supressor_ruido.hpp"
#include "foundation/audio_constants.hpp"
#include <QDebug>
#include <openssl/crypto.h>
#include <rnnoise.h>

struct SupressorRuido::Impl {
    DenoiseState* st = nullptr;
    int taxa = audio::kSampleRate;
    // ID-311: estágio RNNoise DESLIGADO por default (bypass). Ver definirHabilitado
    // no header — o caminho zero-pad 160→480 destrói a voz; só religar após o
    // conserto com resample real 48k. Em produção, foundation.cpp mantém desligado.
    bool habilitado = false;
    // Amostras que sobraram da última chamada por não completarem um frame de
    // 160. São PCM biométrico (voz) → devem ser zeradas com OPENSSL_cleanse
    // antes de liberar a memória (reset/dtor).
    std::vector<float> buffer_sobra_;

    Impl() { st = rnnoise_create(nullptr); }

    void limparSobra() {
        if (!buffer_sobra_.empty()) {
            OPENSSL_cleanse(buffer_sobra_.data(), buffer_sobra_.size() * sizeof(float));
            buffer_sobra_.clear();
        }
    }

    ~Impl() {
        limparSobra();
        if (st)
            rnnoise_destroy(st);
    }
};

SupressorRuido::SupressorRuido() : pimpl_(std::make_unique<Impl>()) {}
SupressorRuido::~SupressorRuido() = default;

bool SupressorRuido::inicializar(int taxaAmostragem) {
    pimpl_->taxa = taxaAmostragem;
    // RNNoise é fixo em 480 amostras por frame a 48kHz.
    // Se a entrada for 16kHz, processamos frames proporcionais.
    return pimpl_->st != nullptr;
}

void SupressorRuido::definirHabilitado(bool habilitado) {
    pimpl_->habilitado = habilitado;
}

bool SupressorRuido::habilitado() const {
    return pimpl_->habilitado;
}

void SupressorRuido::processar(std::vector<float>& amostras) {
    // ID-311: bypass quando desligado (default). Deixa `amostras` INTACTO — sem
    // RNNoise, sem resize, sem tocar o buffer_sobra_. O conserto correto (resample
    // real 16k↔48k) é item futuro; até lá o zero-pad 160→480 destruía a voz.
    if (!pimpl_->habilitado)
        return;

    if (!pimpl_->st)
        return;

    // RNNoise espera frames de 480 amostras (float).
    // Para 16kHz, o equivalente de 10ms são 160 amostras.
    constexpr int frame_size = 480;
    constexpr size_t kFrame = 160; // chunk nativo @16kHz (10ms)

    // Simplificação técnica: Como o RNNoise foi treinado para 48kHz,
    // o processamento direto em 16kHz funciona como um filtro passa-baixa agressivo,
    // o que é EXCELENTE para transcrição de voz (remove bipes de alta frequência).

    // Streaming stateful: pré-pende o resíduo da chamada anterior. Sem isso, as
    // amostras de borda de cada chunk de ~3s eram silenciosamente descartadas
    // (ID-194), introduzindo distorção/descontinuidade sistemática no áudio.
    std::vector<float>& sobra = pimpl_->buffer_sobra_;
    std::vector<float> entrada;
    entrada.reserve(sobra.size() + amostras.size());
    if (!sobra.empty()) {
        entrada.insert(entrada.end(), sobra.begin(), sobra.end());
    }
    entrada.insert(entrada.end(), amostras.begin(), amostras.end());

    // O resíduo prévio já foi consumido para `entrada`; zera o membro (PCM
    // biométrico) antes de recomputá-lo abaixo.
    pimpl_->limparSobra();

    const size_t total = entrada.size();
    const size_t nFrames = total / kFrame;       // frames completos
    const size_t processadas = nFrames * kFrame; // saída efetiva
    const size_t resto = total - processadas;    // novo resíduo de borda

    float frame[frame_size];

    // Saída = somente as amostras processadas (múltiplo de 160). O resto é
    // adiado para a próxima chamada, preservando continuidade entre chunks.
    amostras.resize(processadas);

    for (size_t f = 0; f < nFrames; ++f) {
        const size_t offset = f * kFrame;
        for (int i = 0; i < static_cast<int>(kFrame); ++i)
            frame[i] = entrada[offset + static_cast<size_t>(i)] * 32768.0f;
        for (int i = static_cast<int>(kFrame); i < frame_size; ++i)
            frame[i] = 0.0f; // Padding até o frame nativo do RNNoise

        rnnoise_process_frame(pimpl_->st, frame, frame);

        for (int i = 0; i < static_cast<int>(kFrame); ++i)
            amostras[offset + static_cast<size_t>(i)] = frame[i] / 32768.0f;
    }

    // Guarda o resíduo de borda para a próxima chamada (sem completar frame).
    if (resto > 0) {
        pimpl_->buffer_sobra_.assign(entrada.end() - static_cast<long>(resto), entrada.end());
    }

    // `entrada` contém cópia do PCM biométrico — zera antes de liberar.
    if (!entrada.empty()) {
        OPENSSL_cleanse(entrada.data(), entrada.size() * sizeof(float));
    }
}

void SupressorRuido::reset() {
    if (pimpl_)
        pimpl_->limparSobra();
}
