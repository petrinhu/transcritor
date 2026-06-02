#pragma once
#include <QObject>
#include <QString>
#include <QUrl>
#include <memory>

/**
 * @brief Downloader utilitário: HTTPS + SHA-256 + retry + cancel (ID-74).
 * Substitui a lógica de download inline do GerenciadorModelos para uso genérico
 * (modelos ONNX, catálogo engines.json, etc.).
 */
class GerenciadorDownload : public QObject {
    Q_OBJECT
public:
    explicit GerenciadorDownload(QObject* parent = nullptr);
    ~GerenciadorDownload() override;

    // Inicia download de url para destino local. sha256Esperado vazio = sem verificação.
    // maxTentativas: 0 = infinito (não recomendado), default 10.
    void iniciarDownload(const QUrl& url, const QString& caminhoDestino,
                         const QString& sha256Esperado = {},
                         int maxTentativas = 10);

    void cancelar();
    bool estaEmAndamento() const;

signals:
    void progressoAtualizado(qint64 recebido, qint64 total);
    void concluido(const QString& caminhoDestino);
    void erro(const QString& mensagem);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
