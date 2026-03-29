#ifndef GERENCIADOR_MODELOS_HPP
#define GERENCIADOR_MODELOS_HPP

#include <QString>
#include <vector>
#include <memory>

/**
 * @brief Gerenciador de modelos Whisper
 * 
 * Responsabilidade única: Download e gerenciamento de modelos Whisper
 * 
 * Modelos suportados: tiny, base, small, medium, large-v3
 */
class GerenciadorModelos {
public:
    GerenciadorModelos();
    ~GerenciadorModelos();

    /**
     * @brief Lista modelos disponíveis para download
     * @return Lista de nomes de modelos
     */
    static std::vector<QString> listarModelosDisponiveis();

    /**
     * @brief Verifica se modelo está baixado
     * @param nomeModelo Nome do modelo (tiny, base, etc.)
     * @return true se já baixado
     */
    bool modeloDisponivel(const QString& nomeModelo) const;

    /**
     * @brief Inicia download do modelo
     * @param nomeModelo Nome do modelo
     * @param progresso Callback de progresso (0.0 a 1.0)
     * @return true se sucesso
     */
    bool baixarModelo(
        const QString& nomeModelo,
        std::function<void(float)> progresso = nullptr
    );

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

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // GERENCIADOR_MODELOS_HPP
