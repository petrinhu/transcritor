#ifndef PREVIEW_AUDIO_HPP
#define PREVIEW_AUDIO_HPP

#include <QWidget>
#include <QGraphicsScene>
#include <QVBoxLayout>
#include <vector>

/**
 * @class PreviewAudio
 * @brief Exibição de waveform de áudio em tempo real
 * 
 * Camada: Frontend
 * Responsabilidade: QGraphicsView com onda de áudio
 */
class PreviewAudio : public QWidget {
    Q_OBJECT

public:
    explicit PreviewAudio(QWidget* parent = nullptr);
    ~PreviewAudio() override;

    void atualizarFormaDeOnda(const std::vector<float>& dados);
    void limpar();
    void setCor(const QColor& cor);

private:
    void desenharFormaDeOnda();

    QGraphicsScene* scene_ = nullptr;
    QGraphicsView* view_ = nullptr;
    std::vector<float> dados_;
    QColor corOnda_;
};

#endif // PREVIEW_AUDIO_HPP
