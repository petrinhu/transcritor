#pragma once

#include <QString>
#include <mutex>
#include <memory>
#include <atomic>
#include "foundation/IMotorTranscricao.hpp"

/**
 * @class HotSwapModel
 * @brief Orquestrador para troca de engine STT em runtime (hot-swap).
 *
 * Camada: Middleware
 * Responsabilidade: trocar modelo/engine sem reiniciar a aplicação.
 * Depende apenas de IMotorTranscricao (DIP — não conhece adaptadores Backend).
 */
class HotSwapModel {
public:
    explicit HotSwapModel(std::shared_ptr<IMotorTranscricao> motor);
    ~HotSwapModel() = default;

    bool trocarModelo(const QString& caminhoModelo);

    [[nodiscard]] bool emTroca() const { return emTroca_; }

private:
    std::shared_ptr<IMotorTranscricao> motor_;
    std::mutex mutexTroca_;
    std::atomic<bool> emTroca_{false};
};

