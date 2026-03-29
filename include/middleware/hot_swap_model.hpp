#ifndef HOT_SWAP_MODEL_HPP
#define HOT_SWAP_MODEL_HPP

#include <QString>
#include <mutex>
#include <memory>
#include <atomic>
#include "backend/motor_whisper.hpp"

/**
 * @class HotSwapModel
 * @brief Orquestrador para troca de modelos Whisper em runtime.
 * 
 * Camada: Middleware
 * Responsabilidade: Gerenciar a troca de modelos (ex: tiny para large-v3)
 * de forma thread-safe, sem reiniciar a aplicação.
 */
class HotSwapModel {
public:
    explicit HotSwapModel(std::shared_ptr<MotorWhisper> motor);
    ~HotSwapModel() = default;

    /**
     * @brief Troca o modelo ativo
     * @param caminhoModelo Novo arquivo de modelo
     * @return true se sucesso
     */
    bool trocarModelo(const QString& caminhoModelo);

    /**
     * @brief Verifica se está em processo de troca
     */
    [[nodiscard]] bool emTroca() const { return emTroca_; }

private:
    std::shared_ptr<MotorWhisper> motor_;
    std::mutex mutexTroca_;
    std::atomic<bool> emTroca_{false};
};

#endif // HOT_SWAP_MODEL_HPP
