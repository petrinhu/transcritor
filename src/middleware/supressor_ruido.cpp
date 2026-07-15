#include "middleware/supressor_ruido.hpp"
#include "foundation/audio_constants.hpp"
#include <QDebug>
#include <cmath>
#include <openssl/crypto.h>

extern "C" {
#include <rnnoise-nu.h>
}

struct SupressorRuido::Impl {
    DenoiseState* st = nullptr;
    int taxa = audio::kSampleRate;
    // ID-372: estágio rnnoise-nu DESLIGADO por default (bypass). A troca de
    // biblioteca (rnnoise vanilla → rnnoise-nu, ver definirHabilitado no
    // header) elimina a causa-raiz medida no ID-311 (zero-pad 160→480
    // destruía a voz), mas religar em produção é decisão da thread principal
    // após medição com áudio real. foundation.cpp mantém desligado até lá.
    bool habilitado = false;
    // Amostras que sobraram da última chamada por não completarem um frame de
    // 480 (kFrame nativo da rnnoise-nu a 16kHz, sem zero-pad). São PCM
    // biométrico (voz) → devem ser zeradas com OPENSSL_cleanse antes de
    // liberar a memória (reset/dtor).
    std::vector<float> buffer_sobra_;
    // Pico de amplitude absoluto observado desde o início da sessão (ID-372:
    // normalização pós-denoise a 75% do fundo-de-escala). Cresce
    // monotonicamente durante a sessão inteira (não por bloco) — reset()
    // zera junto com o resíduo de streaming. Começa em 0.0 (não 1.0): a
    // atualização só substitui quando `picoAmostra > pico_sessao_`, então um
    // valor inicial de 1.0 nunca seria superado por um sinal real (tipicamente
    // < 1.0) e a normalização ficaria permanentemente neutra. Com 0.0, o
    // primeiro frame real define o pico; calcularGanhoNormalizacao(pico<=0)
    // retorna ganho neutro (1.0), então é seguro antes de qualquer amostra.
    float pico_sessao_ = 0.0f;

    Impl() {
        auto* model = rnnoise_get_model("orig");
        if (!model) {
            qWarning() << "SupressorRuido: modelo rnnoise-nu \"orig\" não encontrado; "
                          "caindo para o default embutido de rnnoise_create(nullptr).";
        }
        st = rnnoise_create(model);
        if (st) {
            rnnoise_set_param(st, RNNOISE_PARAM_SAMPLE_RATE, static_cast<float>(taxa));
            rnnoise_set_param(st, RNNOISE_PARAM_MAX_ATTENUATION, 10.0f);
        }
    }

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
    // ID-372: rnnoise-nu é reconfigurável em sample rate (ao contrário da
    // rnnoise vanilla, fixa em 48kHz). Reaplica o parâmetro caso a taxa mude
    // após a construção do Impl (que já configurou o default de audio::kSampleRate).
    if (pimpl_->st) {
        rnnoise_set_param(pimpl_->st, RNNOISE_PARAM_SAMPLE_RATE,
                          static_cast<float>(taxaAmostragem));
    }
    return pimpl_->st != nullptr;
}

void SupressorRuido::definirHabilitado(bool habilitado) {
    pimpl_->habilitado = habilitado;
}

bool SupressorRuido::habilitado() const {
    return pimpl_->habilitado;
}

float SupressorRuido::calcularGanhoNormalizacao(float pico) {
    constexpr float kAlvo = 0.75f;
    constexpr float kGanhoMinimo = 1.0f;  // nunca atenua
    constexpr float kGanhoMaximo = 32.0f; // amplificação máxima (paridade dsnote)

    if (pico <= 0.0f)
        return kGanhoMinimo; // silêncio total: nada a normalizar, evita divisão por zero

    float ganho = kAlvo / pico;
    if (ganho > kGanhoMaximo)
        ganho = kGanhoMaximo;
    if (ganho < kGanhoMinimo)
        ganho = kGanhoMinimo;

    // Nunca clipar: se o ganho escolhido ainda estourar o fundo-de-escala
    // [-1,1), recalcula para o máximo que não clipa.
    if (pico * ganho > 1.0f)
        ganho = 1.0f / pico;

    return ganho;
}

void SupressorRuido::processar(std::vector<float>& amostras) {
    // ID-311/ID-372: bypass quando desligado (default). Deixa `amostras`
    // INTACTO — sem rnnoise-nu, sem resize, sem tocar o buffer_sobra_.
    if (!pimpl_->habilitado)
        return;

    if (!pimpl_->st)
        return;

    // rnnoise-nu com RNNOISE_PARAM_SAMPLE_RATE=16000 (ver Impl/inicializar)
    // processa frames de 480 amostras CHEIAS a 16kHz (30ms), sem zero-pad —
    // ao contrário da rnnoise vanilla (fixa em 48kHz), que forçava enviar só
    // 160 de 480 amostras preenchidas com zero (ID-311: a FFT via 2/3 de
    // silêncio, classificava a voz como ruído e a suprimia ~400x).
    constexpr size_t kFrame = 480;

    // Streaming stateful: pré-pende o resíduo da chamada anterior. Sem isso,
    // as amostras de borda de cada chunk de ~3s eram silenciosamente
    // descartadas (ID-194), introduzindo distorção/descontinuidade
    // sistemática no áudio.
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

    float frame[kFrame];

    // Saída = somente as amostras processadas (múltiplo de 480). O resto é
    // adiado para a próxima chamada, preservando continuidade entre chunks.
    amostras.resize(processadas);

    for (size_t f = 0; f < nFrames; ++f) {
        const size_t offset = f * kFrame;

        // rnnoise-nu espera amostras na faixa de 16 bits (não normalizada
        // [-1,1)); nosso pipeline é float [-1,1) → escala ×32768 antes e
        // ÷32768 depois (mesma convenção do denoiser do Speech Note/dsnote,
        // exemplo/dsnote-latest/src/denoiser.cpp).
        for (size_t i = 0; i < kFrame; ++i)
            frame[i] = entrada[offset + i] * 32768.0f;

        const float probFala = rnnoise_process_frame(pimpl_->st, frame, frame);

        // Hard-denoise (ID-372, paridade dsnote): abaixo de 10% de confiança
        // de fala, o frame é silenciado — o modelo está dizendo "isto é
        // ruído", não "voz fraca".
        const bool ehRuido = probFala < 0.1f;

        for (size_t i = 0; i < kFrame; ++i) {
            const float amostra = ehRuido ? 0.0f : (frame[i] / 32768.0f);
            amostras[offset + i] = amostra;

            const float picoAmostra = std::fabs(amostra);
            if (picoAmostra > pimpl_->pico_sessao_)
                pimpl_->pico_sessao_ = picoAmostra;
        }
    }

    // Normalização a 75% do pico da sessão (ID-372, paridade dsnote),
    // aplicada DEPOIS do hard-denoise sobre o bloco de saída inteiro.
    const float ganho = calcularGanhoNormalizacao(pimpl_->pico_sessao_);
    if (ganho != 1.0f) {
        for (float& amostra : amostras)
            amostra *= ganho;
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
    if (pimpl_) {
        pimpl_->limparSobra();
        pimpl_->pico_sessao_ = 0.0f;
    }
}
