#include "backend/resolvedor_chave_mestra.hpp"
#include "backend/armazenamento_seguro_keychain.hpp"
#include "utils/settings_keys.hpp"

#include <QByteArray>
#include <QDebug>
#include <QSettings>
#include <mutex>
#include <openssl/crypto.h>
#include <openssl/rand.h>

namespace ChaveMestra {

namespace {
// Gera chave-mestra nova: 32 bytes aleatórios → base64. Zera o buffer cru.
// ID-236: entropia falha → chave-mestra previsível protegendo TODA a base.
// Fail-secure: retorna QString() vazio; o chamador trata como falha (não grava chave fraca).
QString gerarChaveNova() {
    unsigned char raw[32];
    if (RAND_bytes(raw, sizeof(raw)) != 1) {
        OPENSSL_cleanse(raw, sizeof(raw));
        return QString();
    }
    QByteArray b(reinterpret_cast<const char*>(raw), sizeof(raw));
    QString b64 = QString::fromLatin1(b.toBase64());
    OPENSSL_cleanse(raw, sizeof(raw));
    OPENSSL_cleanse(b.data(), static_cast<size_t>(b.size()));
    return b64;
}

// Apaga a chave legada do QSettings e força flush do arquivo .conf.
void expurgarLegado(QSettings& settings, const QString& chaveLegada) {
    settings.remove(chaveLegada);
    settings.sync();
}
} // namespace

std::expected<QString, ErroArmazenamento> resolver(IArmazenamentoSeguro& store, QSettings& settings,
                                                   const QString& chaveLegada) {
    // ── Keyring indisponível: fail-secure ────────────────────────────────────
    // Não migra nem gera chave nova. Usa o legado do QSettings SOMENTE-LEITURA se
    // existir (banco já criado segue abrindo); senão não há como prosseguir com
    // segurança (instalação nova sem keyring).
    if (!store.disponivel()) {
        const QString legado = settings.value(chaveLegada).toString();
        if (!legado.isEmpty())
            // LGPD/ID-213: legado retornado ao chamador — caller responsável pelo zeroing.
            // Limitação documentada: API retorna QString (COW, zeroing não garantido).
            // Migração para QByteArray via ID-231 (W5) resolverá de forma definitiva.
            return legado; // banco existente continua funcionando; não apagar
        return std::unexpected(ErroArmazenamento::Indisponivel);
    }

    // ── Keystore acessível: tentar recuperar ──────────────────────────────────
    auto rec = store.recuperar(kEntradaKeystore);
    if (!rec)
        return std::unexpected(rec.error()); // erro real → fail-secure

    if (rec->has_value()) {
        // Já migrado. Limpar resíduo de migração interrompida, se houver.
        if (!settings.value(chaveLegada).toString().isEmpty())
            expurgarLegado(settings, chaveLegada);
        return **rec;
    }

    // ── Keystore vazio: migrar legado ou gerar nova ───────────────────────────
    QString legado = settings.value(chaveLegada).toString();
    if (!legado.isEmpty()) {
        // MIGRAÇÃO: grava o MESMO valor (KEK preservada) e só apaga após confirmar.
        if (auto w = store.armazenar(kEntradaKeystore, legado); !w)
            return std::unexpected(w.error()); // não conseguiu gravar → mantém legado

        auto verify = store.recuperar(kEntradaKeystore);
        if (!verify || !verify->has_value() || **verify != legado)
            return std::unexpected(
                ErroArmazenamento::FalhaBackend); // read-after-write falhou → mantém legado

        expurgarLegado(settings, chaveLegada); // só agora é seguro apagar
        // resultado é cópia — zerando legado mas resultado persiste até o chamador descartar.
        const QString resultado = legado;
        // LGPD/ID-213: wipe da cópia legada em RAM. QChar::fill NÃO garante COW detach;
        // .data() (não-const) força o detach antes de zerar a instância real, não uma
        // página compartilhada. Depois reatribui QString() para liberar a memória zerada.
        {
            QChar* raw = legado.data(); // força COW detach
            OPENSSL_cleanse(raw, static_cast<size_t>(legado.size()) * sizeof(QChar));
        }
        legado = QString(); // libera a memória já zerada
        return resultado;
    }

    // Instalação nova: gerar e gravar APENAS no keystore (nunca no QSettings).
    const QString nova = gerarChaveNova();
    if (nova.isEmpty()) // ID-236: RAND_bytes falhou → não gravar chave fraca
        return std::unexpected(ErroArmazenamento::FalhaBackend);
    if (auto w = store.armazenar(kEntradaKeystore, nova); !w)
        return std::unexpected(w.error());
    return nova;
}

QString doProcesso() {
    static std::once_flag flag;
    static QString cache;
    std::call_once(flag, []() {
        ArmazenamentoSeguroKeychain store;
        QSettings settings;
        auto r = resolver(store, settings, QString::fromLatin1(SK::kBackupChave));
        if (r) {
            // cache estático: persiste toda a vida do processo (design intencional).
            // Zeroing ocorre apenas no exit do processo (SO reclaimed). ID-231 (W5) migrará para
            // QByteArray.
            cache = *r;
        } else {
            qWarning() << "ChaveMestra: keyring indisponível e sem legado —"
                       << "banco não pode ser aberto com segurança (erro"
                       << static_cast<int>(r.error()) << ")";
        }
    });
    return cache;
}

} // namespace ChaveMestra
