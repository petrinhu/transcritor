#pragma once

#include <QWidget>
#include <QGraphicsScene>
#include <vector>
#include <QColor>
#include <limits>

// FFT r2c via pocketfft (BSD-3) — ex-FFTW (GPL); A1/ADR-0006. (ID-44)
#include <complex>
#include <memory>
#include "utils/fft_real.hpp"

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

    // FFT do espectrograma (ID-44): pocketfft r2c em double.
    // Lazy-init (só quando o usuário entra no modo Espectrograma).
    std::unique_ptr<utils::FftReal<double>> fft_;
    std::vector<double>  input_;          // janela real (Hann) — fft_size_ amostras
    int fft_size_ = 1024;
};
