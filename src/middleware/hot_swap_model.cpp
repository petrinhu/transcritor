#include "middleware/hot_swap_model.hpp"
#include <QDebug>

HotSwapModel::HotSwapModel(std::shared_ptr<IMotorTranscricao> motor)
    : motor_(std::move(motor)) 
{
}

bool HotSwapModel::trocarModelo(const QString& caminhoModelo) {
    if (!motor_) return false;

    qDebug() << "HotSwapModel: Iniciando troca de modelo para" << caminhoModelo;
    
    std::lock_guard<std::mutex> lock(mutexTroca_);
    emTroca_ = true;

    // A troca é feita diretamente no motor, que já descarrega o anterior.
    bool sucesso = motor_->carregarModelo(caminhoModelo);

    emTroca_ = false;
    
    if (sucesso) {
        qDebug() << "HotSwapModel: Modelo trocado com sucesso para" << caminhoModelo;
    } else {
        qCritical() << "HotSwapModel: Falha na troca do modelo!";
    }

    return sucesso;
}
