#include "backend/gerenciador_modelos.hpp"
#include <QDir>
#include <QStandardPaths>
#include <QDebug>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QThread>
#include <algorithm>

/**
 * @file gerenciador_modelos.cpp
 * @brief Implementação do gerenciador de modelos
 * 
 * Camada: Backend
 * Responsabilidade: Download e gestão de modelos Whisper
 */

struct GerenciadorModelos::Impl {
    QString diretorioModelos;
    std::vector<QString> modelosDisponiveis;
    
    Impl() {
        // Diretório padrão: ~/.config/voice-medical-transcriber/models/
        diretorioModelos = QStandardPaths::writableLocation(
            QStandardPaths::AppConfigLocation
        ) + "/models";
        
        QDir().mkpath(diretorioModelos);
        
        modelosDisponiveis = {
            "tiny", "base", "small", "medium", "large-v3"
        };
    }
};

GerenciadorModelos::GerenciadorModelos() 
    : pimpl_(std::make_unique<Impl>()) 
{
}

GerenciadorModelos::~GerenciadorModelos() = default;

std::vector<QString> GerenciadorModelos::listarModelosDisponiveis() {
    return {"tiny", "base", "small", "medium", "large-v3"};
}

bool GerenciadorModelos::modeloDisponivel(const QString& nomeModelo) const {
    QString caminho = pimpl_->diretorioModelos + "/ggml-" + nomeModelo + ".bin";
    return QFile::exists(caminho);
}

QString GerenciadorModelos::caminhoModelo(const QString& nomeModelo) const {
    if (modeloDisponivel(nomeModelo)) {
        return pimpl_->diretorioModelos + "/ggml-" + nomeModelo + ".bin";
    }
    return QString();
}

bool GerenciadorModelos::baixarModelo(
    const QString& nomeModelo,
    std::function<void(float)> progresso
) {
    if (std::find(pimpl_->modelosDisponiveis.begin(), pimpl_->modelosDisponiveis.end(), nomeModelo) == pimpl_->modelosDisponiveis.end()) {
        qWarning() << "GerenciadorModelos: Modelo inválido" << nomeModelo;
        return false;
    }

    if (modeloDisponivel(nomeModelo)) {
        qDebug() << "GerenciadorModelos: Modelo já existe" << nomeModelo;
        if (progresso) progresso(1.0f);
        return true;
    }

    // TODO: Implementar download real da HuggingFace
    // URL: https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-{model}.bin
    
    qDebug() << "GerenciadorModelos: Download simulado de" << nomeModelo;
    
    // Simula progresso
    if (progresso) {
        for (int i = 0; i <= 100; i += 10) {
            progresso(i / 100.0f);
            QThread::msleep(50);  // Simula download
        }
    }
    
    return true;
}

bool GerenciadorModelos::removerModelo(const QString& nomeModelo) {
    QString caminho = caminhoModelo(nomeModelo);
    
    if (caminho.isEmpty()) {
        return false;
    }

    bool removido = QFile::remove(caminho);
    
    if (removido) {
        qDebug() << "GerenciadorModelos: Modelo removido" << nomeModelo;
    }
    
    return removido;
}
