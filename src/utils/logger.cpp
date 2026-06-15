#include "utils/logger.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <cstdio>
#include <mutex>

/**
 * @file logger.cpp
 * @brief Sistema de logging da aplicação
 *
 * Camada: Utils
 * Responsabilidade: Logs estruturados (sem áudio por segurança)
 *
 * Não usa qInfo/qDebug internamente: um qInstallMessageHandler (ID-151) roteia
 * mensagens Qt para cá, então logar via qXxx aqui causaria recursão infinita.
 * A saída de console vai direto para stderr via fputs.
 */

struct Logger::Impl {
    QString arquivoLog;
    QFile arquivo;
    bool logParaArquivo = true;
    std::function<QString(const QString&)> anonimizador; // vazio = identidade
    std::mutex mutex;                                    // serializa escrita multi-thread
};

Logger::Logger() : pimpl_(std::make_unique<Impl>()) {
    // Path configurável por ambiente (sandbox/testes); default no config do usuário.
    QString envPath = qEnvironmentVariable("TRANSCRITOR_LOG_PATH");
    if (!envPath.isEmpty()) {
        pimpl_->arquivoLog = envPath;
    } else {
        QString configDir = QDir::homePath() + "/.config/voice-medical-transcriber";
        QDir().mkpath(configDir);
        pimpl_->arquivoLog = configDir + "/transcritor.log";
    }

    // ID-151 (bug): QFile precisa de setFileName, senão open() falha silenciosamente.
    pimpl_->arquivo.setFileName(pimpl_->arquivoLog);
    pimpl_->logParaArquivo = true;
}

Logger::~Logger() = default;

Logger& Logger::instancia() {
    static Logger logger;
    return logger;
}

void Logger::definirAnonimizador(std::function<QString(const QString&)> fn) {
    std::lock_guard<std::mutex> lock(pimpl_->mutex);
    pimpl_->anonimizador = std::move(fn);
}

void Logger::info(const QString& mensagem) {
    log("INFO", mensagem);
}
void Logger::debug(const QString& mensagem) {
    log("DEBUG", mensagem);
}
void Logger::warning(const QString& mensagem) {
    log("WARNING", mensagem);
}
void Logger::error(const QString& mensagem) {
    log("ERROR", mensagem);
}

void Logger::log(const QString& nivel, const QString& mensagem) {
    std::lock_guard<std::mutex> lock(pimpl_->mutex);

    // LGPD: anonimiza ANTES de qualquer saída (stderr é capturado pelo journald).
    const QString msg = pimpl_->anonimizador ? pimpl_->anonimizador(mensagem) : mensagem;

    const QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    const QString linha = QString("[%1] [%2] %3").arg(timestamp, nivel, msg);

    // Console direto (sem qXxx, evita recursão com o message handler).
    std::fputs(linha.toLocal8Bit().constData(), stderr);
    std::fputc('\n', stderr);

    if (pimpl_->logParaArquivo) {
        if (pimpl_->arquivo.open(QIODevice::WriteOnly | QIODevice::Append)) {
            // ID-211: log contém PII anonimizada + metadados clínicos. Restringir a
            // 0600 (somente dono lê/escreve) — em multiusuário, o default 0644 vazaria
            // o conteúdo para qualquer conta local. Reaplicado a cada open() para
            // corrigir também arquivos criados por versões anteriores com 0644.
            pimpl_->arquivo.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            QTextStream(&pimpl_->arquivo) << linha << "\n";
            pimpl_->arquivo.close();
        }
    }
}
