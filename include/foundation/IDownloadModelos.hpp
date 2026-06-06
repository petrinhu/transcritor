#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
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

    /// Catálogo de modelos que esta fonte sabe baixar (Whisper + diarizacao/CAM++).
    /// ID-184: consulta consumida pela ModelPage do SetupWizard via a porta — antes
    /// chamava o estático concreto GerenciadorModelos::listarModelosDisponiveis()
    /// (furava o DIP). Coeso com a porta: "o que dá pra baixar daqui".
    [[nodiscard]] virtual QStringList listarModelosDisponiveis() const = 0;

    /// ID-289: consulta LEVE de presença em disco (arquivo final existe e não-vazio),
    /// SEM recalcular hash. Permite ao SetupWizard pré-detectar um modelo já baixado
    /// e não exigir novo download. A integridade (hash) é revalidada no load do motor.
    [[nodiscard]] virtual bool modeloPresente(const QString& nomeModelo) const = 0;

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
