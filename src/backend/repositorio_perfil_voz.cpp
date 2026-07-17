#include "backend/repositorio_perfil_voz.hpp"
#include "backend/resolvedor_chave_mestra.hpp"
#include "foundation/secure_memory.hpp" // SecureString — usado diretamente nesta TU
#include "utils/criptografia.hpp"
#include "utils/settings_keys.hpp"
#include <QByteArray>
#include <QDataStream>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <cstring>
#include <openssl/crypto.h> // OPENSSL_cleanse do plaintext biométrico em RAM

namespace {

// Magic + versão do formato — resolve a ambiguidade de dim do legado (o
// embedding_medico.enc sem header não distinguia 192-dim de 256-dim).
constexpr char kMagic[4] = {'T', 'P', 'V', '1'};
constexpr quint32 kVersaoFormato = 1;

QString caminhoPerfilVoz() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
           "/perfil_voz_medico.enc";
}

// Zera fisicamente (OPENSSL_cleanse) o conteúdo bruto de um QByteArray que
// carrega plaintext biométrico — mesmo padrão de gerenciador_embeddings.cpp (ID-175).
void cleanseByteArray(QByteArray& b) {
    if (!b.isEmpty())
        OPENSSL_cleanse(b.data(), static_cast<size_t>(b.size()));
}

/**
 * @brief Serializa {magic, versão, dim, modelo (utf8), embedding} via
 *        QDataStream com versão FIXADA (Qt_6_0 — determinismo entre versões
 *        do Qt, independente da instalada em runtime).
 *
 * O retorno é plaintext biométrico — o chamador deve cleanseByteArray() assim
 * que a cifra terminar de consumi-lo (sucesso ou falha).
 */
QByteArray serializarBloco(const PerfilVoz& perfil) {
    QByteArray bloco;
    QDataStream out(&bloco, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);

    out.writeRawData(kMagic, static_cast<int>(sizeof(kMagic)));
    out << kVersaoFormato;
    out << static_cast<quint32>(perfil.dim);

    // modeloEmbedding gravado como UTF-8 explícito (length-prefixed), não via
    // operator<<(QString&) do Qt — controle total do byte-a-byte do formato.
    const QByteArray modeloUtf8 = perfil.modeloEmbedding.toUtf8();
    out << static_cast<quint32>(modeloUtf8.size());
    out.writeRawData(modeloUtf8.constData(), static_cast<int>(modeloUtf8.size()));

    out << perfil.embedding; // QVector<float>: QDataStream grava contagem + elementos
    return bloco;
}

/**
 * @brief Desserializa o bloco plaintext de volta a PerfilVoz. std::nullopt se o
 *        magic/versão não confere ou o stream está corrompido/truncado — sem
 *        detalhar a causa exata ao chamador (carregar() já loga o motivo).
 */
std::optional<PerfilVoz> desserializarBloco(const QByteArray& bloco) {
    QDataStream in(bloco);
    in.setVersion(QDataStream::Qt_6_0);

    char magicLido[sizeof(kMagic)];
    if (in.readRawData(magicLido, static_cast<int>(sizeof(kMagic))) !=
        static_cast<int>(sizeof(kMagic)))
        return std::nullopt;
    if (std::memcmp(magicLido, kMagic, sizeof(kMagic)) != 0) {
        qWarning() << "RepositorioPerfilVoz: magic inválido — não é um perfil de voz TPV1";
        return std::nullopt;
    }

    quint32 versao = 0;
    in >> versao;
    if (versao != kVersaoFormato) {
        qWarning() << "RepositorioPerfilVoz: versão de formato desconhecida:" << versao;
        return std::nullopt;
    }

    PerfilVoz perfil;
    quint32 dim = 0;
    in >> dim;
    perfil.dim = static_cast<int>(dim);

    quint32 tamModelo = 0;
    in >> tamModelo;
    QByteArray modeloUtf8(static_cast<qsizetype>(tamModelo), '\0');
    if (tamModelo > 0 && in.readRawData(modeloUtf8.data(), static_cast<int>(tamModelo)) !=
                             static_cast<int>(tamModelo))
        return std::nullopt;
    perfil.modeloEmbedding = QString::fromUtf8(modeloUtf8);

    in >> perfil.embedding;

    if (in.status() != QDataStream::Ok) {
        qWarning() << "RepositorioPerfilVoz: stream corrompido/truncado ao ler o perfil de voz";
        return std::nullopt;
    }
    if (perfil.embedding.size() != perfil.dim) {
        qWarning() << "RepositorioPerfilVoz: dim declarada não bate com o embedding lido";
        return std::nullopt;
    }
    return perfil;
}

} // namespace

RepositorioPerfilVoz::RepositorioPerfilVoz(ICriptografia* cripto) : cripto_(cripto) {
    if (cripto_)
        return; // cripto injetado (produção fora do default, ou teste) — não resolve doProcesso()

    // Produção: resolve a chave-mestra do PROCESSO (keystore do SO, ID-169) e monta
    // o cripto real. Se o keyring está indisponível, cripto_ permanece nullptr —
    // salvar()/carregar() recusam operar sem cripto (fail-secure, ID-146).
    QString chave = ChaveMestra::doProcesso();
    if (chave.isEmpty())
        return;

    ownedCripto_ = std::make_unique<Criptografia>();
    QByteArray chaveUtf8 = chave.toUtf8();
    ownedCripto_->setChaveMestre(
        SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
    if (!chaveUtf8.isEmpty())
        OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
    OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
    cripto_ = ownedCripto_.get();
}

RepositorioPerfilVoz::~RepositorioPerfilVoz() = default;

std::expected<void, ErroDb> RepositorioPerfilVoz::salvar(const PerfilVoz& perfil) {
    if (!cripto_) {
        qCritical()
            << "RepositorioPerfilVoz: salvar sem cripto disponível — abortando (fail-secure)";
        return std::unexpected(ErroDb::CifraFalhou);
    }

    QByteArray bloco = serializarBloco(perfil); // plaintext biométrico — zerado em TODO retorno
    // ICriptografia::criptografarTexto exige QString/UTF-8; o bloco é binário puro
    // (floats crus), então passa por base64 antes — mesma ponte de gravarEmbeddingCifrado.
    QByteArray base64 = bloco.toBase64();
    auto enc = cripto_->criptografarTexto(QString::fromLatin1(base64));
    cleanseByteArray(base64);

    if (!enc) {
        qCritical() << "RepositorioPerfilVoz: criptografia AES-256-GCM falhou";
        cleanseByteArray(bloco);
        return std::unexpected(ErroDb::CifraFalhou);
    }

    QFile arquivo(caminhoPerfilVoz());
    if (!arquivo.open(QIODevice::WriteOnly)) {
        qWarning() << "RepositorioPerfilVoz: falha ao abrir arquivo para gravar o perfil de voz";
        cleanseByteArray(bloco);
        return std::unexpected(ErroDb::IoFalhou);
    }
    // LGPD art. 11 (CWE-732): template biométrico — 0600 obrigatório, ANTES do payload.
    arquivo.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    arquivo.write(*enc);
    arquivo.close();

    // Carimba a data de criação SÓ após persistir com sucesso — nunca uma âncora
    // de retenção órfã sem arquivo correspondente (LGPD art. 16, I).
    QSettings settings;
    settings.setValue(SK::kPerfilVozDataCriacao,
                      QDateTime::currentDateTime().toString(Qt::ISODate));

    cleanseByteArray(bloco);
    return {};
}

std::optional<PerfilVoz> RepositorioPerfilVoz::carregar() const {
    const QString caminho = caminhoPerfilVoz();
    if (!QFile::exists(caminho))
        return std::nullopt; // ausência é o estado esperado antes da 1ª calibração — não é erro.

    if (!cripto_) {
        qWarning() << "RepositorioPerfilVoz: carregar sem cripto disponível";
        return std::nullopt;
    }

    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QByteArray cifrado = arquivo.readAll();
    arquivo.close();

    // ID-118/ID-238: AES-GCM autentica — tag inválida (chave errada ou blob
    // adulterado) e formato inválido chegam aqui como unexpected igualmente.
    auto base64Str = cripto_->descriptografarTexto(cifrado);
    if (!base64Str) {
        qWarning()
            << "RepositorioPerfilVoz: autenticação AES falhou (blob adulterado ou chave errada)";
        return std::nullopt;
    }

    QByteArray base64Latin1(base64Str->data(), static_cast<int>(base64Str->size()));
    QByteArray bloco = QByteArray::fromBase64(base64Latin1);
    cleanseByteArray(base64Latin1);

    auto perfil = desserializarBloco(bloco);
    cleanseByteArray(bloco);
    return perfil;
}

void RepositorioPerfilVoz::revogar() {
    // Idempotente e fail-secure: ausência do arquivo é sucesso (o invariante é
    // "o perfil não sobrevive"); só logamos se um arquivo EXISTENTE resistir à remoção.
    const QString caminho = caminhoPerfilVoz();
    if (QFile::exists(caminho)) {
        if (!QFile::remove(caminho))
            qWarning() << "RepositorioPerfilVoz: falha ao remover o arquivo do perfil de voz";
    }
    QSettings settings;
    settings.remove(SK::kPerfilVozDataCriacao);
    settings.sync();
}

bool RepositorioPerfilVoz::expirado() const {
    // Retenção compartilhada com o legado (SK::kEmbeddingRetencaoDias) — uma só
    // política biométrica no app; a âncora de data é própria (kPerfilVozDataCriacao).
    QSettings settings;
    const QString dataStr = settings.value(SK::kPerfilVozDataCriacao).toString();
    if (dataStr.isEmpty())
        return false; // sem data registrada => sem relógio de retenção (fail-secure, ID-226)

    const int retencaoDias = settings.value(SK::kEmbeddingRetencaoDias, 0).toInt();
    if (retencaoDias <= 0)
        return false; // 0 (default) = retenção ilimitada

    const QDateTime dataCriacao = QDateTime::fromString(dataStr, Qt::ISODate);
    if (!dataCriacao.isValid())
        return false; // carimbo corrompido/ilegível => trata como sem data

    return dataCriacao.daysTo(QDateTime::currentDateTime()) > retencaoDias;
}
