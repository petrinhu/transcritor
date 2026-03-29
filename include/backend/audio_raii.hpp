#ifndef AUDIO_RAII_HPP
#define AUDIO_RAII_HPP

#include <QAudioSource>
#include <QIODevice>
#include <memory>

/**
 * @class AudioRAII
 * @brief Gestão de recursos de hardware de áudio usando RAII.
 * 
 * Garante que a fonte de áudio seja interrompida e liberada corretamente
 * ao sair do escopo, prevenindo que o microfone continue ativo em caso de erro.
 */
class AudioRAII {
public:
    explicit AudioRAII(QAudioSource* fonte) : fonte_(fonte) {
        if (fonte_) {
            dispositivo_ = fonte_->start();
        }
    }

    ~AudioRAII() {
        if (fonte_) {
            fonte_->stop();
        }
    }

    // Non-copyable
    AudioRAII(const AudioRAII&) = delete;
    AudioRAII& operator=(const AudioRAII&) = delete;

    // Moveable
    AudioRAII(AudioRAII&& other) noexcept : fonte_(other.fonte_), dispositivo_(other.dispositivo_) {
        other.fonte_ = nullptr;
        other.dispositivo_ = nullptr;
    }

    AudioRAII& operator=(AudioRAII&& other) noexcept {
        if (this != &other) {
            if (fonte_) {
                fonte_->stop();
            }
            fonte_ = other.fonte_;
            dispositivo_ = other.dispositivo_;
            other.fonte_ = nullptr;
            other.dispositivo_ = nullptr;
        }
        return *this;
    }

    [[nodiscard]] QIODevice* dispositivo() const { return dispositivo_; }
    [[nodiscard]] bool valido() const { return dispositivo_ != nullptr; }

private:
    QAudioSource* fonte_ = nullptr;
    QIODevice* dispositivo_ = nullptr;
};

#endif // AUDIO_RAII_HPP
