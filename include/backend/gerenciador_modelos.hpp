#ifndef GERENCIADOR_MODELOS_HPP
#define GERENCIADOR_MODELOS_HPP

#include <QString>
#include <vector>
#include <memory>
#include <QObject>

/**
 * @class GerenciadorModelos
 * @brief Download e gerenciamento de modelos Whisper
 *
 * Camada: Backend
 * Responsabilidade: download com resume, retry, validação SHA-256,
 *                  throttle de bandwidth e armazenamento em ~/.config/
 *
 * Arquitetura:
 *  - Download via QNetworkAccessManager (async, thread principal)
 *  - Validação SHA-256 em thread separada (não bloqueia UI)
 *  - Arquivos .part para resume automático
 *  - Hashes locais salvos em .hashes para referência futura
 *
 * Modelos suportados (multilinguagem, melhores para PT-BR):
 *  tiny, base, small, medium, large-v3, ecapa-tdnn (diarização)
 */
class GerenciadorModelos : public QObject {
    Q_OBJECT

public:
    explicit GerenciadorModelos(QObject* parent = nullptr);
    ~GerenciadorModelos() override;

    // ===== Modelos =====
    [[nodiscard]] static std::vector<QString> listarModelosDisponiveis();
    [[nodiscard]] std::vector<QString> listarModelosBaixados() const;

    // ===== Estado do modelo =====
    [[nodiscard]] bool modeloDisponivel(const QString& nomeModelo) const;
    [[nodiscard]] QString caminhoModelo(const QString& nomeModelo) const;

    // ===== Download =====
    /**
     * @brief Inicia download de um modelo
     * @param nomeModelo Nome do modelo
     * @return true se download começou ou se já existe
     *
     * Comportamento:
     *  - Se modelo já existe e hash é válido → emite downloadConcluido imediatamente
     *  - Se existe .part → tenta resume (HTTP Range)
     *  - Se não existe → download completo com retry automático (10 tentativas)
     *  - Bandwidth limitado se configurado via setBandwidthLimit()
     */
    [[nodiscard]] bool baixarModelo(const QString& nomeModelo);

    /**
     * @brief Inicia download de um modelo a partir de URL customizada
     * @param nomeDestino Nome do arquivo destino (ex: "ggml-custom.bin")
     * @param urlCustomizada URL completa (HTTP/HTTPS/FTP)
     * @return true se download começou
     *
     * Sem validação de hash (não há referência para URLs customizadas).
     * Emite downloadConcluido ao terminar (sem validação pós-download).
     */
    [[nodiscard]] bool baixarModeloDeUrl(const QString& nomeDestino, const QString& urlCustomizada);

    /** @brief Cancela o download em progresso */
    void cancelarDownload();

    /** @brief Remove modelo do disco */
    [[nodiscard]] bool removerModelo(const QString& nomeModelo);

    // ===== Configurações de download =====
    /**
     * @brief Define limite de bandwidth (KB/s)
     * @param kbps 0 = ilimitado
     */
    void setBandwidthLimit(int kbps);

    [[nodiscard]] int getBandwidthLimit() const;

    [[nodiscard]] QString getDiretorioModelos() const;

signals:
    /** @brief Progresso do download (0.0 a 1.0) */
    void downloadProgresso(const QString& nomeModelo, float percentual);

    /** @brief Download finalizado com sucesso */
    void downloadConcluido(const QString& nomeModelo);

    /** @brief Download falhou após todas as tentativas */
    void downloadErro(const QString& nomeModelo, const QString& erro);

    /** @brief Validação SHA-256 iniciada (após download) */
    void validacaoIniciada(const QString& nomeModelo);

private:
    void iniciarRequest();
    void processarFimRequest();
    void validarEmThread(const QString& nomeModelo, const QString& caminho);

    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // GERENCIADOR_MODELOS_HPP
