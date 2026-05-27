#pragma once

#include <QString>
#include <functional>
#include <memory>

/**
 * @brief Sistema de logging singleton
 *
 * Responsabilidade única: Logs estruturados para debug e auditoria
 *
 * IMPORTANTE: Nunca logar áudio ou dados sensíveis de pacientes
 *
 * LGPD (ID-151): toda mensagem passa por um anonimizador opcional antes de ir
 * para stderr/arquivo. O anonimizador é injetado de fora (DIP) — Utils não
 * conhece o AnonimizadorLGPD (Middleware). Default = identidade.
 */
class Logger {
public:
    static Logger& instancia();

    void info(const QString& mensagem);
    void debug(const QString& mensagem);
    void warning(const QString& mensagem);
    void error(const QString& mensagem);

    /// Injeta a função de anonimização (LGPD). nullptr restaura identidade.
    void definirAnonimizador(std::function<QString(const QString&)> fn);

private:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    
    void log(const QString& nivel, const QString& mensagem);
    
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

// Macros para facilitar
#define LOG_INFO(msg) Logger::instancia().info(msg)
#define LOG_DEBUG(msg) Logger::instancia().debug(msg)
#define LOG_WARNING(msg) Logger::instancia().warning(msg)
#define LOG_ERROR(msg) Logger::instancia().error(msg)

