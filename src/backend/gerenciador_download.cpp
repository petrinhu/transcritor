#include "backend/gerenciador_download.hpp"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QPointer>
#include <QTimer>
#include <QDebug>

#include <functional>
#include <memory>

// ============================================================
// Impl (PIMPL) — estado do downloader (ID-74)
// ============================================================
//
// Componente utilitário genérico para downloads robustos (modelos ONNX,
// catálogo engines.json). Diferente de GerenciadorModelos::baixarModeloDeUrl
// (acoplado ao diretório de modelos e ao catálogo de modelos), aqui o destino é
// arbitrário e fornecido pelo chamador.
//
// Invariantes:
//   - HTTPS-only (ID-179, CWE-319): rejeita esquemas != https ANTES de qualquer
//     I/O de rede. O conteúdo baixado pode ser binário executável (.onnx/.bin);
//     downgrade/MITM via http:// é supply-chain risk.
//   - Apenas um download por instância: estaEmAndamento() = reply_ != nullptr OU
//     retry de backoff pendente (retryAgendado_).
//   - O arquivo final só aparece após o SHA-256 conferir: escrita atômica via
//     rename do .part. Falha de hash => remove o .part e emite erro (nunca expõe
//     conteúdo não verificado no caminho de destino).
struct GerenciadorDownload::Impl {
    QNetworkAccessManager manager_;
    QPointer<QNetworkReply> reply_;          // QPointer: zera sozinho se deletado
    QString destino_;
    QString sha256_;                          // esperado (lowercase hex); vazio = sem verificação
    QUrl url_;
    int tentativas_ = 0;                      // tentativas já consumidas
    int maxTentativas_ = 10;                  // 0 = infinito
    QFile arquivoTemp_;                       // grava em destino_ + ".part"
    bool cancelado_ = false;
    bool retryAgendado_ = false;              // QTimer::singleShot de backoff pendente

    // Closure de disparo do GET; reentrante (cada retry chama de novo). Vive em
    // shared_ptr para se auto-referenciar com segurança nos QTimer/connect.
    std::shared_ptr<std::function<void()>> disparar_;

    QString caminhoTemp() const { return destino_ + QStringLiteral(".part"); }

    // Encerra o reply em curso e fecha o arquivo temporário (sem removê-lo aqui:
    // a remoção do .part é decisão de quem chama — cancelar() remove; retry mantém
    // ou recria; o destrutor apenas solta recursos).
    void encerrarReply() {
        if (reply_) {
            reply_->abort();
            reply_->deleteLater();
            reply_ = nullptr;
        }
        if (arquivoTemp_.isOpen()) {
            arquivoTemp_.close();
        }
    }
};

// ============================================================
// Ciclo de vida
// ============================================================

GerenciadorDownload::GerenciadorDownload(QObject* parent)
    : QObject(parent)
    , pimpl_(std::make_unique<Impl>())
{
}

GerenciadorDownload::~GerenciadorDownload() {
    // RAII: aborta qualquer download pendente e fecha o arquivo. QPointer evita
    // double-free; deleteLater é seguro mesmo no destrutor (event loop drena).
    pimpl_->cancelado_ = true;
    pimpl_->encerrarReply();
}

// ============================================================
// API pública
// ============================================================

void GerenciadorDownload::iniciarDownload(const QUrl& url, const QString& caminhoDestino,
                                          const QString& sha256Esperado, int maxTentativas) {
    auto& impl = *pimpl_;

    // Erros de validação são emitidos de forma ASSÍNCRONA (event loop, singleShot 0).
    // Motivo: a API é sinal-based; o chamador conecta o slot DEPOIS de chamar
    // iniciarDownload(). Um emit síncrono aqui seria perdido por quem ainda não
    // conectou — e quebraria QSignalSpy::wait() (que só conta sinais entregues
    // durante a espera). Diferir uniformiza o contrato: todo resultado chega pelo
    // event loop, nunca dentro da própria chamada.
    const auto emitirErro = [this](const QString& msg) {
        QTimer::singleShot(0, this, [this, msg]() { emit erro(msg); });
    };

    if (estaEmAndamento()) {
        emitirErro(QStringLiteral("Já existe um download em andamento"));
        return;
    }

    // ID-179 (CWE-319 cleartext / supply-chain): HTTPS-only, host obrigatório.
    // Fail-secure ANTES de qualquer I/O de rede ou de disco.
    if (url.scheme().toLower() != QStringLiteral("https") || url.host().isEmpty()) {
        qWarning() << "GerenciadorDownload: URL rejeitada (apenas HTTPS):" << url.scheme();
        emitirErro(QStringLiteral("URL inválida: apenas HTTPS com host válido é permitido"));
        return;
    }

    if (caminhoDestino.trimmed().isEmpty()) {
        emitirErro(QStringLiteral("Caminho de destino não pode estar vazio"));
        return;
    }

    // Setup do estado. SHA esperado normalizado para lowercase (comparação
    // case-insensitive contra QCryptographicHash::result().toHex()).
    impl.cancelado_     = false;
    impl.retryAgendado_ = false;
    impl.url_           = url;
    impl.destino_       = caminhoDestino;
    impl.sha256_        = sha256Esperado.trimmed().toLower();
    impl.tentativas_    = 0;
    impl.maxTentativas_ = (maxTentativas < 0) ? 0 : maxTentativas;

    // Começa o .part do zero. Este downloader não faz resume parcial — o escopo do
    // ID-74 é robustez via retry + verificação de integridade, não retomada.
    QFile::remove(impl.caminhoTemp());

    // Closure de disparo (reusada a cada retry). shared_ptr para auto-referência
    // segura nos QTimer/lambdas de finished.
    impl.disparar_ = std::make_shared<std::function<void()>>();
    auto disparar = impl.disparar_; // cópia local do shared_ptr para capturar
    *disparar = [this, disparar]() {
        auto& impl = *pimpl_;
        if (impl.cancelado_) return;
        impl.retryAgendado_ = false;

        impl.arquivoTemp_.setFileName(impl.caminhoTemp());
        if (!impl.arquivoTemp_.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            emit erro(QStringLiteral("Não foi possível abrir arquivo temporário: %1")
                          .arg(impl.caminhoTemp()));
            return;
        }

        QNetworkRequest request(impl.url_);
        // Segue redirects somente para esquema igual ou mais seguro (sem downgrade
        // https->http): mantém a garantia HTTPS-only mesmo após redirecionamento.
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader,
                          QByteArrayLiteral("voice-medical-transcriber/0.1"));

        impl.reply_ = impl.manager_.get(request);

        connect(impl.reply_, &QNetworkReply::downloadProgress, this,
                [this](qint64 recebido, qint64 total) {
                    emit progressoAtualizado(recebido, total);
                });

        // Grava em streaming (modelos chegam a centenas de MB; não buferizar tudo).
        connect(impl.reply_, &QNetworkReply::readyRead, this, [this]() {
            auto& impl = *pimpl_;
            if (impl.reply_ && impl.arquivoTemp_.isOpen()) {
                impl.arquivoTemp_.write(impl.reply_->readAll());
            }
        });

        connect(impl.reply_, &QNetworkReply::finished, this, [this, disparar]() {
            auto& impl = *pimpl_;
            if (impl.cancelado_) return;

            QNetworkReply* reply = impl.reply_;
            if (!reply) return;

            const bool temErro = reply->error() != QNetworkReply::NoError;
            const int httpStatus =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString msgRede = reply->errorString();

            // Drena o resíduo do buffer antes de fechar o .part.
            if (impl.arquivoTemp_.isOpen()) {
                impl.arquivoTemp_.write(reply->readAll());
                impl.arquivoTemp_.flush();
                impl.arquivoTemp_.close();
            }
            reply->deleteLater();
            impl.reply_ = nullptr;

            // httpStatus == 0 ocorre em esquemas sem código HTTP; com erro de rede
            // temErro já cobre. Para HTTPS, exigimos 200.
            const bool sucessoHttp =
                !temErro && (httpStatus == 200 || httpStatus == 0);

            if (!sucessoHttp) {
                // ── Retry com backoff linear (2s × tentativa) ──
                impl.tentativas_++;
                const bool podeRetry =
                    (impl.maxTentativas_ == 0) || (impl.tentativas_ < impl.maxTentativas_);
                if (podeRetry) {
                    const int backoffMs = 2000 * impl.tentativas_;
                    qWarning() << "GerenciadorDownload: tentativa" << impl.tentativas_
                               << "falhou ("
                               << (temErro ? msgRede : QString::number(httpStatus))
                               << ") — retry em" << backoffMs << "ms";
                    QFile::remove(impl.caminhoTemp());
                    impl.retryAgendado_ = true;
                    QTimer::singleShot(backoffMs, this, [disparar]() { (*disparar)(); });
                    return;
                }
                QFile::remove(impl.caminhoTemp());
                emit erro(QStringLiteral("Falha após %1 tentativa(s): %2")
                              .arg(impl.tentativas_)
                              .arg(temErro ? msgRede
                                           : QStringLiteral("HTTP %1").arg(httpStatus)));
                return;
            }

            // ── Verificação de integridade (SHA-256) ──
            if (!impl.sha256_.isEmpty()) {
                QFile f(impl.caminhoTemp());
                if (!f.open(QIODevice::ReadOnly)) {
                    QFile::remove(impl.caminhoTemp());
                    emit erro(QStringLiteral("Não foi possível reabrir o arquivo para verificação"));
                    return;
                }
                QCryptographicHash hash(QCryptographicHash::Sha256);
                if (!hash.addData(&f)) {
                    f.close();
                    QFile::remove(impl.caminhoTemp());
                    emit erro(QStringLiteral("Falha ao calcular SHA-256 do arquivo baixado"));
                    return;
                }
                f.close();
                const QString calculado = QString::fromLatin1(hash.result().toHex());
                if (calculado != impl.sha256_) {
                    qCritical() << "GerenciadorDownload: SHA-256 divergente — esperado"
                                << impl.sha256_ << "obtido" << calculado;
                    QFile::remove(impl.caminhoTemp());
                    emit erro(QStringLiteral("SHA-256 inválido — arquivo corrompido ou adulterado"));
                    return;
                }
            }

            // ── Commit atômico: .part → destino final ──
            QFile::remove(impl.destino_); // sobrescreve destino preexistente
            if (!QFile::rename(impl.caminhoTemp(), impl.destino_)) {
                QFile::remove(impl.caminhoTemp());
                emit erro(QStringLiteral("Não foi possível finalizar (rename) o download"));
                return;
            }
            qDebug() << "GerenciadorDownload: concluído:" << impl.destino_;
            emit concluido(impl.destino_);
        });
    };

    (*disparar)();
}

void GerenciadorDownload::cancelar() {
    auto& impl = *pimpl_;
    impl.cancelado_     = true;
    impl.retryAgendado_ = false;
    impl.encerrarReply();
    // Cancelamento não deixa lixo parcial no disco.
    QFile::remove(impl.caminhoTemp());
}

bool GerenciadorDownload::estaEmAndamento() const {
    const auto& impl = *pimpl_;
    return (impl.reply_ != nullptr) || impl.retryAgendado_;
}
