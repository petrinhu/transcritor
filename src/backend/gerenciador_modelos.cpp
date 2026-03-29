#include "backend/gerenciador_modelos.hpp"
#include "backend/model_checksum.hpp"
#include <QDir>
#include <QStandardPaths>
#include <QDebug>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QFile>
#include <QUrl>
#include <algorithm>

/**
 * @file gerenciador_modelos.cpp
 * @brief Implementação do gerenciador de modelos com download real e validação
 */

struct GerenciadorModelos::Impl {
    QString diretorioModelos;
    std::vector<QString> modelosDisponiveis;
    QNetworkAccessManager* manager;
    QNetworkReply* reply = nullptr;
    QString modeloEmDownload;
    
    Impl() {
        diretorioModelos = QStandardPaths::writableLocation(
            QStandardPaths::AppConfigLocation
        ) + "/models";
        
        QDir().mkpath(diretorioModelos);
        
        modelosDisponiveis = {
            "tiny", "base", "small", "medium", "large-v3"
        };
        
        manager = new QNetworkAccessManager();
    }

    ~Impl() {
        if (reply) {
            reply->abort();
            reply->deleteLater();
        }
        delete manager;
    }
};

GerenciadorModelos::GerenciadorModelos(QObject* parent) 
    : QObject(parent)
    , pimpl_(std::make_unique<Impl>()) 
{
}

GerenciadorModelos::~GerenciadorModelos() = default;

std::vector<QString> GerenciadorModelos::listarModelosDisponiveis() {
    return {"tiny", "base", "small", "medium", "large-v3"};
}

bool GerenciadorModelos::modeloDisponivel(const QString& nomeModelo) const {
    QString caminho = caminhoModelo(nomeModelo);
    if (caminho.isEmpty() || !QFile::exists(caminho)) {
        return false;
    }

    // Valida o hash para garantir que o download foi correto e o arquivo não está corrompido
    QString hashEsperado = ModelChecksum::getHashEsperado(nomeModelo);
    if (hashEsperado.isEmpty()) {
        qWarning() << "GerenciadorModelos: Hash não encontrado para o modelo" << nomeModelo;
        return true; // Se não temos o hash, assumimos que está ok se o arquivo existe (ou mudamos esta lógica)
    }

    return ModelChecksum::validar(caminho, hashEsperado);
}

QString GerenciadorModelos::caminhoModelo(const QString& nomeModelo) const {
    // Retorna o caminho onde o modelo DEVERIA estar
    return pimpl_->diretorioModelos + "/ggml-" + nomeModelo + ".bin";
}

bool GerenciadorModelos::baixarModelo(const QString& nomeModelo) {
    if (std::find(pimpl_->modelosDisponiveis.begin(), pimpl_->modelosDisponiveis.end(), nomeModelo) == pimpl_->modelosDisponiveis.end()) {
        qWarning() << "GerenciadorModelos: Modelo inválido" << nomeModelo;
        return false;
    }

    if (pimpl_->reply) {
        qWarning() << "GerenciadorModelos: Já existe um download em progresso (" << pimpl_->modeloEmDownload << ")";
        return false;
    }

    if (modeloDisponivel(nomeModelo)) {
        qDebug() << "GerenciadorModelos: Modelo já existe e está íntegro:" << nomeModelo;
        emit downloadConcluido(nomeModelo);
        return true;
    }

    pimpl_->modeloEmDownload = nomeModelo;
    
    // URL do whisper.cpp no HuggingFace
    // tiny, base, small, medium costumam ter sufixo .en no repo original do whisper.cpp se forem apenas inglês,
    // mas aqui estamos usando os modelos multilinguagem (sem sufixo .en)
    QString urlStr = QString("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-%1.bin").arg(nomeModelo);
    QUrl url(urlStr);
    
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    
    pimpl_->reply = pimpl_->manager->get(request);
    
    connect(pimpl_->reply, &QNetworkReply::downloadProgress, this, [this, nomeModelo](qint64 received, qint64 total) {
        if (total > 0) {
            emit downloadProgresso(nomeModelo, static_cast<float>(received) / total);
        }
    });

    connect(pimpl_->reply, &QNetworkReply::finished, this, [this, nomeModelo]() {
        if (pimpl_->reply->error() != QNetworkReply::NoError) {
            QString erro = pimpl_->reply->errorString();
            qCritical() << "GerenciadorModelos: Erro no download:" << erro;
            emit downloadErro(nomeModelo, erro);
        } else {
            QString caminho = caminhoModelo(nomeModelo);
            QFile file(caminho);
            if (file.open(QIODevice::WriteOnly)) {
                file.write(pimpl_->reply->readAll());
                file.close();
                
                // Valida após download
                if (modeloDisponivel(nomeModelo)) {
                    qDebug() << "GerenciadorModelos: Download concluído e validado:" << nomeModelo;
                    emit downloadConcluido(nomeModelo);
                } else {
                    qCritical() << "GerenciadorModelos: Falha na validação do hash após download:" << nomeModelo;
                    file.remove();
                    emit downloadErro(nomeModelo, "Falha na validação do hash (checksum mismatch)");
                }
            } else {
                emit downloadErro(nomeModelo, "Falha ao salvar arquivo no disco");
            }
        }
        
        pimpl_->reply->deleteLater();
        pimpl_->reply = nullptr;
        pimpl_->modeloEmDownload.clear();
    });

    qDebug() << "GerenciadorModelos: Iniciando download de" << nomeModelo << "de" << urlStr;
    return true;
}

bool GerenciadorModelos::removerModelo(const QString& nomeModelo) {
    QString caminho = caminhoModelo(nomeModelo);
    if (QFile::exists(caminho)) {
        return QFile::remove(caminho);
    }
    return false;
}
