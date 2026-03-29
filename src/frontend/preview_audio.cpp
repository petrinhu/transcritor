#include "frontend/preview_audio.hpp"
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <cmath>
#include <algorithm>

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

PreviewAudio::~PreviewAudio() = default;

void PreviewAudio::atualizarFormaDeOnda(const std::vector<float>& dados) {
    if (dados.empty()) return;
    
    scene_->clear();
    int width = view_->width();
    int height = view_->height();
    scene_->setSceneRect(0, 0, width, height);

    float centerY = height / 2.0f;
    float step = static_cast<float>(dados.size()) / width;
    
    QPainterPath path;
    path.moveTo(0, centerY);

    // Desenha waveform simplificada por amostragem de picos
    for (int x = 0; x < width; ++x) {
        size_t index = static_cast<size_t>(x * step);
        if (index >= dados.size()) break;
        
        float amplitude = std::abs(dados[index]) * (height / 2.0f) * 0.8f;
        scene_->addLine(x, centerY - amplitude, x, centerY + amplitude, QPen(corOnda_, 1));
    }
}

void PreviewAudio::limpar() {
    scene_->clear();
}

void PreviewAudio::setCor(const QColor& cor) {
    corOnda_ = cor;
}
