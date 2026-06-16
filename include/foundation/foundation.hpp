#pragma once

#include "foundation/IAliasMapCache.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/IEngineFactory.hpp"
#include "foundation/IFoundation.hpp"
#include "foundation/IGerenciadorModelos.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IProcessadorVAD.hpp" // ID-229: estágio de pipeline injetável
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/ISupressorRuido.hpp" // ID-229: estágio de pipeline injetável
#include "foundation/segmento_transcricao.hpp"
#include <QMap>
#include <QObject>
#include <QString>
#include <QVector>
#include <memory>
#include <vector>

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
    Foundation(std::unique_ptr<IMotorTranscricao> motor,
               std::unique_ptr<IMotorDiarizacao> diarizacao,
               std::unique_ptr<IAudioCaptura> capturador,
               std::unique_ptr<ICriptografia> cripto = nullptr, QObject* parent = nullptr);

    ~Foundation() override;

    // Controle de Fluxo (IFoundation)
    bool inicializar() override;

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
    bool inicializar(IEngineFactory* factory, IRepositorioSegmentos* repo,
                     IAliasMapCache* aliasCache);

    /**
     * ID-229: overload com injeção também dos estágios de pipeline (DIP).
     *
     * Elimina a criação de Middleware concreto (ProcessadorVAD/SupressorRuido)
     * dentro da Foundation. vad/supressor == nullptr → a Foundation cria os
     * concretos próprios (self-owned), preservando o caminho de produção.
     * Quando injetados, são raw não-owning (ownership no composition root/teste).
     */
    bool inicializar(IEngineFactory* factory, IRepositorioSegmentos* repo,
                     IAliasMapCache* aliasCache, IProcessadorVAD* vad, ISupressorRuido* supressor);

    bool iniciarSessao() override;
    void pararSessao() override;
    bool estaAtiva() const override;

    // Acessores — retornam ponteiros de interface (DIP)
    IMotorTranscricao* motor() const; // fora da IFoundation — não consumido pela UI
    IMotorDiarizacao* diarizacao() const override;
    IAudioCaptura* capturador() const override;
    IGerenciadorModelos* gerenciadorModelos() const override;
    IProcessadorComandos* comandos() const override; // ID-183: porta só-sinais

    // ID-293c: gestão nominal de falantes (delega ao motor pyannote via dynamic_cast).
    void fundirFalantes(const QString& origem, const QString& destino) override;
    void removerFalante(const QString& id) override;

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

    // ID-306: ajuste GPU pré-gravação (a UI consulta antes de iniciar a captura).
    int modeloSelecionadoMb() const override;
    int vramTotalMb() const override;
    int vramDisponivelMb() const override;
    void forcarCpuNaProximaCarga(bool ativo) override;

    // ── ID-322 / R1.5: política de chunking VAD-driven (pura, testável) ─────────
    //
    // Decide se a janela de PCM acumulada deve ser despachada AGORA ao motor STT.
    // Substitui o gate de 3 s por relógio (causa-raiz C1: cortava no meio de
    // palavras, destruindo o contexto do Whisper, treinado em janelas de até 30 s).
    //
    // Regra (em ordem):
    //  1. duracaoBufferMs >= tetoMs        → despacha (teto duro ~30 s);
    //  2. houveFala && silencioFinalMs >= silencioFimFalaMs → despacha (FIM DE FALA);
    //  3. caso contrário                   → acumula (fala em curso, ou silêncio
    //                                        puro sob o teto).
    //
    // Pura (sem estado/IO) e estática → unit-testável sem o pipeline nem threads. A
    // política é a parte arriscada; teto e silêncio sustentado são calibração clínica
    // (fala médica é pausada). Os PARÂMETROS de entrada (houveFala, silencioFinalMs)
    // são derivados em processarAudio de forma O(1) por bloco (flag de fala acumulada
    // + VAD sobre a CAUDA do buffer), evitando reprocessar o buffer inteiro a cada
    // bloco de captura (que seria O(n²)). Documentada como ponto de teste, no espírito
    // de computarFbankParaTeste (ID-288).
    //
    // @param houveFala         Houve fala em ALGUM ponto do buffer acumulado?
    // @param silencioFinalMs   Silêncio contíguo no FIM do buffer, em ms.
    // @param duracaoBufferMs   Duração total do PCM acumulado, em ms.
    // @param silencioFimFalaMs Silêncio sustentado que conta como fim de fala (~250-300).
    // @param tetoMs            Teto duro de acúmulo, em ms (~30000).
    // @return true = despachar a janela agora; false = continuar acumulando.
    [[nodiscard]] static bool deveDespacharJanela(bool houveFala, int64_t silencioFinalMs,
                                                  int64_t duracaoBufferMs,
                                                  int64_t silencioFimFalaMs, int64_t tetoMs);

public slots:
    // ID-18+19: Registrar embedding do médico após DoctorLock calibração
    void registrarMedico(float threshold, const std::vector<float>& embedding) override;

private slots:
    void processarAudio(const std::vector<int16_t>& amostras);

private:
    // ── ID-186: submétodos extraídos de processarAudio (refactor sem mudança de
    // comportamento). processarAudio passa a ser orquestrador: converte → acumula
    // → quando o buffer atinge o limiar, despacha processarBufferCompleto ao worker.

    /**
     * Converte PCM int16 → float normalizado em [-1, 1).
     *
     * @note PCM de voz é dado biométrico/LGPD. O resultado é tratado como tal
     *       pelos chamadores (sob SecureBuffer/cleanse).
     */
    std::vector<float> converterParaFloat(const std::vector<int16_t>& amostras) const;

    /**
     * Acumula `novos` no `buffer` in-place (append). O limiar de despacho (3s @
     * 16kHz) é avaliado pelo chamador em processarAudio.
     */
    void adicionarAoBuffer(std::vector<float>& buffer, const std::vector<float>& novos) const;

    /**
     * Corpo do worker QtConcurrent: VAD → STT → diarização → emit + persistência.
     *
     * ID-13 (ADR-0004): recebe um IAudioFrame por valor (move). O pcm é SecureVec
     * (ZeroingAllocator) — zerado ao fim do processamento por TIPO, no caminho normal
     * E em exceção (RAII). Executa em thread de worker; o emit e a persistência são
     * reenfileirados na thread do objeto (QueuedConnection).
     */
    void processarBufferCompleto(IAudioFrame frame);

signals:
    // ID-158: novaTranscricao/falanteAtivoAlterado/ajudaSolicitada/sessaoCarregada
    // herdados de IFoundation. Estes dois permanecem no concreto (sem consumidor hoje).
    void statusAlterado(const QString& status);
    void erroOcorrido(const QString& mensagem);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
