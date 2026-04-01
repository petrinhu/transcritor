#include "frontend/preview_audio.hpp"
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <cmath>
#include <algorithm>
#include <vector>

// Incluir FFTW se disponível, ou uma implementação C++ leve
// Por enquanto, manteremos a forma de onda e adicionaremos o buffer.
// O cálculo FFT virá em seguida.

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

void PreviewAudio::appendAudioData(const std::vector<int16_t>& dados) {
    bufferAudio_.insert(bufferAudio_.end(), dados.begin(), dados.end());
    // Limitar o buffer para evitar uso excessivo de memória
    if (bufferAudio_.size() > 4096 * 2) { // Manter cerca de 8192 amostras (8192 * 2 bytes = ~16KB)
        bufferAudio_.erase(bufferAudio_.begin(), bufferAudio_.begin() + (bufferAudio_.size() - 4096));
    }
    renderWaveform(); // Renderiza a forma de onda com os dados atualizados
}

void PreviewAudio::limpar() {
    bufferAudio_.clear();
    scene_->clear();
}

void PreviewAudio::setCor(const QColor& cor) {
    corOnda_ = cor;
}

void PreviewAudio::renderWaveform() {
    if (bufferAudio_.empty()) {
        scene_->clear();
        return;
    }
    
    scene_->clear();
    int width = view_->width();
    int height = view_->height();
    scene_->setSceneRect(0, 0, width, height);

    float centerY = height / 2.0f;
    float scaleY = (height / 2.0f) * 0.8f; // Ajuste para não preencher totalmente a tela
    
    // Desenha waveform simplificada com amostragem de picos
    // O objetivo aqui é mostrar a forma de onda, não o espectrograma ainda.
    // Para o espectrograma, o processamento será diferente.
    float step = static_cast<float>(bufferAudio_.size()) / width;
    
    QPainterPath path;
    path.moveTo(0, centerY);

    for (int x = 0; x < width; ++x) {
        size_t index = static_cast<size_t>(x * step);
        if (index >= bufferAudio_.size()) break;
        
        // Normaliza int16_t para float entre -1.0 e 1.0
        float amplitude = static_cast<float>(bufferAudio_[index]) / std::numeric_limits<int16_t>::max();
        amplitude = std::abs(amplitude) * scaleY;
        
        // Adiciona os pontos da linha waveform
        path.lineTo(x, centerY - amplitude);
    }
    
    QPen pen(corOnda_, 1);
    pen.setCosmetic(true); // Garante que a espessura da linha não mude com o zoom
    scene_->addPath(path, pen);
}
