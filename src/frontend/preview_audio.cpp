#include "frontend/preview_audio.hpp"
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPainter>
#include <QPen>

PreviewAudio::PreviewAudio(QWidget* parent)
    : QWidget(parent)
    , scene_(new QGraphicsScene(this))
    , view_(new QGraphicsView(scene_, this))
    , corOnda_(Qt::cyan) {
    
    view_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setBackgroundRole(QPalette::Dark);
    
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);
    
    scene_->setSceneRect(0, -100, 800, 200);
}

PreviewAudio::~PreviewAudio() = default;

void PreviewAudio::atualizarFormaDeOnda(const std::vector<float>& dados) {
    dados_ = dados;
    scene_->clear();
    
    if (dados.empty()) return;
    
    // TODO: Implementar desenho real da waveform
    // Por agora só desenha uma linha reta como placeholder
    auto* linha = scene_->addLine(0, 0, 800, 0, QPen(corOnda_, 2));
    (void)linha;
}

void PreviewAudio::limpar() {
    dados_.clear();
    scene_->clear();
}

void PreviewAudio::setCor(const QColor& cor) {
    corOnda_ = cor;
}
