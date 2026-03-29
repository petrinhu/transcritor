#include "backend/gerenciador_banco.hpp"
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QDateTime>
#include <QDebug>
#include <QStandardPaths>
#include <QDir>

GerenciadorBanco::GerenciadorBanco(QObject* parent) : QObject(parent) {
}

GerenciadorBanco::~GerenciadorBanco() {
    if (db_.isOpen()) db_.close();
}

bool GerenciadorBanco::inicializar(const QString& nomeDb) {
    // Local padrão: ~/.local/share/transcritor/ (Linux)
    QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(path);
    QString dbPath = path + QDir::separator() + nomeDb;

    db_ = QSqlDatabase::addDatabase("QSQLITE");
    db_.setDatabaseName(dbPath);

    if (!db_.open()) {
        qCritical() << "Banco: Falha ao abrir SQLite em" << dbPath << ":" << db_.lastError().text();
        return false;
    }

    qDebug() << "Banco: SQLite inicializado em" << dbPath;
    criarTabelas();
    return true;
}

void GerenciadorBanco::criarTabelas() {
    QSqlQuery q;
    
    // Tabela de Sessões
    if (!q.exec("CREATE TABLE IF NOT EXISTS sessoes ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "data TEXT,"
                "titulo TEXT,"
                "audio_path_enc TEXT)")) {
        qWarning() << "Banco: Erro ao criar tabela sessoes:" << q.lastError().text();
    }

    // Tabela de Segmentos (texto salvo como BLOB para conter dados criptografados)
    if (!q.exec("CREATE TABLE IF NOT EXISTS segmentos ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "sessao_id INTEGER,"
                "timestamp_ms INTEGER,"
                "falante TEXT,"
                "texto_enc BLOB,"
                "FOREIGN KEY(sessao_id) REFERENCES sessoes(id) ON DELETE CASCADE)")) {
        qWarning() << "Banco: Erro ao criar tabela segmentos:" << q.lastError().text();
    }
}

int GerenciadorBanco::criarSessao(const QString& titulo, const QString& caminhoAudioEnc) {
    QSqlQuery q;
    q.prepare("INSERT INTO sessoes (data, titulo, audio_path_enc) VALUES (?, ?, ?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    q.addBindValue(titulo);
    q.addBindValue(caminhoAudioEnc);
    
    if (q.exec()) {
        return q.lastInsertId().toInt();
    }
    return -1;
}

std::vector<GerenciadorBanco::Sessao> GerenciadorBanco::listarSessoes() {
    std::vector<Sessao> lista;
    QSqlQuery q("SELECT id, data, titulo, audio_path_enc FROM sessoes ORDER BY data DESC");
    while (q.next()) {
        lista.push_back({q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString()});
    }
    return lista;
}

bool GerenciadorBanco::salvarSegmento(int sessaoId, int64_t ts, const QString& falante, const QString& texto) {
    QByteArray enc = cripto_.criptografarTexto(texto);
    
    QSqlQuery q;
    q.prepare("INSERT INTO segmentos (sessao_id, timestamp_ms, falante, texto_enc) VALUES (?, ?, ?, ?)");
    q.addBindValue(sessaoId);
    q.addBindValue(static_cast<qint64>(ts));
    q.addBindValue(falante);
    q.addBindValue(enc);
    
    return q.exec();
}

std::vector<GerenciadorBanco::Segmento> GerenciadorBanco::carregarSegmentos(int sessaoId) {
    std::vector<Segmento> lista;
    QSqlQuery q;
    q.prepare("SELECT id, timestamp_ms, falante, texto_enc FROM segmentos WHERE sessao_id = ? ORDER BY timestamp_ms");
    q.addBindValue(sessaoId);
    
    if (q.exec()) {
        while (q.next()) {
            QByteArray enc = q.value(3).toByteArray();
            QString texto = cripto_.descriptografarTexto(enc);
            lista.push_back({q.value(0).toInt(), sessaoId, q.value(1).toLongLong(), q.value(2).toString(), texto});
        }
    }
    return lista;
}

bool GerenciadorBanco::excluirSessao(int id) {
    QSqlQuery q;
    q.prepare("DELETE FROM sessoes WHERE id = ?");
    q.addBindValue(id);
    return q.exec();
}
