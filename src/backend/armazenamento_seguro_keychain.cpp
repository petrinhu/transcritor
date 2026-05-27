#include "backend/armazenamento_seguro_keychain.hpp"

#include <qt6keychain/keychain.h>

#include <QEventLoop>
#include <QTimer>
#include <memory>

namespace {

/// Timeout de guarda para o event loop síncrono. O keyring é I/O externa (D-Bus):
/// um backend travado (wallet aguardando prompt que nunca vem, ksecretd morto)
/// não pode congelar o boot do app. 15s é folgado para um prompt de destravamento
/// legítimo e curto o bastante para não travar indefinidamente.
constexpr int kTimeoutMs = 15000;

/// Mapeia QKeychain::Error → ErroArmazenamento (fail-secure).
/// NoError e EntryNotFound NÃO chegam aqui — são tratados como sucesso no caller.
ErroArmazenamento mapearErro(QKeychain::Error e) {
    using QKeychain::Error;
    switch (e) {
        case Error::AccessDenied:
        case Error::AccessDeniedByUser:
            // Usuário negou/cancelou o prompt de destravamento do wallet.
            return ErroArmazenamento::Cancelado;
        case Error::NoBackendAvailable:
        case Error::NotImplemented:
            // Sem Secret Service/KWallet acessível (headless/CI/sessão sem keyring).
            return ErroArmazenamento::Indisponivel;
        case Error::CouldNotDeleteEntry:
        case Error::OtherError:
        default:
            // Erro real do backend. NUNCA tratar como "vazio".
            return ErroArmazenamento::FalhaBackend;
    }
}

/// Executa um job QtKeychain de forma SÍNCRONA via QEventLoop local.
///
/// Ownership: setAutoDelete(false) + unique_ptr — o job NÃO se autodeleta no
/// finished(); este escopo é o dono. Determinístico e seguro: error()/textData()
/// são lidos com o objeto comprovadamente vivo, sem corrida com deleteLater().
///
/// Timeout: QTimer single-shot encerra o loop se o job nunca emitir finished()
/// (backend travado). Nesse caso retorna OtherError → FalhaBackend no mapeamento.
///
/// @return o código de erro do job (OtherError se houve timeout).
QKeychain::Error executarSincrono(QKeychain::Job& job) {
    job.setAutoDelete(false);

    QEventLoop loop;
    bool concluiu = false;

    QObject::connect(&job, &QKeychain::Job::finished, &loop,
                     [&concluiu, &loop](QKeychain::Job*) {
                         concluiu = true;
                         loop.quit();
                     });

    QTimer guarda;
    guarda.setSingleShot(true);
    QObject::connect(&guarda, &QTimer::timeout, &loop, &QEventLoop::quit);
    guarda.start(kTimeoutMs);

    job.start();
    loop.exec();

    if (!concluiu) {
        // Timeout: job nunca emitiu finished(). Backend não respondeu → falha.
        return QKeychain::Error::OtherError;
    }
    return job.error();
}

}  // namespace

std::expected<void, ErroArmazenamento>
ArmazenamentoSeguroKeychain::armazenar(const QString& chave, const QString& segredo) {
    QKeychain::WritePasswordJob job(QString::fromUtf8(kService));
    job.setKey(chave);
    job.setTextData(segredo);
    // insecureFallback fica FALSE (default): jamais gravar a chave-mestra em
    // QSettings texto-claro — derrotaria todo o propósito do ID-169.

    const QKeychain::Error e = executarSincrono(job);
    if (e == QKeychain::Error::NoError)
        return {};
    return std::unexpected(mapearErro(e));
}

std::expected<std::optional<QString>, ErroArmazenamento>
ArmazenamentoSeguroKeychain::recuperar(const QString& chave) {
    QKeychain::ReadPasswordJob job(QString::fromUtf8(kService));
    job.setKey(chave);

    const QKeychain::Error e = executarSincrono(job);
    switch (e) {
        case QKeychain::Error::NoError:
            // Sucesso com valor presente.
            return std::optional<QString>(job.textData());
        case QKeychain::Error::EntryNotFound:
            // Chave inexistente = sucesso SEM valor (primeiro boot / pré-migração).
            // NUNCA é erro — distinção crítica para o fail-secure do resolver.
            return std::optional<QString>(std::nullopt);
        default:
            return std::unexpected(mapearErro(e));
    }
}

std::expected<void, ErroArmazenamento>
ArmazenamentoSeguroKeychain::remover(const QString& chave) {
    QKeychain::DeletePasswordJob job(QString::fromUtf8(kService));
    job.setKey(chave);

    const QKeychain::Error e = executarSincrono(job);
    if (e == QKeychain::Error::NoError ||
        e == QKeychain::Error::EntryNotFound) {
        // Idempotente: remover entrada inexistente é sucesso.
        return {};
    }
    return std::unexpected(mapearErro(e));
}

bool ArmazenamentoSeguroKeychain::disponivel() const {
    // QKeychain::isAvailable() (since 0.14.0): ping do backend seguro. No Linux
    // verifica se há Secret Service OU KWallet acessível, sem gravar/ler nada nem
    // disparar prompt de destravamento. Não lança (retorna bool puro).
    //
    // Heurística documentada: confiamos no isAvailable() do upstream em vez de uma
    // chave-sonda. true => há backend; false => headless/CI/sessão sem keyring,
    // em que o resolver deve cair no fail-secure (legado somente-leitura), nunca
    // gerar chave nova.
    return QKeychain::isAvailable();
}
