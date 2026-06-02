#pragma once

#include <QWidget>
#include <QGraphicsScene>
#include <vector>
#include <QColor>
#include <limits>

// FFTW library for FFT calculation (ID-44)
#include <complex>
#include <fftw3.h>

class QGraphicsView;
class QTimer;
class IAudioCaptura;

/**
 * @class PreviewAudio
 * @brief Exibição de áudio em tempo real — waveform (ID-61) e espectrograma FFT (ID-44).
 *
 * Camada: Frontend (adaptador de UI). Consome o sinal
 * IAudioCaptura::amostrasProntas (vector<int16_t> PCM 16-bit mono).
 *
 * Performance (CONTRACT — não bloquear thread principal):
 *  - appendAudioData NÃO redesenha por chamada. Acumula no buffer e marca
 *    redesenho pendente; um QTimer de 100ms faz o flush. Bursts de áudio
 *    (vários blocos por frame) coalescem num único repaint => evita long task
 *    na UI thread quando o backend emite a cada ~10-20ms.
 *
 * Cores por intensidade (ID-61): cada coluna é colorida pela amplitude RMS —
 * verde (baixo) -> amarelo (médio) -> vermelho (alto).
 */
class PreviewAudio : public QWidget {
    Q_OBJECT

public:
    /// Modo de visualização.
    enum class Modo { Waveform, Espectrograma };

    explicit PreviewAudio(QWidget* parent = nullptr);
    ~PreviewAudio() override;

    /// Conecta o sinal amostrasProntas da porta de captura a este preview.
    /// Conveniência tipada (ID-44) — equivalente a connect(cap, &IAudioCaptura::amostrasProntas, ...).
    void conectarCaptura(IAudioCaptura* captura);

    void appendAudioData(const std::vector<int16_t>& dados);
    void atualizarFormaDeOnda(const std::vector<int16_t>& dados);
    void limpar();
    void setCor(const QColor& cor);
    void setModo(Modo modo);

    /// Getter observável para teste headless (tamanho do buffer acumulado).
    [[nodiscard]] std::size_t tamanhoBuffer() const { return bufferAudio_.size(); }
    [[nodiscard]] Modo modo() const { return modo_; }

private:
    void renderWaveform();
    void renderSpectrogram();
    void inicializarFftw();
    /// Cor da barra conforme a amplitude normalizada [0..1]: verde->amarelo->vermelho.
    [[nodiscard]] static QColor corPorIntensidade(float amplitudeNorm);

    QGraphicsScene* scene_ = nullptr;
    QGraphicsView* view_ = nullptr;
    QTimer* throttle_ = nullptr;          // flush de redesenho a cada 100ms (ID-44)
    std::vector<int16_t> bufferAudio_;
    QColor corOnda_;
    Modo modo_ = Modo::Waveform;
    bool redesenhoPendente_ = false;

    // FFTW variables (ID-44)
    fftw_plan plan_ = nullptr;
    double* input_ = nullptr;             // real -> half-complex (r2c)
    fftw_complex* output_ = nullptr;
    int fft_size_ = 1024;
};

