#include "backend/gerenciador_banco.hpp"
// ID-157: headers concretos (e o OpenSSL transitivo) confinados ao .cpp.
#include "backend/derivador_argon2id.hpp"
#include "utils/criptografia.hpp"
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QDateTime>
#include <QDebug>
#include <openssl/rand.h>
#include <openssl/crypto.h>

/**
 * @file gerenciador_banco.cpp
 * @brief SQLite criptografado com Argon2id KEK/DEK e WAL mode (ID-07)
 *        AliasMap falante_id -> display_name criptografado por sessao (ID-16)
 *        Persistência de segmentos + nome médico (ID-26)
 *        KDF modular via IDerivadorChave (ID-90 — DIP)
 *
 * KDF delegado a DerivadorArgon2id (padrão) ou derivador injetado (testes).
 * Parâmetros Argon2id OWASP definidos em derivador_argon2id.hpp.
 */

// ── Construtor / Destrutor ────────────────────────────────────────────────────

GerenciadorBanco::GerenciadorBanco(IDerivadorChave* derivador, QObject* parent)
    : QObject(parent)
    , connectionName_("transcritor_" + QString::number(reinterpret_cast<quintptr>(this)))
    // ID-157: duas instâncias concretas DISTINTAS criadas aqui (no .cpp) — KEK e DEK.
    , criptoKek_(std::make_unique<Criptografia>())
    , criptoDek_(std::make_unique<Criptografia>())
    // ID-90: ownership duplo — cria DerivadorArgon2id próprio só se nenhum foi injetado.
    , ownedDerivador_(derivador ? nullptr : std::make_unique<DerivadorArgon2id>())
    , derivador_(derivador ? derivador : ownedDerivador_.get())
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

// ID-216: checa se uma coluna existe (p/ migração additive idempotente via ALTER).
static bool colunaExiste(QSqlDatabase& db, const QString& tabela, const QString& coluna) {
    QSqlQuery q(db);
    q.prepare(QString("PRAGMA table_info(%1)").arg(tabela));
    q.exec();
    while (q.next())
        if (q.value(1).toString() == coluna) return true;
    return false;
}

void GerenciadorBanco::criarTabelas() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);

    // Config table
    QString sql1 = "CREATE TABLE IF NOT EXISTS config ("
                   "chave TEXT PRIMARY KEY, valor TEXT NOT NULL)";
    q.prepare(sql1);
    q.exec();

    // Sessoes table — com nome_medico_enc (ID-26) e titulo_enc (ID-216)
    QString sql2 = "CREATE TABLE IF NOT EXISTS sessoes ("
                   "id              INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "data            TEXT NOT NULL,"
                   "titulo          TEXT NOT NULL,"
                   "titulo_enc      BLOB,"
                   "dek_enc         BLOB NOT NULL,"
                   "nome_medico_enc BLOB)";
    q.prepare(sql2);
    q.exec();

    // ID-216: migração additive p/ bancos criados antes do titulo cifrado.
    // ALTER ADD COLUMN é no-op idempotente guardado por table_info.
    if (!colunaExiste(db, "sessoes", "titulo_enc")) {
        QSqlQuery alt(db);
        alt.exec("ALTER TABLE sessoes ADD COLUMN titulo_enc BLOB");
    }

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
    q.exec();

    // AliasMap table
    QString sql4 = "CREATE TABLE IF NOT EXISTS alias_map ("
                   "id               INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "sessao_id        INTEGER NOT NULL,"
                   "falante_id       TEXT    NOT NULL,"
                   "display_name_enc BLOB    NOT NULL,"
                   "UNIQUE(sessao_id, falante_id),"
                   "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)";
    q.prepare(sql4);
    q.exec();
}

// ── Helpers de persistencia de config ────────────────────────────────────────

static void inserirConfig(QSqlDatabase& db, const QString& chave, const QString& valor) {
    QSqlQuery q(db);
    q.prepare("INSERT OR IGNORE INTO config (chave, valor) VALUES (?, ?)");
    q.addBindValue(chave);
    q.addBindValue(valor);
    q.exec();
}

static QString lerConfig(QSqlDatabase& db, const QString& chave) {
    QSqlQuery q(db);
    q.prepare("SELECT valor FROM config WHERE chave=?");
    q.addBindValue(chave);
    if (q.exec() && q.next()) return q.value(0).toString();
    return {};
}

// ── IRepositorioSessao ────────────────────────────────────────────────────────

bool GerenciadorBanco::abrirBanco(const QString& caminho, const QString& senha) {
    // ID-172: senha vazia derivaria KEK determinística fraca; rejeitar antes de qualquer I/O.
    if (senha.trimmed().isEmpty()) {
        qCritical() << "Banco: senha vazia não permitida (fail-secure)";
        return false;
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connectionName_);
    db.setDatabaseName(caminho);

    if (!db.open()) {
        qCritical() << "Banco: falha ao abrir" << caminho << ":" << db.lastError().text();
        return false;
    }

    QSqlQuery q(db);
    q.prepare("PRAGMA journal_mode=WAL");
    q.exec();
    q.prepare("PRAGMA foreign_keys=ON");
    q.exec();
    // ID-152: zera páginas liberadas em DELETE → PII cifrada não recuperável da free-list.
    q.prepare("PRAGMA secure_delete=ON");
    q.exec();
    criarTabelas();

    // ── Salt: recuperar ou gerar (migração additive ID-90: "pbkdf2_salt" → "kdf_salt") ──
    QByteArray salt;
    QString saltB64 = lerConfig(db, "kdf_salt");
    if (saltB64.isEmpty()) {
        // Fallback para banco legado criado antes de ID-90
        saltB64 = lerConfig(db, "pbkdf2_salt");
        if (!saltB64.isEmpty()) {
            // Migrar: gravar com nome novo mantendo o mesmo valor
            inserirConfig(db, "kdf_salt", saltB64);
        }
    }
    if (!saltB64.isEmpty()) {
        salt = QByteArray::fromBase64(saltB64.toLatin1());
    } else {
        // Banco novo: gerar salt e gravar com nome canônico
        salt.resize(16);
        // ID-236: entropia falha → salt previsível → KEK previsível. Fail-secure.
        if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), 16) != 1) {
            qCritical() << "Banco: RAND_bytes falhou ao gerar salt KDF — abortando (fail-secure)";
            db.close();
            return false;
        }
        inserirConfig(db, "kdf_salt", QString::fromLatin1(salt.toBase64()));
    }

    // ── Gravar metadados do KDF (Argon2id — CONTRACT.md §8.3) ─────────────────
    inserirConfig(db, "kdf_algorithm",  "argon2id");
    inserirConfig(db, "argon2_m_cost",  QString::number(DerivadorArgon2id::M_COST));
    inserirConfig(db, "argon2_t_cost",  QString::number(DerivadorArgon2id::T_COST));
    inserirConfig(db, "argon2_p_cost",  QString::number(DerivadorArgon2id::P_COST));

    // ── Derivar KEK via IDerivadorChave (injetável — ID-90) ──────────────────
    kek_ = derivador_->derivarChave(senha, salt);
    if (kek_.isEmpty()) {
        db.close();
        return false;
    }
    criptoKek_->setChaveMestre(QString::fromLatin1(kek_.toBase64()));

    // ── Verificar/registrar kek_check ─────────────────────────────────────────
    QString kekCheckB64 = lerConfig(db, "kek_check");
    if (!kekCheckB64.isEmpty()) {
        QByteArray check = QByteArray::fromBase64(kekCheckB64.toLatin1());
        auto decrypted = criptoKek_->descriptografarTexto(check);
        // ID-118: senha errada → unexpected(AutenticacaoFalhou); só passa se decifrou
        // E o conteúdo bate. has_value()==false (tamper/chave errada) cai aqui também.
        if (!decrypted || *decrypted != "TRANSCRITOR_OK") {
            OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
            kek_.clear();
            db.close();
            qWarning() << "Banco: senha incorreta -- acesso negado";
            return false;
        }
    } else {
        auto kekCheck = criptoKek_->criptografarTexto("TRANSCRITOR_OK");
        // ID-237/118: cifra falhou → gravar kek_check vazio/ausente faria toda abertura
        // futura pular a validação de senha (lerConfig vazio → recai neste else).
        if (!kekCheck) {
            OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
            kek_.clear();
            db.close();
            qCritical() << "Banco: falha ao gerar kek_check — abortando (fail-secure)";
            return false;
        }
        inserirConfig(db, "kek_check", QString::fromLatin1(kekCheck->toBase64()));
    }

    qDebug() << "Banco: aberto em" << caminho << "(WAL, Argon2id KEK ativo)";
    return true;
}

bool GerenciadorBanco::salvarSessao(const QString& nomeSessao, const QString& nomeMedico) {
    QByteArray dek(32, 0);
    auto limparDek = [&]() { OPENSSL_cleanse(dek.data(), static_cast<size_t>(dek.size())); };

    // ID-236: entropia falha → DEK previsível protegendo os segmentos. Fail-secure.
    if (RAND_bytes(reinterpret_cast<unsigned char*>(dek.data()), 32) != 1) {
        qCritical() << "Banco: RAND_bytes falhou ao gerar DEK — abortando (fail-secure)";
        limparDek();
        return false;
    }
    QString dekB64 = QString::fromLatin1(dek.toBase64());

    // ID-237/118: cifra falhou → gravar DEK/titulo/nome vazios seria perda total de
    // acesso (DEK) ou de PII. Abortar em qualquer falha de cifra (causa tipada no log).
    auto dekEncR = criptoKek_->criptografarTexto(dekB64);
    if (!dekEncR) {
        qCritical() << "Banco: falha ao cifrar DEK — abortando";
        limparDek();
        return false;
    }
    QByteArray dekEnc = *dekEncR;

    // ID-216: título pode conter nome/identificação do paciente (dado de saúde) → cifrar com KEK.
    auto tituloEncR = criptoKek_->criptografarTexto(nomeSessao);
    if (!tituloEncR) {
        qCritical() << "Banco: falha ao cifrar titulo — abortando";
        limparDek();
        return false;
    }
    QByteArray tituloEnc = *tituloEncR;

    // Criptografar nome médico (se fornecido)
    QByteArray nomeMedicoEnc;
    if (!nomeMedico.isEmpty()) {
        auto nomeMedicoEncR = criptoKek_->criptografarTexto(nomeMedico);
        if (!nomeMedicoEncR) {
            qCritical() << "Banco: falha ao cifrar nome do medico — abortando";
            limparDek();
            return false;
        }
        nomeMedicoEnc = *nomeMedicoEncR;
    }

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    // titulo (plaintext, NOT NULL legado) gravado vazio; conteúdo real cifrado em titulo_enc.
    q.prepare("INSERT INTO sessoes (data, titulo, titulo_enc, dek_enc, nome_medico_enc)"
              " VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(QString::fromLatin1(""));  // titulo plaintext vazio NÃO-nulo (satisfaz NOT NULL legado)
    q.addBindValue(tituloEnc);
    q.addBindValue(dekEnc);
    q.addBindValue(nomeMedicoEnc.isEmpty() ? QVariant() : nomeMedicoEnc);

    if (!q.exec()) {
        qWarning() << "Banco: falha ao salvar sessao:" << q.lastError().text();
        limparDek();
        return false;
    }

    currentSessaoId_ = q.lastInsertId().toInt();
    criptoDek_->setChaveMestre(dekB64);
    limparDek();
    return true;
}

bool GerenciadorBanco::carregarSessao(int id) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("SELECT dek_enc FROM sessoes WHERE id = ?");
    q.addBindValue(id);

    if (!q.exec() || !q.next()) return false;

    // ID-118: DEK ilegível (senha/KEK errada, corrupção) → unexpected. DEK válida nunca
    // é vazia (32 bytes em base64), então qualquer falha aqui é acesso negado.
    auto dekB64 = criptoKek_->descriptografarTexto(q.value(0).toByteArray());
    if (!dekB64) return false;

    currentSessaoId_ = id;
    criptoDek_->setChaveMestre(*dekB64);
    return true;
}

QStringList GerenciadorBanco::listarSessoes() const {
    QStringList lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT id, data, titulo, titulo_enc FROM sessoes ORDER BY data DESC");
    q.exec();
    while (q.next()) {
        // ID-216: titulo_enc cifrado com KEK; fallback p/ titulo plaintext (linhas legadas).
        // ID-118: se titulo_enc existe mas não decifra (corrupção/KEK errada), cai no
        // plaintext legado em vez de exibir lixo — listagem nunca é derrubada.
        QByteArray tituloEnc = q.value(3).toByteArray();
        QString titulo;
        if (tituloEnc.isEmpty()) {
            titulo = q.value(2).toString();
        } else if (auto dec = criptoKek_->descriptografarTexto(tituloEnc)) {
            titulo = *dec;
        } else {
            titulo = q.value(2).toString();
        }
        lista << QString("%1: %2 (%3)")
                 .arg(q.value(0).toInt())
                 .arg(titulo)
                 .arg(q.value(1).toString());
    }
    return lista;
}

bool GerenciadorBanco::deletarSessao(int id) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("DELETE FROM sessoes WHERE id = ?");
    q.addBindValue(id);
    // CASCADE remove segmentos + alias_map; secure_delete zera as páginas.
    if (!q.exec()) return false;
    // ID-152: VACUUM reconstrói o arquivo, eliminando free-list/WAL remanescentes
    // que poderiam reter PII cifrada após o expurgo.
    QSqlQuery vac(db);
    vac.exec("VACUUM");
    return true;
}

// ── IRepositorioSegmentos (ID-26) ──────────────────────────────────────────

bool GerenciadorBanco::salvarSegmento(int sessaoId, int64_t ts_ms,
                                      const QString& falanteId,
                                      const QString& texto,
                                      const QString& audioRefEnc) {
    if (sessaoId <= 0) return false;

    auto textoEncR = criptoDek_->criptografarTexto(texto);
    // ID-237/118: cifra falhou → gravar BLOB vazio seria perda silenciosa de PII
    // disfarçada de sucesso. (texto vazio legítimo gera IV+TAG, é sucesso, não cai aqui.)
    if (!textoEncR) {
        qWarning() << "Banco: falha ao cifrar segmento — descartado (sessao" << sessaoId << ")";
        return false;
    }
    QByteArray textoEnc = *textoEncR;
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

    return q.exec();
}

// ── IRepositorioSegmentos: carregarSegmentos (ID-27) ──────────────────────────

QVector<SegmentoTranscricao> GerenciadorBanco::carregarSegmentos(int sessaoId) {
    // confianca not persisted — always 0.0f on reload (not stored in segmentos table)
    QVector<SegmentoTranscricao> lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT timestamp_ms, falante, texto_enc FROM segmentos"
              " WHERE sessao_id = ? ORDER BY timestamp_ms");
    q.addBindValue(sessaoId);

    if (q.exec()) { // QSqlQuery::exec — not shell exec
        while (q.next()) {
            // ID-118: decifra falhou (DEK errada / BLOB corrompido) → unexpected.
            // Pular o segmento ilegível (não inserir "" mascarando corrupção como
            // texto vazio legítimo). Texto vazio legítimo decifra com sucesso → entra.
            auto dec = criptoDek_->descriptografarTexto(q.value(2).toByteArray());
            if (!dec) {
                qWarning() << "Banco: segmento ilegível ignorado (sessao" << sessaoId << ")";
                continue;
            }
            SegmentoTranscricao seg;
            seg.ts_ms      = q.value(0).toLongLong();
            seg.falante_id = q.value(1).toString();
            seg.texto      = *dec;
            lista.append(seg);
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
    q.exec();
    return q.next() ? q.value(0).toString() : QString{};
}

bool GerenciadorBanco::secureDeleteAtivo() const {
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("PRAGMA secure_delete");
    q.exec();
    return q.next() && q.value(0).toInt() != 0;
}

// ── AliasMap (ID-16) ──────────────────────────────────────────────────────────

bool GerenciadorBanco::salvarAlias(int sessaoId, const QString& falanteId,
                                   const QString& displayName) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen()) return false;

    auto encR = criptoDek_->criptografarTexto(displayName);
    // ID-237/118: cifra falhou → nunca gravar alias vazio (PII do falante perdida).
    if (!encR) {
        qWarning() << "Banco: falha ao cifrar alias — descartado (sessao" << sessaoId << ")";
        return false;
    }
    QByteArray enc = *encR;
    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO alias_map (sessao_id, falante_id, display_name_enc)"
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

    auto encR = criptoDek_->criptografarTexto(novoNome);
    if (!encR) {  // ID-237/118
        qWarning() << "Banco: falha ao cifrar alias (update) — descartado (sessao" << sessaoId << ")";
        return false;
    }
    QByteArray enc = *encR;
    QSqlQuery q(db);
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
            QString falanteId = q.value(0).toString();
            // ID-118: alias ilegível (DEK errada / BLOB corrompido) → pular (não inserir
            // "" mascarando corrupção). Alias vazio legítimo decifra OK → entra normalmente.
            auto displayName = criptoDek_->descriptografarTexto(q.value(1).toByteArray());
            if (!displayName) {
                qWarning() << "Banco: alias ilegível ignorado (sessao" << sessaoId << ")";
                continue;
            }
            mapa[falanteId] = *displayName;
        }
    }
    return mapa;
}
