#include "frontend/preview_audio.hpp"

#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QBrush>
#include <QVBoxLayout>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <vector>

#include "foundation/IAudioCaptura.hpp"

namespace {
// Quantas amostras manter para análise/desenho. ~256ms a 16kHz.
constexpr std::size_t kMaxAmostras = 4096;
// Período de coalescência de redesenho (CONTRACT: não sobrecarregar UI thread).
constexpr int kThrottleMs = 100;
}  // namespace

PreviewAudio::PreviewAudio(QWidget* parent)
    : QWidget(parent)
    , scene_(new QGraphicsScene(this))
    , view_(new QGraphicsView(scene_, this))
    , throttle_(new QTimer(this))
    , corOnda_(QColor("#3daee9")) {  // Azul Breeze
    view_->setRenderHint(QPainter::Antialiasing);
    view_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setFrameStyle(QFrame::NoFrame);
    view_->setBackgroundBrush(QColor("#232629"));  // Fundo Dark Breeze

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);

    // Throttle: appendAudioData só MARCA redesenho; o flush real roda no máximo
    // a cada 100ms, coalescendo rajadas de blocos PCM num único repaint.
    throttle_->setInterval(kThrottleMs);
    throttle_->setSingleShot(false);
    connect(throttle_, &QTimer::timeout, this, [this]() {
        if (!redesenhoPendente_) return;
        redesenhoPendente_ = false;
        if (modo_ == Modo::Espectrograma) {
            renderSpectrogram();
        } else {
            renderWaveform();
        }
    });
    throttle_->start();
}

PreviewAudio::~PreviewAudio() {
    if (plan_) fftw_destroy_plan(plan_);
    if (input_) fftw_free(input_);
    if (output_) fftw_free(output_);
}

void PreviewAudio::conectarCaptura(IAudioCaptura* captura) {
    if (!captura) return;
    connect(captura, &IAudioCaptura::amostrasProntas,
            this, &PreviewAudio::appendAudioData);
}

void PreviewAudio::appendAudioData(const std::vector<int16_t>& dados) {
    if (dados.empty()) return;

    bufferAudio_.insert(bufferAudio_.end(), dados.begin(), dados.end());
    if (bufferAudio_.size() > kMaxAmostras) {
        const auto excesso =
            static_cast<std::ptrdiff_t>(bufferAudio_.size() - kMaxAmostras);
        bufferAudio_.erase(bufferAudio_.begin(), bufferAudio_.begin() + excesso);
    }
    // Não redesenha aqui: marca pendente e deixa o throttle fazer o flush.
    redesenhoPendente_ = true;
}

void PreviewAudio::atualizarFormaDeOnda(const std::vector<int16_t>& dados) {
    if (&dados != &bufferAudio_) {
        bufferAudio_.assign(dados.begin(), dados.end());
    }
    renderWaveform();
}

void PreviewAudio::renderWaveform() {
    scene_->clear();
    if (bufferAudio_.empty()) return;

    const int w = view_->viewport()->width();
    const int h = view_->viewport()->height();
    if (w <= 0 || h <= 0) return;

    const auto n = bufferAudio_.size();
    const float meio = static_cast<float>(h) / 2.0f;

    // Uma barra por coluna de pixels: amplitude pico-a-pico (RMS) da janela.
    // Largura de barra >= 1px; cor pela intensidade (ID-61).
    const int colunas = std::min(w, static_cast<int>(n));
    if (colunas <= 0) return;
    const std::size_t janela = std::max<std::size_t>(1, n / static_cast<std::size_t>(colunas));

    for (int c = 0; c < colunas; ++c) {
        const std::size_t ini = static_cast<std::size_t>(c) * janela;
        const std::size_t fim = std::min(n, ini + janela);
        float somaQuad = 0.0f;
        float pico = 0.0f;
        for (std::size_t i = ini; i < fim; ++i) {
            const float v = static_cast<float>(bufferAudio_[i]) / 32768.0f;
            somaQuad += v * v;
            pico = std::max(pico, std::fabs(v));
        }
        const std::size_t cnt = std::max<std::size_t>(1, fim - ini);
        const float rms = std::sqrt(somaQuad / static_cast<float>(cnt));

        const float x = (static_cast<float>(c) / static_cast<float>(colunas)) * static_cast<float>(w);
        const float altura = pico * meio;  // pico-a-pico simétrico no eixo central
        const QColor cor = corPorIntensidade(std::min(1.0f, rms * 2.0f));
        scene_->addLine(x, meio - altura, x, meio + altura, QPen(cor, 1.0));
    }
}

void PreviewAudio::inicializarFftw() {
    if (plan_) return;
    input_ = static_cast<double*>(fftw_malloc(sizeof(double) * static_cast<std::size_t>(fft_size_)));
    output_ = static_cast<fftw_complex*>(
        fftw_malloc(sizeof(fftw_complex) * static_cast<std::size_t>(fft_size_ / 2 + 1)));
    if (!input_ || !output_) return;
    // r2c: entrada real (PCM) -> saída half-complex (fft_size/2 + 1 bins).
    plan_ = fftw_plan_dft_r2c_1d(fft_size_, input_, output_, FFTW_ESTIMATE);
}

void PreviewAudio::renderSpectrogram() {
    scene_->clear();
    if (bufferAudio_.empty()) return;

    const int w = view_->viewport()->width();
    const int h = view_->viewport()->height();
    if (w <= 0 || h <= 0) return;

    inicializarFftw();
    if (!plan_ || !input_ || !output_) {
        // FFTW indisponível por algum motivo: degrada para waveform (sem crash).
        renderWaveform();
        return;
    }

    // Janela de Hann sobre as últimas fft_size_ amostras (zero-pad se faltarem).
    const auto n = bufferAudio_.size();
    const auto base = (n >= static_cast<std::size_t>(fft_size_))
                          ? n - static_cast<std::size_t>(fft_size_)
                          : 0u;
    for (int i = 0; i < fft_size_; ++i) {
        const std::size_t idx = base + static_cast<std::size_t>(i);
        const double amostra = (idx < n) ? static_cast<double>(bufferAudio_[idx]) / 32768.0 : 0.0;
        const double hann = 0.5 * (1.0 - std::cos(2.0 * M_PI * i / (fft_size_ - 1)));
        input_[i] = amostra * hann;
    }

    fftw_execute(plan_);

    const int bins = fft_size_ / 2 + 1;
    const float largura = static_cast<float>(w) / static_cast<float>(bins);

    // Normaliza magnitude em escala log (dB-like) para caber na altura.
    for (int b = 0; b < bins; ++b) {
        const double re = output_[b][0];
        const double im = output_[b][1];
        const double mag = std::sqrt(re * re + im * im) / fft_size_;
        // log para comprimir faixa dinâmica; clamp em [0..1].
        const float magNorm = static_cast<float>(
            std::clamp(std::log10(1.0 + mag * 9.0), 0.0, 1.0));

        const float x = static_cast<float>(b) * largura;
        const float altura = magNorm * static_cast<float>(h);
        const QColor cor = corPorIntensidade(magNorm);
        scene_->addRect(QRectF(x, static_cast<float>(h) - altura,
                               std::max(1.0f, largura - 1.0f), altura),
                        QPen(Qt::NoPen), QBrush(cor));
    }
}

QColor PreviewAudio::corPorIntensidade(float amplitudeNorm) {
    const float a = std::clamp(amplitudeNorm, 0.0f, 1.0f);
    // verde (0.0) -> amarelo (0.5) -> vermelho (1.0)
    if (a < 0.5f) {
        const int r = static_cast<int>((a / 0.5f) * 255.0f);
        return QColor(r, 200, 60);
    }
    const int g = static_cast<int>((1.0f - (a - 0.5f) / 0.5f) * 200.0f);
    return QColor(255, g, 40);
}

void PreviewAudio::setModo(Modo modo) {
    if (modo_ == modo) return;
    modo_ = modo;
    redesenhoPendente_ = true;
}

void PreviewAudio::limpar() {
    bufferAudio_.clear();
    redesenhoPendente_ = false;
    scene_->clear();
}

void PreviewAudio::setCor(const QColor& cor) {
    corOnda_ = cor;
    redesenhoPendente_ = true;
}
