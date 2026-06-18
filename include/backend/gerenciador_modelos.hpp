#pragma once

#include "foundation/IDownloadModelos.hpp"
#include "foundation/IGerenciadorModelos.hpp"
#include <QJsonDocument>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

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
 *  tiny, base, small, medium, large-v3, diarizacao (CAM++ — diarização, ID-288/F5)
 */
// ID-155: herda de IDownloadModelos (QObject abstrato) em vez de QObject direto —
// Qt proíbe 2x QObject. Os sinais de download vêm da porta; o Frontend depende dela.
class GerenciadorModelos : public IDownloadModelos, public IGerenciadorModelos {
    Q_OBJECT

public:
    explicit GerenciadorModelos(QObject* parent = nullptr);
    ~GerenciadorModelos() override;

    // ===== Modelos =====
    /// Catálogo estático (fonte da verdade dos nomes de modelo). Usado por testes de
    /// backend e internamente. ID-184: renomeado de listarModelosDisponiveis() para
    /// liberar esse nome ao override virtual da porta IDownloadModelos (C++ proíbe
    /// membro static e não-static homônimos).
    [[nodiscard]] static std::vector<QString> catalogoModelos();

    /**
     * @brief Carrega o catálogo COMPLETO de engines STT (ID-137).
     *
     * Fonte da verdade do que a UI de configurações exibe: TODOS os engines do
     * catálogo (whisper, whisper-sherpa, diarizacao-sherpa) aparecem; os marcados
     * "installed": false são exibidos desativados (decisão do líder D3). Cada
     * engine traz idiomas, vramMinMB, descrição e a lista de modelos (id/url/
     * sha256/sizeMB).
     *
     * Estratégia de carga (fail-safe, ordem de preferência):
     *   1. Disco: <AppConfigLocation>/engines.json — permite override pelo usuário
     *      sem recompilar (ex.: marcar um engine como instalado após setup manual).
     *   2. Disco: ./config/engines.json relativo ao binário (modo desenvolvimento).
     *   3. Qt Resource embarcado: :/data/engines.json — sempre presente no binário.
     *
     * Estático e sem estado: não toca em pimpl_, pode ser chamado antes de
     * instanciar o gerenciador. JSON malformado em qualquer fonte é ignorado
     * (cai para a próxima); retorna QJsonDocument nulo só se NENHUMA fonte valer.
     *
     * @return QJsonDocument com objeto raiz {"engines": [...]} ou nulo se falhar.
     */
    [[nodiscard]] static QJsonDocument carregarCatalogo();

    /// IDownloadModelos: catálogo como QStringList (consumido pela ModelPage via porta).
    /// Delega a catalogoModelos() — DIP sem furar o tipo concreto na UI (ID-184).
    [[nodiscard]] QStringList listarModelosDisponiveis() const override;

    [[nodiscard]] std::vector<QString> listarModelosBaixados() const;

    // ===== Estado do modelo (IGerenciadorModelos) =====
    [[nodiscard]] bool modeloDisponivel(const QString& nomeModelo) const override;
    [[nodiscard]] QString caminhoModelo(const QString& nomeModelo) const override;

    /// ID-289: presença LEVE (arquivo final existe e não-vazio), SEM hash.
    /// Override da porta IDownloadModelos — pré-detecção rápida no SetupWizard.
    [[nodiscard]] bool modeloPresente(const QString& nomeModelo) const override;

    /**
     * @brief Resultado da verificação de integridade pré-carga de um modelo.
     * @see verificarIntegridadePreCarga (ID-178).
     */
    enum class IntegridadeModelo {
        Verificada,     ///< Hash pinado/local confere com o arquivo no disco.
        SemReferencia,  ///< Não há hash pinado nem local (ex.: modelo customizado via URL). Avisa,
                        ///< não trava.
        HashDivergente, ///< Existe hash de referência mas o arquivo NÃO bate
                        ///< (corrupção/adulteração).
        ArquivoAusente  ///< O arquivo do modelo não existe no disco.
    };

    /**
     * @brief Verifica a integridade de um modelo ANTES de entregá-lo a um engine
     *        (MotorWhisper/MotorSherpaWhisper) para carga (ID-178 — CWE-494/CWE-345).
     *
     * NÃO bloqueia por si só: retorna o veredito para o composition root decidir.
     * Política recomendada (ver gerenciador_modelos.cpp):
     *   - Verificada     → carregar normalmente.
     *   - SemReferencia  → AVISAR (qWarning) e permitir (modelo customizado/sem pin).
     *   - HashDivergente → AVISAR forte; integridade comprometida (não é só desatualização).
     *   - ArquivoAusente → erro (baixar antes).
     *
     * Distinto de ModelChecksum::validar(), que é fail-secure puro (sem hash = recusa):
     * aqui a ausência de pin oficial é um aviso, não um gate, pois o usuário pode ter
     * baixado uma versão diferente via URL — o sistema avisa, não trava.
     */
    [[nodiscard]] IntegridadeModelo verificarIntegridadePreCarga(const QString& nomeModelo) const;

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
    [[nodiscard]] std::expected<void, ErroModelo> baixarModelo(const QString& nomeModelo) override;

    /**
     * @brief Inicia download de um modelo a partir de URL customizada
     * @param nomeDestino Nome do arquivo destino (ex: "ggml-custom.bin")
     * @param urlCustomizada URL completa (HTTP/HTTPS/FTP)
     * @return true se download começou
     *
     * Sem validação de hash (não há referência para URLs customizadas).
     * Emite downloadConcluido ao terminar (sem validação pós-download).
     */
    [[nodiscard]] std::expected<void, ErroModelo>
    baixarModeloDeUrl(const QString& nomeDestino, const QString& urlCustomizada) override;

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

    [[nodiscard]] const QString& getDiretorioModelos() const;

signals:
    // ID-155: downloadProgresso/Concluido/Erro herdados de IDownloadModelos.

    /** @brief Validação SHA-256 iniciada (após download) */
    void validacaoIniciada(const QString& nomeModelo);

private:
    void iniciarRequest();
    void processarFimRequest();
    void validarEmThread(const QString& nomeModelo, const QString& caminho);

    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
