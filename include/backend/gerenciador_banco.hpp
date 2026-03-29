#ifndef GERENCIADOR_BANCO_HPP
#define GERENCIADOR_BANCO_HPP

#include <QObject>
#include <QtSql/QSqlDatabase>
#include <memory>
#include <vector>
#include "utils/criptografia.hpp"

/**
 * @brief Gerenciador de Banco de Dados SQLite (Criptografado)
 * 
 * Camada: Backend
 * Responsabilidade: Persistência de sessões e transcrições (LGPD)
 */
class GerenciadorBanco : public QObject {
    Q_OBJECT

public:
    struct Sessao {
        int id;
        QString data;
        QString titulo;
        QString caminhoAudioEnc;
    };

    struct Segmento {
        int id;
        int sessaoId;
        int64_t timestampMs;
        QString falante;
        QString texto; // Será salvo criptografado
    };

    explicit GerenciadorBanco(QObject* parent = nullptr);
    ~GerenciadorBanco();

    bool inicializar(const QString& caminhoDb = "transcritor.db");

    // Sessões
    int criarSessao(const QString& titulo, const QString& caminhoAudioEnc = QString());
    std::vector<Sessao> listarSessoes();
    bool excluirSessao(int id);

    // Segmentos
    bool salvarSegmento(int sessaoId, int64_t ts, const QString& falante, const QString& texto);
    std::vector<Segmento> carregarSegmentos(int sessaoId);

private:
    void criarTabelas();
    
    QSqlDatabase db_;
    Criptografia cripto_;
};

#endif // GERENCIADOR_BANCO_HPP
