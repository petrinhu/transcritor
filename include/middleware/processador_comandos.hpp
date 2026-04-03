#ifndef PROCESSADOR_COMANDOS_HPP
#define PROCESSADOR_COMANDOS_HPP

#include <QString>
#include <QObject>
#include <QMap>

/**
 * @class ProcessadorComandos
 * @brief Identifica e executa comandos de voz estruturais no texto transcrito.
 * 
 * Camada: Middleware
 * Responsabilidade: Traduzir termos falados em caracteres de controle ou ações de UI.
 */
class ProcessadorComandos : public QObject {
    Q_OBJECT
public:
    explicit ProcessadorComandos(QObject* parent = nullptr);
    ~ProcessadorComandos() override = default;

    /**
     * @brief Processa o texto em busca de comandos.
     * @param texto Texto vindo do MotorWhisper.
     * @return Texto processado (com substituições) ou vazio se for um comando de ação pura.
     */
    QString processar(const QString& texto);

signals:
    void comandoLimparSolicitado();
    void comandoCopiarSolicitado();
    void comandoSalvarSolicitado();
    void pausarSolicitado();
    void continuarSolicitado();
    void apagarUltimaSolicitado();
    void ajudaSolicitada();

private:
    void inicializarDicionario();
    QString processarSecoes(const QString& texto);
    QString processarListas(const QString& texto);

    QMap<QString, QString> m_comandosEstruturais;
    bool m_emLista;
};

#endif // PROCESSADOR_COMANDOS_HPP
