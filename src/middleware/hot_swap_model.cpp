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
