#pragma once

#include <QObject>
#include <QString>
#include <expected>
#include "foundation/erros_modelo.hpp"

/**
 * @brief Port: download de modelos com feedback de progresso (ID-155).
 *
 * Camada: Foundation (porta consumida pelo Frontend — páginas do SetupWizard —
 * e implementada pelo Backend GerenciadorModelos).
 *
 * É um QObject abstrato porque o contrato inclui SINAIS de progresso. O Qt proíbe
 * herança múltipla de QObject, então a implementação concreta herda DESTA porta
 * (em vez de herdar QObject diretamente). ISP: expõe só o que a UI de download usa.
 */
class IDownloadModelos : public QObject {
    Q_OBJECT
public:
    explicit IDownloadModelos(QObject* parent = nullptr) : QObject(parent) {}
    // Destrutor out-of-line (definido no .cpp) = key function: emite a vtable e
    // ancora o moc desta porta QObject (senão link falha com header-only).
    ~IDownloadModelos() override;

    /// Inicia o download de um modelo conhecido. ID-118c: expected — distingue a
    /// causa de falha de INÍCIO (ModeloDesconhecido/JaEmAndamento). Falhas durante
    /// o download seguem via sinal downloadErro.
    [[nodiscard]] virtual std::expected<void, ErroModelo>
        baixarModelo(const QString& nomeModelo) = 0;

    /// Inicia download de URL customizada. ID-118c: expected (UrlInvalida/JaEmAndamento).
    [[nodiscard]] virtual std::expected<void, ErroModelo>
        baixarModeloDeUrl(const QString& nomeDestino, const QString& urlCustomizada) = 0;

signals:
    /// Progresso do download (percentual 0.0 a 1.0).
    void downloadProgresso(const QString& nomeModelo, float percentual);
    /// Download finalizado com sucesso.
    void downloadConcluido(const QString& nomeModelo);
    /// Download falhou.
    void downloadErro(const QString& nomeModelo, const QString& erro);
};
