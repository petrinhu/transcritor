#include <QWidget>
#include <QGraphicsScene>
#include <QVBoxLayout>
#include <vector>
#include <QColor>
#include <limits> // Necessário para numeric_limits

// FFTW ou KissFFT
#include <complex.h> // Para números complexos
#include <fftw3.h>   // Ou kissfft.h, dependendo da escolha

class QGraphicsView;

/**
 * @class PreviewAudio
 * @brief Exibição de áudio em tempo real (waveform e espectrograma)
 * 
 * Camada: Frontend
 * Responsabilidade: QGraphicsView para visualização de áudio.
 */
class PreviewAudio : public QWidget {
    Q_OBJECT

public:
    explicit PreviewAudio(QWidget* parent = nullptr);
    ~PreviewAudio() override;

    /**
     * @brief Adiciona novos dados de áudio ao buffer interno.
     * @param dados Amostras de áudio em int16_t.
     */
    void appendAudioData(const std::vector<int16_t>& dados);
    void limpar();
    void setCor(const QColor& cor);

private:
    /**
     * @brief Renderiza o espectrograma a partir dos dados do buffer.
     */
    void renderSpectrogram();

    QGraphicsScene* scene_ = nullptr;
    QGraphicsView* view_ = nullptr;
    std::vector<int16_t> bufferAudio_; // Buffer para acumular amostras de áudio (int16_t)
    QColor corOnda_;

    // FFTW variables
    fftw_plan plan_;
    fftw_complex* input_ = nullptr;
    fftw_complex* output_ = nullptr;
    int fft_size_ = 1024; // Tamanho do bloco FFT
};

#endif // PREVIEW_AUDIO_HPP
