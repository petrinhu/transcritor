#ifndef GERENCIADOR_MODELOS_HPP
#define GERENCIADOR_MODELOS_HPP

#include <QString>
#include <vector>
#include <memory>
#include <QObject>
#include <functional>

/**
 * @brief Gerenciador de modelos Whisper
 * 
 * Responsabilidade única: Download e gerenciamento de modelos Whisper
 * 
 * Modelos suportados: tiny, base, small, medium, large-v3
 */
class GerenciadorModelos : public QObject {
    Q_OBJECT

public:
    explicit GerenciadorModelos(QObject* parent = nullptr);
    ~GerenciadorModelos() override;

    /**
     * @brief Lista modelos disponíveis para download
     * @return Lista de nomes de modelos
     */
    static std::vector<QString> listarModelosDisponiveis();

    /**
     * @brief Verifica se modelo está baixado e íntegro
     * @param nomeModelo Nome do modelo (tiny, base, etc.)
     * @return true se já baixado e hash válido
     */
    bool modeloDisponivel(const QString& nomeModelo) const;

    /**
     * @brief Inicia download do modelo
     * @param nomeModelo Nome do modelo
     * @return true se download iniciado com sucesso
     */
    bool baixarModelo(const QString& nomeModelo);

    /**
     * @brief Caminho do modelo
     * @param nomeModelo Nome do modelo
     * @return Caminho completo ou vazio se não existe
     */
    QString caminhoModelo(const QString& nomeModelo) const;

    /**
     * @brief Remove modelo baixado
     * @param nomeModelo Nome do modelo
     * @return true se sucesso
     */
    bool removerModelo(const QString& nomeModelo);

signals:
    /**
     * @brief Emitido durante o download
     * @param nomeModelo Nome do modelo sendo baixado
     * @param percentual 0.0 a 1.0
     */
    void downloadProgresso(const QString& nomeModelo, float percentual);

    /**
     * @brief Emitido quando o download termina com sucesso
     * @param nomeModelo Nome do modelo
     */
    void downloadConcluido(const QString& nomeModelo);

    /**
     * @brief Emitido quando o download falha
     * @param nomeModelo Nome do modelo
     * @param erro Mensagem de erro
     */
    void downloadErro(const QString& nomeModelo, const QString& erro);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // GERENCIADOR_MODELOS_HPP
