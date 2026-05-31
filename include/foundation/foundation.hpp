#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IAliasMapCache.hpp"
#include "foundation/IGerenciadorModelos.hpp"
#include "foundation/IEngineFactory.hpp"
#include "foundation/IProcessadorVAD.hpp"    // ID-229: estágio de pipeline injetável
#include "foundation/ISupressorRuido.hpp"    // ID-229: estágio de pipeline injetável
#include "foundation/IFoundation.hpp"
#include "foundation/segmento_transcricao.hpp"
#include <QObject>
#include <QVector>
#include <QMap>
#include <memory>
#include <vector>
#include <QString>

class IProcessadorComandos; // ID-183: porta só-sinais (ADR-0001)

/**
 * @class Foundation
 * @brief Orquestrador central — depende exclusivamente de abstrações (DIP).
 *
 * Camada: Foundation (Core)
 * Responsabilidade: Coordenar o pipeline de áudio → STT → diarização → texto.
 *
 * Construtor de produção: Foundation(parent) — cria concretos internamente.
 * Construtor de teste:    Foundation(motor, diarizacao, capturador, parent)
 *                         — aceita mocks para ATDD sem hardware.
 */
class Foundation : public IFoundation {
    Q_OBJECT

public:
    /** Construtor de produção — cria os adapters concretos em inicializar(). */
    explicit Foundation(QObject* parent = nullptr);

    /** Construtor de teste — recebe mocks via DI para ATDD sem hardware. */
    Foundation(
        std::unique_ptr<IMotorTranscricao> motor,
        std::unique_ptr<IMotorDiarizacao>  diarizacao,
        std::unique_ptr<IAudioCaptura>     capturador,
        std::unique_ptr<ICriptografia>     cripto = nullptr,
        QObject* parent = nullptr);

    ~Foundation() override;

    // Controle de Fluxo (IFoundation)
    bool inicializar()    override;

    /**
     * ID-232: overload com injeção de dependências por parâmetro.
     *
     * Elimina o acoplamento temporal dos setters mutáveis (a ordem errada de
     * setEngineFactory/setRepositorioSegmentos/setAliasCache deixava de ser
     * detectável em compile-time). Aqui o tipo da assinatura força o wiring
     * completo em uma única chamada.
     *
     * repo/aliasCache podem ser nullptr quando o banco ainda não foi aberto no
     * momento da inicialização (composition root abre o banco depois) — nesse
     * caso o wiring de persistência é completado posteriormente.
     */
    bool inicializar(IEngineFactory* factory,
                     IRepositorioSegmentos* repo,
                     IAliasMapCache* aliasCache);

    /**
     * ID-229: overload com injeção também dos estágios de pipeline (DIP).
     *
     * Elimina a criação de Middleware concreto (ProcessadorVAD/SupressorRuido)
     * dentro da Foundation. vad/supressor == nullptr → a Foundation cria os
     * concretos próprios (self-owned), preservando o caminho de produção.
     * Quando injetados, são raw não-owning (ownership no composition root/teste).
     */
    bool inicializar(IEngineFactory* factory,
                     IRepositorioSegmentos* repo,
                     IAliasMapCache* aliasCache,
                     IProcessadorVAD* vad,
                     ISupressorRuido* supressor);

    bool iniciarSessao()  override;
    void pararSessao()    override;
    bool estaAtiva() const override;

    // Acessores — retornam ponteiros de interface (DIP)
    IMotorTranscricao*   motor()              const; // fora da IFoundation — não consumido pela UI
    IMotorDiarizacao*    diarizacao()         const override;
    IAudioCaptura*       capturador()         const override;
    IGerenciadorModelos* gerenciadorModelos() const override;
    IProcessadorComandos* comandos()          const override; // ID-183: porta só-sinais

    // Setters de ports — wiring de composição (fora da IFoundation; só composition root)
    // ID-232: depreciados em favor do overload inicializar(factory, repo, alias) — o
    // overload os usa internamente; só o uso EXTERNO direto fica desencorajado (o
    // acoplamento temporal entre eles e inicializar() não é checável por tipo).
    [[deprecated("Use inicializar(factory, repo, alias) — ID-232")]]
    void setEngineFactory(IEngineFactory* factory);
    [[deprecated("Use inicializar(factory, repo, alias) — ID-232")]]
    void setRepositorioSegmentos(IRepositorioSegmentos* repo);
    [[deprecated("Use inicializar(factory, repo, alias) — ID-232")]]
    void setAliasCache(IAliasMapCache* cache);

    // Carregar sessão existente e emitir sessaoCarregada
    void carregarSessao(int sessaoId) override;

    // ID-150: define sessão ativa para persistência de segmentos
    void definirSessaoAtual(int sessaoId) override;

    // Status e Telemetria
    QString infoHardware() const override;

public slots:
    // ID-18+19: Registrar embedding do médico após DoctorLock calibração
    void registrarMedico(float threshold, const std::vector<float>& embedding) override;

private slots:
    void processarAudio(const std::vector<int16_t>& amostras);

signals:
    // ID-158: novaTranscricao/falanteAtivoAlterado/ajudaSolicitada/sessaoCarregada
    // herdados de IFoundation. Estes dois permanecem no concreto (sem consumidor hoje).
    void statusAlterado(const QString& status);
    void erroOcorrido(const QString& mensagem);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

