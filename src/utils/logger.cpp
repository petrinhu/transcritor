#include "utils/logger.hpp"
#include <QDateTime>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QDebug>

/**
 * @file logger.cpp
 * @brief Sistema de logging da aplicação
 * 
 * Camada: Utils
 * Responsabilidade: Logs estruturados (sem áudio por segurança)
 */

struct Logger::Impl {
    QString arquivoLog;
    QFile arquivo;
    bool logParaArquivo;
};

Logger::Logger() : pimpl_(std::make_unique<Impl>()) {
    // Configura caminho do log
    QString configDir = QDir::homePath() + "/.config/voice-medical-transcriber";
    QDir().mkpath(configDir);
    
    pimpl_->arquivoLog = configDir + "/transcritor.log";
    pimpl_->logParaArquivo = true;
}

Logger::~Logger() = default;

Logger& Logger::instancia() {
    static Logger logger;
    return logger;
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
    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    QString linha = QString("[%1] [%2] %3").arg(timestamp, nivel, mensagem);
    
    // Sempre loga para stderr
    qInfo() << linha;
    
    // Loga para arquivo se configurado
    if (pimpl_->logParaArquivo) {
        if (pimpl_->arquivo.open(QIODevice::WriteOnly | QIODevice::Append)) {
            QTextStream(&pimpl_->arquivo) << linha << "\n";
            pimpl_->arquivo.close();
        }
    }
}
