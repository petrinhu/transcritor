#include "backend/gerenciador_banco.hpp"
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QDateTime>
#include <QDebug>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>

/**
 * @file gerenciador_banco.cpp
 * @brief SQLite criptografado com PBKDF2 KEK/DEK e WAL mode (ID-07)
 *        AliasMap falante_id → display_name criptografado por sessão (ID-16)
 */

// ── Construtor / Destrutor ────────────────────────────────────────────────────

GerenciadorBanco::GerenciadorBanco(QObject* parent)
    : QObject(parent)
    , connectionName_("transcritor_" + QString::number(reinterpret_cast<quintptr>(this)))
{}

GerenciadorBanco::~GerenciadorBanco() {
    // Apagar KEK da RAM antes de fechar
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
    PKCS5_PBKDF2_HMAC(
        senha.toUtf8().constData(),
        senha.toUtf8().size(),
        reinterpret_cast<const unsigned char*>(salt.constData()),
        salt.size(),
        100000,
        EVP_sha256(),
        32,
        reinterpret_cast<unsigned char*>(kek.data()));
    return kek;
}

void GerenciadorBanco::criarTabelas() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);

    q.exec("CREATE TABLE IF NOT EXISTS config ("
           "chave TEXT PRIMARY KEY, valor TEXT NOT NULL)");

    q.exec("CREATE TABLE IF NOT EXISTS sessoes ("
           "id      INTEGER PRIMARY KEY AUTOINCREMENT,"
           "data    TEXT NOT NULL,"
           "titulo  TEXT NOT NULL,"
           "dek_enc BLOB NOT NULL)");

    q.exec("CREATE TABLE IF NOT EXISTS segmentos ("
           "id           INTEGER PRIMARY KEY AUTOINCREMENT,"
           "sessao_id    INTEGER NOT NULL,"
           "timestamp_ms INTEGER NOT NULL,"
           "falante      TEXT    NOT NULL,"
           "texto_enc    BLOB    NOT NULL,"
           "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)");

    // ID-16: AliasMap — falante_id -> display_name criptografado por sessão
    q.exec("CREATE TABLE IF NOT EXISTS alias_map ("
           "id               INTEGER PRIMARY KEY AUTOINCREMENT,"
           "sessao_id        INTEGER NOT NULL,"
           "falante_id       TEXT    NOT NULL,"
           "display_name_enc BLOB    NOT NULL,"
           "UNIQUE(sessao_id, falante_id),"
           "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)");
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
    q.exec("PRAGMA journal_mode=WAL");
    q.exec("PRAGMA foreign_keys=ON");
    criarTabelas();

    // ── Salt: recuperar ou gerar ──────────────────────────────────────────────
    QByteArray salt;
    q.exec("SELECT valor FROM config WHERE chave='pbkdf2_salt'");
    if (q.next()) {
        salt = QByteArray::fromBase64(q.value(0).toString().toLatin1());
    } else {
        salt.resize(16);
        RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), 16);
        QSqlQuery si(db);
        si.prepare("INSERT INTO config (chave, valor) VALUES ('pbkdf2_salt', ?)");
        si.addBindValue(QString::fromLatin1(salt.toBase64()));
        si.exec();
    }

    // ── Derivar KEK via PBKDF2-HMAC-SHA256 (100K iter) ───────────────────────
    kek_ = derivarKek(senha, salt);
    criptoKek_.setChaveMestre(QString::fromLatin1(kek_.toBase64()));

    // ── Verificar/registrar kek_check ─────────────────────────────────────────
    QSqlQuery qk(db);
    qk.exec("SELECT valor FROM config WHERE chave='kek_check'");
    if (qk.next()) {
        QByteArray check = QByteArray::fromBase64(qk.value(0).toString().toLatin1());
        QString decrypted = criptoKek_.descriptografarTexto(check);
        if (decrypted != "TRANSCRITOR_OK") {
            OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
            kek_.clear();
            db.close();
            qWarning() << "Banco: senha incorreta — acesso negado";
            return false;
        }
    } else {
        QByteArray kekCheck = criptoKek_.criptografarTexto("TRANSCRITOR_OK");
        QSqlQuery si(db);
        si.prepare("INSERT INTO config (chave, valor) VALUES ('kek_check', ?)");
        si.addBindValue(QString::fromLatin1(kekCheck.toBase64()));
        si.exec();
    }

    qDebug() << "Banco: aberto em" << caminho << "(WAL, PBKDF2 KEK ativo)";
    return true;
}

bool GerenciadorBanco::salvarSessao(const QString& nomeSessao) {
    // Gerar DEK aleatória de 32 bytes para esta sessão
    QByteArray dek(32, 0);
    RAND_bytes(reinterpret_cast<unsigned char*>(dek.data()), 32);
    QString dekB64 = QString::fromLatin1(dek.toBase64());

    // Cifrar DEK com KEK antes de persistir
    QByteArray dekEnc = criptoKek_.criptografarTexto(dekB64);

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("INSERT INTO sessoes (data, titulo, dek_enc) VALUES (?, ?, ?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(nomeSessao);
    q.addBindValue(dekEnc);

    if (!q.exec()) {
        qWarning() << "Banco: falha ao salvar sessão:" << q.lastError().text();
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

    if (!q.exec() || !q.next()) return false;

    QString dekB64 = criptoKek_.descriptografarTexto(q.value(0).toByteArray());
    if (dekB64.isEmpty()) return false;

    currentSessaoId_ = id;
    criptoDek_.setChaveMestre(dekB64);
    return true;
}

QStringList GerenciadorBanco::listarSessoes() const {
    QStringList lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.exec("SELECT id, data, titulo FROM sessoes ORDER BY data DESC");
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
    return q.exec();
}

// ── API estendida ─────────────────────────────────────────────────────────────

bool GerenciadorBanco::salvarSegmento(int sessaoId, int64_t ts,
                                      const QString& falante, const QString& texto) {
    QByteArray enc = criptoDek_.criptografarTexto(texto);
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("INSERT INTO segmentos (sessao_id, timestamp_ms, falante, texto_enc)"
              " VALUES (?, ?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(static_cast<qint64>(ts));
    q.addBindValue(falante);
    q.addBindValue(enc);
    return q.exec();
}

std::vector<GerenciadorBanco::Segmento> GerenciadorBanco::carregarSegmentos(int sessaoId) {
    std::vector<Segmento> lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT id, timestamp_ms, falante, texto_enc FROM segmentos"
              " WHERE sessao_id = ? ORDER BY timestamp_ms");
    q.addBindValue(sessaoId);

    if (q.exec()) {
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
    q.exec("PRAGMA journal_mode");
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
    return q.exec();
}

bool GerenciadorBanco::atualizarAlias(int sessaoId, const QString& falanteId,
                                      const QString& novoNome) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen()) return false;

    QByteArray enc = criptoDek_.criptografarTexto(novoNome);
    QSqlQuery q(db);
    // INSERT OR REPLACE faz upsert: cria se não existe, substitui se existe
    q.prepare("INSERT OR REPLACE INTO alias_map (sessao_id, falante_id, display_name_enc)"
              " VALUES (?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(falanteId);
    q.addBindValue(enc);
    return q.exec();
}

QMap<QString, QString> GerenciadorBanco::carregarAliasMap(int sessaoId) {
    QMap<QString, QString> mapa;
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen()) return mapa;

    QSqlQuery q(db);
    q.prepare("SELECT falante_id, display_name_enc FROM alias_map WHERE sessao_id = ?");
    q.addBindValue(sessaoId);

    if (q.exec()) {
        while (q.next()) {
            QString falanteId   = q.value(0).toString();
            QString displayName = criptoDek_.descriptografarTexto(q.value(1).toByteArray());
            mapa[falanteId] = displayName;
        }
    }
    return mapa;
}
