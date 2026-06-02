#pragma once

#include <QString>
#include <mutex>
#include <memory>
#include <atomic>
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IEngineFactory.hpp"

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

    /**
     * @brief Troca o ENGINE de transcrição em runtime (ID-136), não só o modelo.
     *
     * Diferença de trocarModelo(): aqui o IMotorTranscricao inteiro é substituído
     * (ex.: Whisper → FasterWhisper → Vosk) via factory, e não apenas o arquivo de
     * modelo carregado no motor atual.
     *
     * Invariante protegido (mesmo de trocarModelo): "nunca há dois swaps simultâneos
     * sobre motor_ e emTroca_ jamais trava em true". Reusa mutexTroca_ + EmTrocaGuard.
     *
     * Protocolo drain → swap → resume:
     *  - drain: adquire mutexTroca_ (serializa contra trocarModelo/trocarEngine
     *    concorrentes) e seta emTroca_ = true;
     *  - swap : cria o novo motor via factory.criar(nomeEngine); se nullptr, NÃO
     *    substitui motor_ (reverte) e retorna false — o motor original segue ativo;
     *  - se caminhoModelo não vazio, carrega o modelo no novo motor antes do swap;
     *    falha de carregamento aborta sem tocar motor_ (fail-safe);
     *  - resume: motor_ = std::move(novo) (atomic sob lock); emTroca_ = false.
     *
     * @param nomeEngine    chave registrada na factory (ex.: "whisper", "vosk").
     * @param factory       fábrica de engines (IEngineFactory). Não-const: criar()
     *                      não é const na porta.
     * @param caminhoModelo opcional; se não vazio, carregado no novo motor.
     * @return true se o engine foi trocado; false se a factory falhou, o modelo não
     *         carregou ou houve exceção (motor_ original preservado em todos os casos).
     */
    bool trocarEngine(const QString& nomeEngine,
                      IEngineFactory& factory,
                      const QString& caminhoModelo = {});

    [[nodiscard]] bool emTroca() const { return emTroca_; }

private:
    std::shared_ptr<IMotorTranscricao> motor_;
    std::mutex mutexTroca_;
    std::atomic<bool> emTroca_{false};
};

