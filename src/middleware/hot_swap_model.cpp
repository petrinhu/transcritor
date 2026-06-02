#include "middleware/hot_swap_model.hpp"
#include <QDebug>
#include <exception>

HotSwapModel::HotSwapModel(std::shared_ptr<IMotorTranscricao> motor)
    : motor_(std::move(motor))
{
}

bool HotSwapModel::trocarModelo(const QString& caminhoModelo) {
    if (!motor_) return false;

    qDebug() << "HotSwapModel: Iniciando troca de modelo para" << caminhoModelo;

    std::lock_guard<std::mutex> lock(mutexTroca_);

    // RAII: garante emTroca_=false mesmo se carregarModelo() lançar (stack unwinding).
    // Sem isso, uma exceção deixaria o flag travado em true, bloqueando trocas futuras.
    struct EmTrocaGuard {
        std::atomic<bool>& f;
        explicit EmTrocaGuard(std::atomic<bool>& flag) : f(flag) { f.store(true); }
        ~EmTrocaGuard() { f.store(false); }
    } guard(emTroca_);

    bool sucesso = false;
    try {
        // A troca é feita diretamente no motor, que já descarrega o anterior.
        sucesso = motor_->carregarModelo(caminhoModelo);
    } catch (const std::exception& e) {
        qCritical() << "HotSwapModel: exceção ao carregar modelo:" << e.what();
        return false;  // EmTrocaGuard reseta emTroca_ no unwinding deste return
    } catch (...) {
        qCritical() << "HotSwapModel: exceção desconhecida ao carregar modelo!";
        return false;
    }

    if (sucesso) {
        qDebug() << "HotSwapModel: Modelo trocado com sucesso para" << caminhoModelo;
    } else {
        qCritical() << "HotSwapModel: Falha na troca do modelo!";
    }

    return sucesso;
}

bool HotSwapModel::trocarEngine(const QString& nomeEngine,
                                IEngineFactory& factory,
                                const QString& caminhoModelo) {
    qDebug() << "HotSwapModel: Iniciando troca de ENGINE para" << nomeEngine;

    // drain: serializa contra trocarModelo()/trocarEngine() concorrentes — ambos
    // mutam motor_ sob o MESMO mutexTroca_ (invariante: nunca dois swaps em paralelo).
    std::lock_guard<std::mutex> lock(mutexTroca_);

    // RAII: emTroca_ volta a false no retorno normal E em exceção (stack unwinding).
    // Sem isso, uma exceção da factory ou do carregarModelo deixaria o flag travado.
    struct EmTrocaGuard {
        std::atomic<bool>& f;
        explicit EmTrocaGuard(std::atomic<bool>& flag) : f(flag) { f.store(true); }
        ~EmTrocaGuard() { f.store(false); }
    } guard(emTroca_);

    std::shared_ptr<IMotorTranscricao> motorNovo;
    try {
        // swap: cria o novo engine. unique_ptr → shared_ptr (motor_ é shared).
        motorNovo = factory.criar(nomeEngine);
    } catch (const std::exception& e) {
        qCritical() << "HotSwapModel: exceção ao criar engine" << nomeEngine << ":" << e.what();
        return false;  // motor_ original intacto; guard reseta emTroca_ no unwinding
    } catch (...) {
        qCritical() << "HotSwapModel: exceção desconhecida ao criar engine" << nomeEngine;
        return false;
    }

    if (!motorNovo) {
        // Factory não conhece a chave (ou falhou) → reverte: motor_ original segue ativo.
        qCritical() << "HotSwapModel: factory retornou nullptr para engine" << nomeEngine
                    << "— mantendo engine atual";
        return false;
    }

    // Carrega o modelo no NOVO motor antes do swap. Se falhar, abortamos sem tocar
    // motor_ — o usuário continua com o engine antigo funcional (fail-safe).
    if (!caminhoModelo.isEmpty()) {
        bool carregou = false;
        try {
            carregou = motorNovo->carregarModelo(caminhoModelo);
        } catch (const std::exception& e) {
            qCritical() << "HotSwapModel: exceção ao carregar modelo no novo engine:" << e.what();
            return false;
        } catch (...) {
            qCritical() << "HotSwapModel: exceção desconhecida ao carregar modelo no novo engine";
            return false;
        }
        if (!carregou) {
            qCritical() << "HotSwapModel: novo engine" << nomeEngine
                        << "falhou ao carregar modelo — mantendo engine atual";
            return false;  // motorNovo é descartado aqui; motor_ preservado
        }
    }

    // resume: swap atômico do ponteiro sob o lock. O motor antigo é destruído ao
    // fim deste escopo (refcount do shared_ptr cai a zero quando motor_ é reatribuído).
    motor_ = std::move(motorNovo);
    qDebug() << "HotSwapModel: engine trocado com sucesso para" << nomeEngine;
    return true;
}
