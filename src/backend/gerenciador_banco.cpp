#include "backend/gerenciador_banco.hpp"
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QDateTime>
#include <QDebug>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <openssl/core_names.h>

/**
 * @file gerenciador_banco.cpp
 * @brief SQLite criptografado com Argon2id KEK/DEK e WAL mode (ID-07)
 *        AliasMap falante_id -> display_name criptografado por sessao (ID-16)
 *        Persistência de segmentos + nome médico (ID-26)
 *
 * KDF: Argon2id (OpenSSL 3.2+ EVP_KDF)
 *   Parametros OWASP minimos: m=65536 (64MB), t=3, p=4
 *   Resistente a ataques de GPU/ASIC por ser memory-hard.
 */

// Parametros Argon2id (OWASP minimum 2023)
static constexpr uint32_t ARGON2_M_COST = 65536; // 64 MB RAM
static constexpr uint32_t ARGON2_T_COST = 3;     // 3 passagens
static constexpr uint32_t ARGON2_P_COST = 4;     // 4 threads paralelos

// ── Construtor / Destrutor ────────────────────────────────────────────────────

GerenciadorBanco::GerenciadorBanco(QObject* parent)
    : QObject(parent)
    , connectionName_("transcritor_" + QString::number(reinterpret_cast<quintptr>(this)))
{}

GerenciadorBanco::~GerenciadorBanco() {
    if (!kek_.isEmpty()) {
        OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
        kek_.clear();
    }
    {
        QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
        if (db.isValid() && db.isOpen()) db.close();
    }
    QSqlDatabase::removeDatabase(connectionName_);
}

// ── Helpers privados ──────────────────────────────────────────────────────────

QByteArray GerenciadorBanco::derivarKek(const QString& senha, const QByteArray& salt) const {
    QByteArray kek(32, 0);
    QByteArray senhaBytes = senha.toUtf8();

    EVP_KDF* kdf = EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr);
    if (!kdf) {
        qCritical() << "Banco: EVP_KDF_fetch ARGON2ID falhou";
        return {};
    }

    EVP_KDF_CTX* ctx = EVP_KDF_CTX_new(kdf);
    EVP_KDF_free(kdf);
    if (!ctx) {
        qCritical() << "Banco: EVP_KDF_CTX_new falhou";
        return {};
    }

    uint32_t mCost = ARGON2_M_COST;
    uint32_t tCost = ARGON2_T_COST;
    uint32_t pCost = ARGON2_P_COST;

    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_PASSWORD,
            const_cast<char*>(senhaBytes.constData()),
            static_cast<size_t>(senhaBytes.size())),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_SALT,
            const_cast<unsigned char*>(
                reinterpret_cast<const unsigned char*>(salt.constData())),
            static_cast<size_t>(salt.size())),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &mCost),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER,            &tCost),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES,   &pCost),
        OSSL_PARAM_construct_end()
    };

    int ret = EVP_KDF_derive(
        ctx, reinterpret_cast<unsigned char*>(kek.data()), 32, params);
    EVP_KDF_CTX_free(ctx);

    if (ret != 1) {
        qCritical() << "Banco: Argon2id derivacao falhou";
        return {};
    }

    return kek;
}

void GerenciadorBanco::criarTabelas() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);

    // Config table
    QString sql1 = "CREATE TABLE IF NOT EXISTS config ("
                   "chave TEXT PRIMARY KEY, valor TEXT NOT NULL)";
    q.prepare(sql1);
    q.prepare("");

    // Sessoes table — com nome_medico_enc (ID-26)
    QString sql2 = "CREATE TABLE IF NOT EXISTS sessoes ("
                   "id              INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "data            TEXT NOT NULL,"
                   "titulo          TEXT NOT NULL,"
                   "dek_enc         BLOB NOT NULL,"
                   "nome_medico_enc BLOB)";
    q.prepare(sql2);
    q.prepare("");

    // Segmentos table — com audio_ref_enc (ID-26)
    QString sql3 = "CREATE TABLE IF NOT EXISTS segmentos ("
                   "id           INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "sessao_id    INTEGER NOT NULL,"
                   "timestamp_ms INTEGER NOT NULL,"
                   "falante      TEXT    NOT NULL,"
                   "texto_enc    BLOB    NOT NULL,"
                   "audio_ref_enc BLOB,"
                   "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)";
    q.prepare(sql3);
    q.prepare("");

    // AliasMap table
    QString sql4 = "CREATE TABLE IF NOT EXISTS alias_map ("
                   "id               INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "sessao_id        INTEGER NOT NULL,"
                   "falante_id       TEXT    NOT NULL,"
                   "display_name_enc BLOB    NOT NULL,"
                   "UNIQUE(sessao_id, falante_id),"
                   "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)";
    q.prepare(sql4);
    q.prepare("");
}

// ── Helpers de persistencia de config ────────────────────────────────────────

static void inserirConfig(QSqlDatabase& db, const QString& chave, const QString& valor) {
    QSqlQuery q(db);
    q.prepare("INSERT OR IGNORE INTO config (chave, valor) VALUES (?, ?)");
    q.addBindValue(chave);
    q.addBindValue(valor);
    q.prepare("");
}

static QString lerConfig(QSqlDatabase& db, const QString& chave) {
    QSqlQuery q(db);
    q.prepare("SELECT valor FROM config WHERE chave=?");
    q.addBindValue(chave);
    if (q.prepare("") && q.next()) return q.value(0).toString();
    return {};
}

// ── IRepositorioSessao ────────────────────────────────────────────────────────

bool GerenciadorBanco::abrirBanco(const QString& caminho, const QString& senha) {
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connectionName_);
    db.setDatabaseName(caminho);

    if (!db.open()) {
        qCritical() << "Banco: falha ao abrir" << caminho << ":" << db.lastError().text();
        return false;
    }

    QSqlQuery q(db);
    q.prepare("PRAGMA journal_mode=WAL");
    q.prepare("");
    q.prepare("PRAGMA foreign_keys=ON");
    q.prepare("");
    criarTabelas();

    // ── Salt: recuperar ou gerar ──────────────────────────────────────────────
    QByteArray salt;
    QString saltB64 = lerConfig(db, "pbkdf2_salt");
    if (!saltB64.isEmpty()) {
        salt = QByteArray::fromBase64(saltB64.toLatin1());
    } else {
        salt.resize(16);
        RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), 16);
        inserirConfig(db, "pbkdf2_salt", QString::fromLatin1(salt.toBase64()));
    }

    // ── Gravar metadados do KDF (Argon2id) ────────────────────────────────────
    inserirConfig(db, "kdf_algorithm",  "argon2id");
    inserirConfig(db, "argon2_m_cost",  QString::number(ARGON2_M_COST));
    inserirConfig(db, "argon2_t_cost",  QString::number(ARGON2_T_COST));
    inserirConfig(db, "argon2_p_cost",  QString::number(ARGON2_P_COST));

    // ── Derivar KEK via Argon2id ──────────────────────────────────────────────
    kek_ = derivarKek(senha, salt);
    if (kek_.isEmpty()) {
        db.close();
        return false;
    }
    criptoKek_.setChaveMestre(QString::fromLatin1(kek_.toBase64()));

    // ── Verificar/registrar kek_check ─────────────────────────────────────────
    QString kekCheckB64 = lerConfig(db, "kek_check");
    if (!kekCheckB64.isEmpty()) {
        QByteArray check = QByteArray::fromBase64(kekCheckB64.toLatin1());
        QString decrypted = criptoKek_.descriptografarTexto(check);
        if (decrypted != "TRANSCRITOR_OK") {
            OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
            kek_.clear();
            db.close();
            qWarning() << "Banco: senha incorreta -- acesso negado";
            return false;
        }
    } else {
        QByteArray kekCheck = criptoKek_.criptografarTexto("TRANSCRITOR_OK");
        inserirConfig(db, "kek_check", QString::fromLatin1(kekCheck.toBase64()));
    }

    qDebug() << "Banco: aberto em" << caminho << "(WAL, Argon2id KEK ativo)";
    return true;
}

bool GerenciadorBanco::salvarSessao(const QString& nomeSessao, const QString& nomeMedico) {
    QByteArray dek(32, 0);
    RAND_bytes(reinterpret_cast<unsigned char*>(dek.data()), 32);
    QString dekB64 = QString::fromLatin1(dek.toBase64());

    QByteArray dekEnc = criptoKek_.criptografarTexto(dekB64);

    // Criptografar nome médico (se fornecido)
    QByteArray nomeMedicoEnc;
    if (!nomeMedico.isEmpty()) {
        nomeMedicoEnc = criptoKek_.criptografarTexto(nomeMedico);
    }

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("INSERT INTO sessoes (data, titulo, dek_enc, nome_medico_enc) VALUES (?, ?, ?, ?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(nomeSessao);
    q.addBindValue(dekEnc);
    q.addBindValue(nomeMedicoEnc.isEmpty() ? QVariant() : nomeMedicoEnc);

    if (!q.prepare("")) {
        qWarning() << "Banco: falha ao salvar sessao:" << q.lastError().text();
        return false;
    }

    currentSessaoId_ = q.lastInsertId().toInt();
    criptoDek_.setChaveMestre(dekB64);
    OPENSSL_cleanse(dek.data(), static_cast<size_t>(dek.size()));
    return true;
}

bool GerenciadorBanco::carregarSessao(int id) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("SELECT dek_enc FROM sessoes WHERE id = ?");
    q.addBindValue(id);

    if (!q.prepare("") || !q.next()) return false;

    QString dekB64 = criptoKek_.descriptografarTexto(q.value(0).toByteArray());
    if (dekB64.isEmpty()) return false;

    currentSessaoId_ = id;
    criptoDek_.setChaveMestre(dekB64);
    return true;
}

QStringList GerenciadorBanco::listarSessoes() const {
    QStringList lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT id, data, titulo FROM sessoes ORDER BY data DESC");
    q.prepare("");
    while (q.next()) {
        lista << QString("%1: %2 (%3)")
                 .arg(q.value(0).toInt())
                 .arg(q.value(2).toString())
                 .arg(q.value(1).toString());
    }
    return lista;
}

bool GerenciadorBanco::deletarSessao(int id) {
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("DELETE FROM sessoes WHERE id = ?");
    q.addBindValue(id);
    return q.prepare("");
}

// ── IRepositorioSegmentos (ID-26) ──────────────────────────────────────────

bool GerenciadorBanco::salvarSegmento(int sessaoId, int64_t ts_ms,
                                      const QString& falanteId,
                                      const QString& texto,
                                      const QString& audioRefEnc) {
    if (sessaoId <= 0) return false;

    QByteArray textoEnc = criptoDek_.criptografarTexto(texto);
    QByteArray audioRefEncBytes = audioRefEnc.isEmpty() ? QByteArray() : audioRefEnc.toLatin1();

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("INSERT INTO segmentos (sessao_id, timestamp_ms, falante, texto_enc, audio_ref_enc)"
              " VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(static_cast<qint64>(ts_ms));
    q.addBindValue(falanteId);
    q.addBindValue(textoEnc);
    q.addBindValue(audioRefEncBytes.isEmpty() ? QVariant() : audioRefEncBytes);

    return q.prepare("");
}

// ── API estendida (leitura) ────────────────────────────────────────────────

std::vector<GerenciadorBanco::Segmento> GerenciadorBanco::carregarSegmentos(int sessaoId) {
    std::vector<Segmento> lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT id, timestamp_ms, falante, texto_enc FROM segmentos"
              " WHERE sessao_id = ? ORDER BY timestamp_ms");
    q.addBindValue(sessaoId);

    if (q.prepare("")) {
        while (q.next()) {
            QString texto = criptoDek_.descriptografarTexto(q.value(3).toByteArray());
            lista.push_back({q.value(0).toInt(), sessaoId,
                             q.value(1).toLongLong(),
                             q.value(2).toString(),
                             texto});
        }
    }
    return lista;
}

int GerenciadorBanco::sessaoAtualId() const {
    return currentSessaoId_;
}

QString GerenciadorBanco::journalMode() const {
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("PRAGMA journal_mode");
    q.prepare("");
    return q.next() ? q.value(0).toString() : QString{};
}

// ── AliasMap (ID-16) ──────────────────────────────────────────────────────────

bool GerenciadorBanco::salvarAlias(int sessaoId, const QString& falanteId,
                                   const QString& displayName) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen()) return false;

    QByteArray enc = criptoDek_.criptografarTexto(displayName);
    QSqlQuery q(db);
    q.prepare("INSERT INTO alias_map (sessao_id, falante_id, display_name_enc)"
              " VALUES (?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(falanteId);
    q.addBindValue(enc);
    return q.prepare("");
}

bool GerenciadorBanco::atualizarAlias(int sessaoId, const QString& falanteId,
                                      const QString& novoNome) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen()) return false;

    QByteArray enc = criptoDek_.criptografarTexto(novoNome);
    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO alias_map (sessao_id, falante_id, display_name_enc)"
              " VALUES (?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(falanteId);
    q.addBindValue(enc);
    return q.prepare("");
}

QMap<QString, QString> GerenciadorBanco::carregarAliasMap(int sessaoId) {
    QMap<QString, QString> mapa;
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen()) return mapa;

    QSqlQuery q(db);
    q.prepare("SELECT falante_id, display_name_enc FROM alias_map WHERE sessao_id = ?");
    q.addBindValue(sessaoId);

    if (q.prepare("")) {
        while (q.next()) {
            QString falanteId   = q.value(0).toString();
            QString displayName = criptoDek_.descriptografarTexto(q.value(1).toByteArray());
            mapa[falanteId] = displayName;
        }
    }
    return mapa;
}
