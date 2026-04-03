#ifndef PREVIEW_AUDIO_HPP
#define PREVIEW_AUDIO_HPP

#include <QWidget>
#include <QGraphicsScene>
#include <vector>
#include <QColor>
#include <limits> 

// FFTW library for FFT calculation
#include <complex>   
#include <fftw3.h>   

class QGraphicsView;

/**
 * @class PreviewAudio
 * @brief Exibição de áudio em tempo real (waveform e espectrograma)
 */
class PreviewAudio : public QWidget {
    Q_OBJECT

public:
    explicit PreviewAudio(QWidget* parent = nullptr);
    ~PreviewAudio() override;

    void appendAudioData(const std::vector<int16_t>& dados);
    void atualizarFormaDeOnda(const std::vector<int16_t>& dados);
    void limpar();
    void setCor(const QColor& cor);

private:
    void renderWaveform();
    void renderSpectrogram();

    QGraphicsScene* scene_ = nullptr;
    QGraphicsView* view_ = nullptr;
    std::vector<int16_t> bufferAudio_; 
    QColor corOnda_;

    // FFTW variables
    fftw_plan plan_ = nullptr;
    fftw_complex* input_ = nullptr;
    fftw_complex* output_ = nullptr;
    int fft_size_ = 1024; 
};

#endif // PREVIEW_AUDIO_HPP
