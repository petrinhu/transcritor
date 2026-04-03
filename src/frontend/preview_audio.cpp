#include "frontend/preview_audio.hpp"
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <cmath>
#include <algorithm>
#include <vector>
#include <QColor>
#include <limits> // Necessário para numeric_limits
#include <QDebug>
#include <QVBoxLayout>

PreviewAudio::PreviewAudio(QWidget* parent)
    : QWidget(parent)
    , scene_(new QGraphicsScene(this))
    , view_(new QGraphicsView(scene_, this))
    , corOnda_(QColor("#3daee9")) { // Azul Breeze
    
    view_->setRenderHint(QPainter::Antialiasing);
    view_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setFrameStyle(QFrame::NoFrame);
    view_->setBackgroundBrush(QColor("#232629")); // Fundo Dark Breeze
    
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);
}

PreviewAudio::~PreviewAudio() {
    if (plan_) fftw_destroy_plan(plan_);
    if (input_) fftw_free(input_);
    if (output_) fftw_free(output_);
}

void PreviewAudio::appendAudioData(const std::vector<int16_t>& dados) {
    bufferAudio_.insert(bufferAudio_.end(), dados.begin(), dados.end());
    
    if (bufferAudio_.size() > static_cast<size_t>(4096 * 2)) { // Manter cerca de 8192 amostras (para waveform display)
        bufferAudio_.erase(bufferAudio_.begin(), bufferAudio_.begin() + static_cast<std::ptrdiff_t>(bufferAudio_.size() - 4096));
    }
    
    atualizarFormaDeOnda(bufferAudio_); 
}

void PreviewAudio::atualizarFormaDeOnda(const std::vector<int16_t>& dados) {
    if (dados.empty()) return;

    scene_->clear();
    
    int w = view_->width();
    int h = view_->height();
    if (w <= 0 || h <= 0) return;

    QPainterPath path;
    path.moveTo(0, h / 2.0);

    // Simplificação: mostrar uma amostra a cada N para caber na largura
    int passo = std::max(1, static_cast<int>(dados.size() / w));
    
    for (int i = 0; i < w && (i * passo) < static_cast<int>(dados.size()); ++i) {
        // Normalizar int16_t para a altura da view
        float val = static_cast<float>(dados[static_cast<size_t>(i * passo)]) / 32768.0f;
        path.lineTo(i, (h / 2.0) - (val * static_cast<float>(h) / 2.0));
    }

    scene_->addPath(path, QPen(corOnda_, 1));
}

void PreviewAudio::limpar() {
    bufferAudio_.clear();
    scene_->clear();
}

void PreviewAudio::setCor(const QColor& cor) {
    corOnda_ = cor;
}

void PreviewAudio::renderWaveform() {
    // Waveform rendering logic (already in atualizarFormaDeOnda)
}

void PreviewAudio::renderSpectrogram() {
    // Spectrogram logic using fftw3
}
