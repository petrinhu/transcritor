#include "backend/gerenciador_banco.hpp"
// ID-157: headers concretos (e o OpenSSL transitivo) confinados ao .cpp.
#include "backend/derivador_argon2id.hpp"
#include "foundation/secure_memory.hpp" // ID-231: SecureString na borda Qt↔std
#include "utils/criptografia.hpp"
#include "utils/settings_keys.hpp" // ID-47: SK::kRetencaoDias
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileDevice>
#include <QSettings> // ID-47: política de retenção (expurgo automático no abrir)
#include <QVariant>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <utility> // ID-231: std::move da DEK SecureString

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
    : QObject(parent),
      connectionName_("transcritor_" + QString::number(reinterpret_cast<quintptr>(this)))
      // ID-157: duas instâncias concretas DISTINTAS criadas aqui (no .cpp) — KEK e DEK.
      ,
      criptoKek_(std::make_unique<Criptografia>()), criptoDek_(std::make_unique<Criptografia>())
      // ID-90: ownership duplo — cria DerivadorArgon2id próprio só se nenhum foi injetado.
      ,
      ownedDerivador_(derivador ? nullptr : std::make_unique<DerivadorArgon2id>()),
      derivador_(derivador ? derivador : ownedDerivador_.get()) {}

GerenciadorBanco::~GerenciadorBanco() {
    if (!kek_.isEmpty()) {
        OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
        kek_.clear();
    }
    {
        QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
        if (db.isValid() && db.isOpen())
            db.close();
    }
    QSqlDatabase::removeDatabase(connectionName_);
}

// ── Helpers privados ──────────────────────────────────────────────────────────

// ID-182: zera o buffer interno de uma QString que carregou material de chave
// (KEK/DEK em base64). `data()` força detach → garante que zeramos a cópia única
// que de fato será destruída; sem isso o base64 da chave fica residual no heap até
// a realocação do allocator. Espelha o OPENSSL_cleanse já aplicado aos QByteArray.
static void cleanseQString(QString& s) {
    if (s.isEmpty())
        return;
    QChar* raw = s.data(); // detach: zera a instância própria, não um buffer COW partilhado
    OPENSSL_cleanse(raw, static_cast<size_t>(s.size()) * sizeof(QChar));
    s.clear();
}

// ID-231: converte material de chave QString→SecureString na BORDA Qt↔std. Usa o UTF-8
// (base64 da KEK/DEK é ASCII puro, sem perda) e zera a UTF-8 temporária; a QString origem
// é responsabilidade do chamador (cleanseQString). O SecureString resultante se auto-zera.
static SecureString secureFromQString(const QString& s) {
    QByteArray utf8 = s.toUtf8();
    SecureString out(utf8.constData(), static_cast<size_t>(utf8.size()));
    if (!utf8.isEmpty())
        OPENSSL_cleanse(utf8.data(), static_cast<size_t>(utf8.size()));
    return out;
}

// ID-216: checa se uma coluna existe (p/ migração additive idempotente via ALTER).
static bool colunaExiste(QSqlDatabase& db, const QString& tabela, const QString& coluna) {
    QSqlQuery q(db);
    q.prepare(QString("PRAGMA table_info(%1)").arg(tabela));
    q.exec();
    while (q.next())
        if (q.value(1).toString() == coluna)
            return true;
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
    //
    // ID-228 — coluna `data` (timestamp ISO8601) em claro, por decisão técnica:
    //   -- data: timestamp ISO8601 em claro. Metadado técnico: permite expurgo automático
    //   -- por retenção (ID-47). Não contém PII direta. Documentado como aceito no RIPD.
    //   -- Risco residual: correlação temporal de consultas. Mitigação: expurgo por ID-47.
    // Cifrar quebraria o expurgo: a query usa datetime(data) sobre a coluna no SQL
    // (ver expurgarSessoesAntigas); um BLOB cifrado vira NULL em datetime() e nenhuma
    // sessão seria elegível — degradação silenciosa de garantia LGPD. Ver docs/RIPD_NOTAS.md.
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

    // Segmentos table — com audio_ref_enc (ID-26), duracao_ms (ID-373) e overlap (W-M2)
    QString sql3 = "CREATE TABLE IF NOT EXISTS segmentos ("
                   "id           INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "sessao_id    INTEGER NOT NULL,"
                   "timestamp_ms INTEGER NOT NULL,"
                   "falante      TEXT    NOT NULL,"
                   "texto_enc    BLOB    NOT NULL,"
                   "audio_ref_enc BLOB,"
                   "duracao_ms   INTEGER DEFAULT 0,"
                   "overlap      INTEGER NOT NULL DEFAULT 0,"
                   "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)";
    q.prepare(sql3);
    q.exec();

    // ID-373: migração additive p/ bancos criados antes da duração real da janela.
    // ALTER ADD COLUMN é no-op idempotente guardado por table_info (precedente ID-216).
    // Plaintext (não é PII — mesmo tratamento da coluna `falante`).
    if (!colunaExiste(db, "segmentos", "duracao_ms")) {
        QSqlQuery alt(db);
        alt.exec("ALTER TABLE segmentos ADD COLUMN duracao_ms INTEGER DEFAULT 0");
    }

    // W-M2: migração additive p/ bancos criados antes do flag de fala sobreposta.
    // ALTER ADD COLUMN é no-op idempotente guardado por table_info (precedente ID-216/373).
    // Plaintext (não é PII — mesmo tratamento das colunas `falante`/`duracao_ms`).
    if (!colunaExiste(db, "segmentos", "overlap")) {
        QSqlQuery alt(db);
        alt.exec("ALTER TABLE segmentos ADD COLUMN overlap INTEGER NOT NULL DEFAULT 0");
    }

    // Audit log table (ID-34) — trilha de conformidade LGPD.
    // INVARIANTE DE PRIVACIDADE: nenhuma coluna armazena PII. `detalhes` recebe apenas
    // metadados (IDs, contadores, política). Sem PII → não precisa de cifra (e cifrar
    // impediria consulta/ordenação por timestamp da própria trilha de auditoria).
    // sessao_id é nullable (NULL para operações não atreladas a sessão, ex.: BANCO_CRIADO);
    // SEM FK para sessoes: a trilha deve sobreviver à deleção da sessão que registrou
    // (o evento DELETAR_SESSAO referencia um id que, por design, não existe mais).
    QString sqlAudit = "CREATE TABLE IF NOT EXISTS audit_log ("
                       "id        INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "timestamp TEXT    NOT NULL DEFAULT (datetime('now','localtime')),"
                       "operacao  TEXT    NOT NULL,"
                       "sessao_id INTEGER,"
                       "detalhes  TEXT)";
    q.prepare(sqlAudit);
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
    if (q.exec() && q.next())
        return q.value(0).toString();
    return {};
}

// ── Audit log (ID-34) ──────────────────────────────────────────────────────────

void GerenciadorBanco::registrarAudit(const QString& operacao, int sessaoId,
                                      const QString& detalhes) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    // Best-effort: banco fechado/inválido não deve fazer a operação de negócio explodir.
    if (!db.isValid() || !db.isOpen()) {
        qWarning() << "Banco: audit_log não gravado (banco indisponível) op=" << operacao;
        return;
    }

    QSqlQuery q(db);
    // timestamp omitido de propósito → usa DEFAULT (datetime('now','localtime')) do schema.
    q.prepare("INSERT INTO audit_log (operacao, sessao_id, detalhes) VALUES (?, ?, ?)");
    q.addBindValue(operacao);
    // sessaoId <= 0 → NULL (operação sem sessão associada, ex.: BANCO_CRIADO).
    q.addBindValue(sessaoId > 0 ? QVariant(sessaoId) : QVariant());
    q.addBindValue(detalhes.isEmpty() ? QVariant() : detalhes);

    // ID-34: falha de gravação do audit NÃO é fatal — log e segue. A trilha de
    // auditoria é defense-in-depth; não pode reverter nem bloquear o negócio.
    if (!q.exec())
        qWarning() << "Banco: falha ao gravar audit_log (não fatal) op=" << operacao << ":"
                   << q.lastError().text();
}

QList<AuditEntry> GerenciadorBanco::listarAuditLog(int limiteRegistros) const {
    QList<AuditEntry> entradas;
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    // Não falível: banco indisponível → lista vazia (auditoria nunca derruba o chamador).
    if (!db.isValid() || !db.isOpen())
        return entradas;

    // Limite não-positivo seria SQL inválido; normaliza para o default de contrato.
    const int limite = limiteRegistros > 0 ? limiteRegistros : 100;

    QSqlQuery q(db);
    // Mais recentes primeiro: id desc empata o timestamp de mesma granularidade (segundo).
    // Limite via bind value — parameterized query, zero concatenação de inteiro no SQL.
    q.prepare("SELECT timestamp, operacao, sessao_id, detalhes FROM audit_log "
              "ORDER BY id DESC LIMIT ?");
    q.addBindValue(limite);
    if (!q.exec()) {
        qWarning() << "Banco: falha ao ler audit_log:" << q.lastError().text();
        return entradas;
    }
    while (q.next()) {
        AuditEntry e;
        e.timestamp = q.value(0).toString();
        e.operacao = q.value(1).toString();
        // sessao_id NULL → isNull() true → mantém o default -1 (operação sem sessão).
        e.sessaoId = q.value(2).isNull() ? -1 : q.value(2).toInt();
        e.detalhes = q.value(3).toString();
        entradas.append(e);
    }
    return entradas;
}

// ── IRepositorioSessao ────────────────────────────────────────────────────────

std::expected<void, ErroDb> GerenciadorBanco::abrirBanco(const QString& caminho,
                                                         const QString& senha) {
    // ID-172/118: senha vazia derivaria KEK determinística fraca; rejeitar antes de
    // qualquer I/O. SenhaVazia (não IoFalhou) diz ao chamador "exija uma senha".
    if (senha.trimmed().isEmpty()) {
        qCritical() << "Banco: senha vazia não permitida (fail-secure)";
        return std::unexpected(ErroDb::SenhaVazia);
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connectionName_);
    db.setDatabaseName(caminho);

    if (!db.open()) {
        qCritical() << "Banco: falha ao abrir" << caminho << ":" << db.lastError().text();
        return std::unexpected(ErroDb::IoFalhou);
    }

    // ID-211: o .db guarda PII cifrada + metadados de sessão. Restringir a 0600
    // (defense-in-depth: mesmo cifrado, não deve ser legível por outras contas
    // locais). Aplicado já no open() — antes do WAL existir; o -wal/-shm é tratado
    // após criarTabelas(), quando o modo WAL já materializou esses arquivos.
    QFile::setPermissions(caminho, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    QSqlQuery q(db);
    q.prepare("PRAGMA journal_mode=WAL");
    q.exec();
    q.prepare("PRAGMA foreign_keys=ON");
    q.exec();
    // ID-152: zera páginas liberadas em DELETE → PII cifrada não recuperável da free-list.
    q.prepare("PRAGMA secure_delete=ON");
    q.exec();
    criarTabelas();

    // ID-211: o WAL (-wal) e o shared-memory index (-shm) materializam ao ativar o
    // journal_mode=WAL e gravar as tabelas. Eles retêm PII cifrada antes do
    // checkpoint, então herdam a mesma restrição 0600 do arquivo principal.
    for (const QString& sufixo : {QStringLiteral("-wal"), QStringLiteral("-shm")}) {
        const QString p = caminho + sufixo;
        if (QFile::exists(p))
            QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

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
    // ID-172: o salt é o discriminante de "banco já inicializado" vs "banco genuinamente
    // novo". Um banco com salt persistido JÁ passou por uma abertura que derivou a KEK e
    // (no fluxo corrigido) gravou kek_check ATOMICAMENTE junto. Logo, salt-presente-MAS-
    // kek_check-ausente = estado inconsistente (corrupção/adulteração/legado pré-marcador)
    // → NÃO inicializar como novo (senão qualquer senha "adota" o arquivo). Capturamos o
    // estado ANTES de gravar o salt do banco novo, para o ramo de verificação abaixo.
    const bool bancoJaInicializado = !saltB64.isEmpty();
    if (bancoJaInicializado) {
        salt = QByteArray::fromBase64(saltB64.toLatin1());
    } else {
        // Banco novo: gerar salt e gravar com nome canônico
        salt.resize(16);
        // ID-236: entropia falha → salt previsível → KEK previsível. Fail-secure.
        if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), 16) != 1) {
            qCritical() << "Banco: RAND_bytes falhou ao gerar salt KDF — abortando (fail-secure)";
            db.close();
            return std::unexpected(ErroDb::IoFalhou); // entropia/I/O indisponível
        }
        inserirConfig(db, "kdf_salt", QString::fromLatin1(salt.toBase64()));
    }

    // ── Gravar metadados do KDF (Argon2id — CONTRACT.md §8.3) ─────────────────
    inserirConfig(db, "kdf_algorithm", "argon2id");
    inserirConfig(db, "argon2_m_cost", QString::number(DerivadorArgon2id::M_COST));
    inserirConfig(db, "argon2_t_cost", QString::number(DerivadorArgon2id::T_COST));
    inserirConfig(db, "argon2_p_cost", QString::number(DerivadorArgon2id::P_COST));

    // ── Derivar KEK via IDerivadorChave (injetável — ID-90) ──────────────────
    kek_ = derivador_->derivarChave(senha, salt);
    if (kek_.isEmpty()) {
        // KDF falhou (ex.: HKDF retornou buffer zerado, ver Criptografia): material de
        // chave inutilizável. CifraFalhou (não SenhaIncorreta — a senha pode estar certa).
        db.close();
        return std::unexpected(ErroDb::CifraFalhou);
    }
    // ID-182/231: a base64 da KEK é material de chave. Convertida para SecureString na
    // borda (secureFromQString) e passada por move a setChaveMestre — o SecureString
    // auto-zera. A QString origem (não auto-zerável) é zerada com cleanseQString.
    QString kekB64 = QString::fromLatin1(kek_.toBase64());
    criptoKek_->setChaveMestre(secureFromQString(kekB64));
    cleanseQString(kekB64);

    // ── Verificar/registrar kek_check ─────────────────────────────────────────
    // ID-172: o discriminante É bancoJaInicializado (presença de salt), NÃO a presença
    // do kek_check. Antes, "kek_check ausente" caía direto no ramo "criar marcador",
    // o que fazia QUALQUER senha inicializar — e adotar — um banco que já tinha salt
    // mas perdeu o marcador (corrupção/adulteração). Agora os três estados são distintos:
    //   (1) já inicializado + tem kek_check  → VERIFICAR a senha (como antes)
    //   (2) já inicializado + SEM  kek_check → REJEITAR (BancoSemMarcador) — fail-secure
    //   (3) genuinamente novo (sem salt)     → CRIAR o marcador IMEDIATAMENTE (item B)
    QString kekCheckB64 = lerConfig(db, "kek_check");

    auto descartarKek = [&]() { // higiene de chave em todos os ramos de saída por erro
        OPENSSL_cleanse(kek_.data(), static_cast<size_t>(kek_.size()));
        kek_.clear();
    };

    if (bancoJaInicializado) {
        // (2) Banco com salt mas SEM marcador → estado inconsistente. NÃO adotar.
        if (kekCheckB64.isEmpty()) {
            descartarKek();
            db.close();
            qCritical() << "Banco: kek_check AUSENTE em banco já inicializado (salt presente) — "
                           "acesso negado (estado inconsistente/adulterado, ID-172, fail-secure)";
            return std::unexpected(ErroDb::BancoSemMarcador);
        }
        // (1) Banco íntegro → verificar a senha contra o marcador.
        QByteArray check = QByteArray::fromBase64(kekCheckB64.toLatin1());
        auto decrypted = criptoKek_->descriptografarTexto(check);
        // ID-118: senha errada → descriptografarTexto = unexpected(AutenticacaoFalhou);
        // só passa se decifrou E o conteúdo bate. has_value()==false (tamper/chave errada)
        // cai aqui também → SenhaIncorreta diz "re-pedir a senha", não "banco corrompido".
        if (!decrypted || *decrypted != "TRANSCRITOR_OK") {
            descartarKek();
            db.close();
            qWarning() << "Banco: senha incorreta -- acesso negado";
            return std::unexpected(ErroDb::SenhaIncorreta);
        }
    } else {
        // (3) Banco GENUINAMENTE novo: grava o marcador AGORA — logo após a KEK ser
        // derivada e ANTES de qualquer operação de negócio (item B do ID-172). Ao fim
        // de abrirBanco, todo banco novo bem-sucedido tem kek_check persistido.
        auto kekCheck = criptoKek_->criptografarTexto("TRANSCRITOR_OK");
        // ID-237/118: cifra falhou → gravar kek_check vazio/ausente faria toda abertura
        // futura recair no estado inconsistente (2). Abortar — fail-secure.
        if (!kekCheck) {
            descartarKek();
            db.close();
            qCritical() << "Banco: falha ao gerar kek_check — abortando (fail-secure)";
            return std::unexpected(ErroDb::CifraFalhou);
        }
        inserirConfig(db, "kek_check", QString::fromLatin1(kekCheck->toBase64()));

        // ID-172: read-after-write — confirmar que o marcador FOI persistido antes de
        // declarar o banco utilizável. Se o INSERT falhou silenciosamente (disco cheio,
        // I/O), a próxima abertura veria salt-sem-marcador e cairia em BancoSemMarcador.
        // Falhar agora (e não criar um banco meio-inicializado) é fail-secure.
        if (lerConfig(db, "kek_check").isEmpty()) {
            descartarKek();
            db.close();
            qCritical() << "Banco: kek_check não persistiu após gravação (I/O?) — "
                           "abortando para não deixar banco meio-inicializado (ID-172)";
            return std::unexpected(ErroDb::IoFalhou);
        }
        // ID-34: banco recém-criado (primeira abertura). Registrar a criação na trilha.
        // Sem PII: apenas o algoritmo de KDF como metadado.
        registrarAudit("BANCO_CRIADO", -1, "kdf=argon2id");
    }

    qDebug() << "Banco: aberto em" << caminho << "(WAL, Argon2id KEK ativo)";

    // ── ID-47: expurgo de retenção LGPD ao abrir (retroativo, configurável) ───
    // Só roda se o usuário configurou kRetencaoDias > 0 (default 0 = desligado).
    // O banco já está plenamente operacional aqui (KEK validada); o expurgo é o
    // último passo. Falha de expurgo NÃO derruba a abertura — o banco abriu com
    // sucesso; o erro de retenção é logado e a próxima abertura tenta de novo.
    const int diasRetencao = QSettings().value(SK::kRetencaoDias, 0).toInt();
    if (diasRetencao > 0) {
        if (auto exp = expurgarSessoesAntigas(diasRetencao); !exp) {
            qWarning() << "Banco: expurgo de retenção LGPD falhou na abertura "
                          "(banco segue aberto); retenção:"
                       << diasRetencao << "dias";
        }
    }

    return {}; // sucesso (std::expected<void> com valor presente)
}

std::expected<void, ErroDb> GerenciadorBanco::salvarSessao(const QString& nomeSessao,
                                                           const QString& nomeMedico) {
    QByteArray dek(32, 0);
    auto limparDek = [&]() { OPENSSL_cleanse(dek.data(), static_cast<size_t>(dek.size())); };

    // ID-236: entropia falha → DEK previsível protegendo os segmentos. Fail-secure.
    if (RAND_bytes(reinterpret_cast<unsigned char*>(dek.data()), 32) != 1) {
        qCritical() << "Banco: RAND_bytes falhou ao gerar DEK — abortando (fail-secure)";
        limparDek();
        return std::unexpected(ErroDb::IoFalhou); // entropia indisponível
    }
    QString dekB64 = QString::fromLatin1(dek.toBase64());

    // ID-237/118: cifra falhou → gravar DEK/titulo/nome vazios seria perda total de
    // acesso (DEK) ou de PII. Abortar em qualquer falha de cifra (causa tipada no log).
    auto dekEncR = criptoKek_->criptografarTexto(dekB64);
    if (!dekEncR) {
        qCritical() << "Banco: falha ao cifrar DEK — abortando";
        limparDek();
        return std::unexpected(ErroDb::CifraFalhou);
    }
    QByteArray dekEnc = *dekEncR;

    // ID-216: título pode conter nome/identificação do paciente (dado de saúde) → cifrar com KEK.
    auto tituloEncR = criptoKek_->criptografarTexto(nomeSessao);
    if (!tituloEncR) {
        qCritical() << "Banco: falha ao cifrar titulo — abortando";
        limparDek();
        return std::unexpected(ErroDb::CifraFalhou);
    }
    QByteArray tituloEnc = *tituloEncR;

    // Criptografar nome médico (se fornecido)
    QByteArray nomeMedicoEnc;
    if (!nomeMedico.isEmpty()) {
        auto nomeMedicoEncR = criptoKek_->criptografarTexto(nomeMedico);
        if (!nomeMedicoEncR) {
            qCritical() << "Banco: falha ao cifrar nome do medico — abortando";
            limparDek();
            return std::unexpected(ErroDb::CifraFalhou);
        }
        nomeMedicoEnc = *nomeMedicoEncR;
    }

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    // titulo (plaintext, NOT NULL legado) gravado vazio; conteúdo real cifrado em titulo_enc.
    q.prepare("INSERT INTO sessoes (data, titulo, titulo_enc, dek_enc, nome_medico_enc)"
              " VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(
        QString::fromLatin1("")); // titulo plaintext vazio NÃO-nulo (satisfaz NOT NULL legado)
    q.addBindValue(tituloEnc);
    q.addBindValue(dekEnc);
    q.addBindValue(nomeMedicoEnc.isEmpty() ? QVariant() : nomeMedicoEnc);

    if (!q.exec()) {
        qWarning() << "Banco: falha ao salvar sessao:" << q.lastError().text();
        limparDek();
        return std::unexpected(ErroDb::IoFalhou);
    }

    currentSessaoId_ = q.lastInsertId().toInt();
    // ID-231: DEK em base64 → SecureString na borda; setChaveMestre recebe por move.
    criptoDek_->setChaveMestre(secureFromQString(dekB64));
    limparDek();
    cleanseQString(dekB64); // ID-182: base64 da DEK (QString) viveu todo o escopo — zerar

    // ID-34: trilha LGPD — só o id da sessão e a flag de presença do nome médico
    // (metadado booleano, NÃO o nome em si). nomeSessao/nomeMedico NUNCA entram aqui.
    registrarAudit("CRIAR_SESSAO", currentSessaoId_,
                   QString("com_medico=%1").arg(nomeMedico.isEmpty() ? "nao" : "sim"));
    return {};
}

std::expected<void, ErroDb> GerenciadorBanco::carregarSessao(int id) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("SELECT dek_enc FROM sessoes WHERE id = ?");
    q.addBindValue(id);

    // ID-118: distinguir "query falhou" (I/O) de "sessão não existe" (NaoEncontrado).
    // O exec falha → IoFalhou; exec OK mas sem linha → NaoEncontrado (id inexistente).
    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    if (!q.next())
        return std::unexpected(ErroDb::NaoEncontrado);

    // ID-118: DEK ilegível (senha/KEK errada, corrupção) → CifraFalhou. DEK válida nunca
    // é vazia (32 bytes em base64), então qualquer falha de decifra aqui é acesso negado.
    // ID-231: descriptografarTexto devolve SecureString — a DEK em base64 já é auto-zerável.
    auto dekB64 = criptoKek_->descriptografarTexto(q.value(0).toByteArray());
    if (!dekB64)
        return std::unexpected(ErroDb::CifraFalhou);

    currentSessaoId_ = id;
    // ID-231: repassa a DEK por move (SecureString→SecureString); o cleanse manual sai —
    // tanto *dekB64 quanto a cópia interna do adapter se auto-zeram na liberação.
    criptoDek_->setChaveMestre(std::move(*dekB64));
    return {};
}

std::expected<QStringList, ErroDb> GerenciadorBanco::listarSessoes() const {
    QStringList lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT id, data, titulo, titulo_enc FROM sessoes ORDER BY data DESC");
    // ID-118: falha de leitura (banco fechado/corrompido) → IoFalhou, distinto de
    // "sem sessões" (Ok com lista vazia). Vazio legítimo NUNCA é erro.
    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    while (q.next()) {
        // ID-216: titulo_enc cifrado com KEK; fallback p/ titulo plaintext (linhas legadas).
        // ID-118: se titulo_enc existe mas não decifra (corrupção/KEK errada), cai no
        // plaintext legado em vez de exibir lixo — listagem nunca é derrubada.
        QByteArray tituloEnc = q.value(3).toByteArray();
        QString titulo;
        if (tituloEnc.isEmpty()) {
            titulo = q.value(2).toString();
        } else if (auto dec = criptoKek_->descriptografarTexto(tituloEnc)) {
            // ID-231: borda SecureString→QString (modelo de domínio é QString). O
            // SecureString temporário `*dec` se auto-zera ao fim do escopo do while.
            titulo = QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
        } else {
            titulo = q.value(2).toString();
        }
        lista << QString("%1: %2 (%3)")
                     .arg(q.value(0).toInt())
                     .arg(titulo)
                     .arg(q.value(1).toString());
    }
    return lista; // Ok(lista) — pode ser vazia (banco sem sessões), e isso é sucesso
}

std::expected<void, ErroDb> GerenciadorBanco::deletarSessao(int id) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    QSqlQuery q(db);
    q.prepare("DELETE FROM sessoes WHERE id = ?");
    q.addBindValue(id);
    // CASCADE remove segmentos + alias_map; secure_delete zera as páginas.
    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    // ID-152: VACUUM reconstrói o arquivo, eliminando free-list/WAL remanescentes
    // que poderiam reter PII cifrada após o expurgo.
    // (deletarSessao NÃO abre transação explícita — VACUUM e wal_checkpoint exigem
    //  estar fora de transação ativa; o autocommit do DELETE acima já fechou.)
    QSqlQuery vac(db);
    vac.exec("VACUUM");
    // ID-173: em journal_mode=WAL, o DELETE+VACUUM escreve as páginas no arquivo -wal,
    // não no .db. secure_delete zera as páginas DENTRO do .db, mas o -wal retém a
    // imagem anterior (PII cifrada) até um checkpoint — que pode nunca ocorrer com
    // pouco volume. wal_checkpoint(TRUNCATE) aplica o WAL ao .db e trunca o -wal a 0,
    // fechando o vazamento de PII residual no journal.
    QSqlQuery wcp(db);
    // ID-34: registrar ANTES do wal_checkpoint para que o audit INSERT seja
    // incluído no TRUNCATE — caso contrário cria novo WAL após o truncate e
    // quebra tdd_deletarSessaoCheckpointWAL (ID-173).
    registrarAudit("DELETAR_SESSAO", id, QString());

    wcp.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    return {};
}

// ── Retenção de dados / expurgo administrativo (ID-47) ──────────────────────

std::expected<int, ErroDb> GerenciadorBanco::expurgarSessoesAntigas(int diasRetencao) {
    // diasRetencao <= 0 → retenção automática desligada (default do produto). No-op
    // explícito ANTES de qualquer I/O: 0 dias não significa "apagar tudo".
    if (diasRetencao <= 0)
        return 0;

    QSqlDatabase db = QSqlDatabase::database(connectionName_);

    // Seleciona apenas os ids elegíveis; a deleção real (com secure_delete+VACUUM)
    // é delegada a deletarSessao() por id — não há DELETE em massa aqui, pois o
    // VACUUM/checkpoint de cada deletarSessao garante o wipe criptográfico por sessão.
    //
    // Comparação de datas robusta a formato (ID-47): a coluna `data` é gravada com
    // Qt::ISODate (separador 'T', hora LOCAL, sem timezone). datetime('now', ...)
    // do SQLite usa espaço como separador e UTC por padrão. Para comparar maçãs com
    // maçãs: datetime(data) normaliza a coluna (parseia 'T' e espaço) e
    // datetime('now','localtime', ?) traz o corte para a MESMA hora local. O
    // modificador '-N days' vem via bind value (N é int validado > 0) — zero
    // concatenação de valor no SQL (parameterized query mesmo no argumento de datetime).
    QSqlQuery sel(db);
    sel.prepare("SELECT id FROM sessoes "
                "WHERE datetime(data) < datetime('now','localtime', ?)");
    sel.addBindValue(QString("-%1 days").arg(diasRetencao));

    // Falha da varredura → nada foi expurgado: unexpected (distinto de Ok(0) = "nada elegível").
    if (!sel.exec()) {
        qWarning() << "Banco: expurgo LGPD — varredura de sessões antigas falhou:"
                   << sel.lastError().text();
        return std::unexpected(ErroDb::IoFalhou);
    }

    QList<int> ids;
    while (sel.next())
        ids.append(sel.value(0).toInt());

    // Tolerância a falha parcial: acumula erro de uma sessão e segue nas demais.
    // O expurgo é best-effort por sessão — uma sessão presa não deve impedir o
    // expurgo das outras (minimização de dados não pode ficar refém de 1 registro).
    int deletadas = 0;
    for (int id : ids) {
        if (auto r = deletarSessao(id); r) {
            ++deletadas;
        } else {
            qWarning() << "Banco: expurgo LGPD — falha ao deletar sessão" << id
                       << "(continuando com as demais)";
        }
    }

    // PII de paciente NÃO entra no log: apenas a contagem e a política (dias).
    qInfo().noquote() << QString("expurgo LGPD: %1 sessões deletadas (retenção: %2 dias)")
                             .arg(deletadas)
                             .arg(diasRetencao);
    return deletadas;
}

// ── IRepositorioSegmentos (ID-26) ──────────────────────────────────────────

// W-M2: caminho de cifra+INSERT único, compartilhado por salvarSegmento() e
// substituirSegmentosSessao(). Não valida sessaoId nem abre transação — ver doc no header.
std::expected<void, ErroDb> GerenciadorBanco::inserirSegmentoCifrado(
    QSqlDatabase& db, int sessaoId, int64_t ts_ms, const QString& falanteId, const QString& texto,
    const QString& audioRefEnc, int64_t duracaoMs, bool overlap) {
    auto textoEncR = criptoDek_->criptografarTexto(texto);
    // ID-237/118: cifra falhou → gravar BLOB vazio seria perda silenciosa de PII
    // disfarçada de sucesso. (texto vazio legítimo gera IV+TAG, é sucesso, não cai aqui.)
    if (!textoEncR) {
        qWarning() << "Banco: falha ao cifrar segmento — descartado (sessao" << sessaoId << ")";
        return std::unexpected(ErroDb::CifraFalhou);
    }
    QByteArray textoEnc = *textoEncR;
    QByteArray audioRefEncBytes = audioRefEnc.isEmpty() ? QByteArray() : audioRefEnc.toLatin1();

    QSqlQuery q(db);
    q.prepare("INSERT INTO segmentos"
              " (sessao_id, timestamp_ms, falante, texto_enc, audio_ref_enc, duracao_ms, overlap)"
              " VALUES (?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(static_cast<qint64>(ts_ms));
    q.addBindValue(falanteId);
    q.addBindValue(textoEnc);
    q.addBindValue(audioRefEncBytes.isEmpty() ? QVariant() : audioRefEncBytes);
    q.addBindValue(static_cast<qint64>(duracaoMs));
    q.addBindValue(overlap ? 1 : 0);

    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    return {};
}

std::expected<void, ErroDb> GerenciadorBanco::salvarSegmento(int sessaoId, int64_t ts_ms,
                                                             const QString& falanteId,
                                                             const QString& texto,
                                                             const QString& audioRefEnc,
                                                             int64_t duracaoMs, bool overlap) {
    // ID-118: precondição de contrato (sessaoId > 0). SessaoInvalida distingue
    // "id fora de contrato" de "I/O falhou" — o chamador sabe que é bug de uso.
    if (sessaoId <= 0)
        return std::unexpected(ErroDb::SessaoInvalida);

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    return inserirSegmentoCifrado(db, sessaoId, ts_ms, falanteId, texto, audioRefEnc, duracaoMs,
                                  overlap);
}

// ── IRepositorioSegmentos: carregarSegmentos (ID-27) ──────────────────────────

std::expected<QVector<SegmentoTranscricao>, ErroDb>
GerenciadorBanco::carregarSegmentos(int sessaoId) {
    // confianca not persisted — always 0.0f on reload (not stored in segmentos table)
    QVector<SegmentoTranscricao> lista;
    QSqlQuery q(QSqlDatabase::database(connectionName_));
    q.prepare("SELECT timestamp_ms, falante, texto_enc, duracao_ms, overlap FROM segmentos"
              " WHERE sessao_id = ? ORDER BY timestamp_ms");
    q.addBindValue(sessaoId);

    // ID-118: falha de leitura → IoFalhou (distinto de "sessão sem segmentos" = Ok({})).
    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou); // QSqlQuery::exec — not shell exec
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
        seg.ts_ms = q.value(0).toLongLong();
        seg.falante_id = q.value(1).toString();
        // ID-231: borda SecureString→QString (SegmentoTranscricao::texto é QString).
        seg.texto = QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
        // ID-373: duracao_ms plaintext (não é PII); 0 para segmentos legados (coluna
        // DEFAULT 0, preenchida pela migração additive em criarTabelas()).
        seg.duracao_ms = q.value(3).toLongLong();
        // W-M2: overlap plaintext (mesmo tratamento de duracao_ms); false para
        // segmentos legados (coluna NOT NULL DEFAULT 0, migração additive).
        seg.overlap = q.value(4).toInt() != 0;
        lista.append(seg);
    }
    return lista; // Ok(lista) — vazio é sucesso (sessão sem segmentos)
}

// ── IRepositorioSegmentos: atualizarFalanteSegmento (R2-T3a) ──────────────────
//
// A diarização em LOTE (pós-stop) reescreve o falante PROVISÓRIO (kFalantePendente,
// gravado ao vivo) pelo rótulo do clustering global ("pessoa_x"). O `falante` é
// plaintext na tabela segmentos (não cifrado, contrato do salvarSegmento), então o
// UPDATE não exige a DEK — é uma escrita de metadado. Chave: (sessao_id, timestamp_ms).
std::expected<void, ErroDb> GerenciadorBanco::atualizarFalanteSegmento(int sessaoId, int64_t ts_ms,
                                                                       const QString& falanteId) {
    // ID-118: precondição de contrato (sessaoId > 0). Distingue id fora de contrato
    // de I/O falhou — espelha salvarSegmento.
    if (sessaoId <= 0)
        return std::unexpected(ErroDb::SessaoInvalida);

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen())
        return std::unexpected(ErroDb::BancoNaoAberto);

    QSqlQuery q(db);
    // Parameterized query (zero string concat) — falanteId é plaintext seguro, mas o
    // binding é a disciplina padrão do projeto contra SQLi.
    q.prepare("UPDATE segmentos SET falante = ? WHERE sessao_id = ? AND timestamp_ms = ?");
    q.addBindValue(falanteId);
    q.addBindValue(sessaoId);
    q.addBindValue(static_cast<qint64>(ts_ms));

    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou); // QSqlQuery::exec — not shell exec
    // numRowsAffected() == 0 NÃO é erro: o segmento pode não ter sido persistido
    // (backpressure) ou o ts_ms não casar exatamente — idempotente (sucesso vazio).
    return {};
}

// ── IRepositorioSegmentos: substituirSegmentosSessao (W-M2) ────────────────────
//
// A diarização em LOTE pode recomputar a segmentação INTEIRA (bordas de turno,
// merge de segmentos sobrepostos, `overlap` recalculado) em vez de reescrever só o
// `falante` (esse é o caso de atualizarFalanteSegmento). Aqui o conjunto completo
// é trocado: DELETE dos antigos + INSERT dos finais em UMA transação — nunca um
// estado parcial visível a outro leitor (falha no meio → rollback, originais intactos).
std::expected<void, ErroDb>
GerenciadorBanco::substituirSegmentosSessao(int sessaoId,
                                            const QVector<SegmentoTranscricao>& finais) {
    // ID-118: mesma precondição de contrato de salvarSegmento/atualizarFalanteSegmento.
    if (sessaoId <= 0)
        return std::unexpected(ErroDb::SessaoInvalida);

    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen())
        return std::unexpected(ErroDb::BancoNaoAberto);

    // Transação explícita: DELETE + N INSERTs tudo-ou-nada. secure_delete=ON (ID-152)
    // já zera as páginas liberadas pelo DELETE; VACUUM fica FORA daqui de propósito
    // (exige estar fora de transação — é responsabilidade de deletarSessao/expurgo,
    // não de uma substituição de conteúdo dentro da MESMA sessão).
    if (!db.transaction()) {
        qWarning() << "Banco: substituirSegmentosSessao — não foi possível abrir transação"
                   << "(sessao" << sessaoId << ")";
        return std::unexpected(ErroDb::IoFalhou);
    }

    QSqlQuery del(db);
    del.prepare("DELETE FROM segmentos WHERE sessao_id = ?");
    del.addBindValue(sessaoId);
    if (!del.exec()) {
        db.rollback();
        return std::unexpected(ErroDb::IoFalhou);
    }

    for (const SegmentoTranscricao& seg : finais) {
        // audio_ref_enc não faz parte do data model em memória (SegmentoTranscricao)
        // — mesmo padrão de kFalantePendente sendo reescrito por atualizarFalanteSegmento:
        // esta operação troca texto/falante/duração/overlap, não a referência de áudio.
        auto r = inserirSegmentoCifrado(db, sessaoId, seg.ts_ms, seg.falante_id, seg.texto,
                                        QString{}, seg.duracao_ms, seg.overlap);
        if (!r) {
            db.rollback();
            return r;
        }
    }

    if (!db.commit()) {
        db.rollback();
        return std::unexpected(ErroDb::IoFalhou);
    }
    return {};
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

std::expected<void, ErroDb> GerenciadorBanco::salvarAlias(int sessaoId, const QString& falanteId,
                                                          const QString& displayName) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen())
        return std::unexpected(ErroDb::BancoNaoAberto);

    auto encR = criptoDek_->criptografarTexto(displayName);
    // ID-237/118: cifra falhou → nunca gravar alias vazio (PII do falante perdida).
    if (!encR) {
        qWarning() << "Banco: falha ao cifrar alias — descartado (sessao" << sessaoId << ")";
        return std::unexpected(ErroDb::CifraFalhou);
    }
    QByteArray enc = *encR;
    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO alias_map (sessao_id, falante_id, display_name_enc)"
              " VALUES (?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(falanteId);
    q.addBindValue(enc);
    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    return {};
}

std::expected<void, ErroDb> GerenciadorBanco::atualizarAlias(int sessaoId, const QString& falanteId,
                                                             const QString& novoNome) {
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    if (!db.isOpen())
        return std::unexpected(ErroDb::BancoNaoAberto);

    auto encR = criptoDek_->criptografarTexto(novoNome);
    if (!encR) { // ID-237/118
        qWarning() << "Banco: falha ao cifrar alias (update) — descartado (sessao" << sessaoId
                   << ")";
        return std::unexpected(ErroDb::CifraFalhou);
    }
    QByteArray enc = *encR;
    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO alias_map (sessao_id, falante_id, display_name_enc)"
              " VALUES (?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(falanteId);
    q.addBindValue(enc);
    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    return {};
}

std::expected<QMap<QString, QString>, ErroDb> GerenciadorBanco::carregarAliasMap(int sessaoId) {
    QMap<QString, QString> mapa;
    QSqlDatabase db = QSqlDatabase::database(connectionName_);
    // ID-118: banco fechado é falha de leitura (BancoNaoAberto), distinta de "sessão
    // sem aliases" (Ok({})). Não confundir indisponibilidade com ausência de dados.
    if (!db.isOpen())
        return std::unexpected(ErroDb::BancoNaoAberto);

    QSqlQuery q(db);
    q.prepare("SELECT falante_id, display_name_enc FROM alias_map WHERE sessao_id = ?");
    q.addBindValue(sessaoId);

    if (!q.exec())
        return std::unexpected(ErroDb::IoFalhou);
    while (q.next()) {
        QString falanteId = q.value(0).toString();
        // ID-118: alias ilegível (DEK errada / BLOB corrompido) → pular (não inserir
        // "" mascarando corrupção). Alias vazio legítimo decifra OK → entra normalmente.
        auto displayName = criptoDek_->descriptografarTexto(q.value(1).toByteArray());
        if (!displayName) {
            qWarning() << "Banco: alias ilegível ignorado (sessao" << sessaoId << ")";
            continue;
        }
        // ID-231: borda SecureString→QString (alias map de domínio é QString).
        mapa[falanteId] =
            QString::fromUtf8(displayName->data(), static_cast<int>(displayName->size()));
    }
    return mapa; // Ok(mapa) — vazio é sucesso (sessão sem aliases)
}
