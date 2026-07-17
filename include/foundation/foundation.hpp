#pragma once

#include "foundation/IAliasMapCache.hpp"
#include "foundation/IAnalisadorPosSessao.hpp" // W-M2: porta de análise pós-sessão (sidecar)
#include "foundation/IAudioCaptura.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/IDiarizadorLote.hpp" // R2-T3a: diarização em LOTE pós-stop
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
    // W-M3 T4: expõe o analisador pós-sessão (sidecar) para o composition root
    // injetar no DoctorLock (modo "enroll" do médico) — espelha capturador() acima.
    // Fora da IFoundation: wiring interno, não é consumido pela UI genérica.
    IAnalisadorPosSessao* analisadorPosSessao() const;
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

    /**
     * R2-T3a: injeta o diarizador em LOTE (DIP). nullptr → inicializar() cria o
     * MotorDiarizacaoSherpa concreto (path de produção). Injetado = raw não-owning
     * (ownership no composition root/teste — permite um FakeDiarizadorLote nos testes).
     *
     * Chamar ANTES de inicializar() (o fallback de produção só é criado se não houver
     * um injetado). Fora da IFoundation: é wiring de composição, não API de UI.
     */
    void setDiarizadorLote(IDiarizadorLote* diarizador);

    /**
     * W-M2 BLOCO 3: injeta o analisador pós-sessão (sidecar Python whisperX+pyannote).
     * nullptr → inicializar() cria o AnalisadorSidecar concreto (path de produção).
     * Injetado = raw não-owning (ownership no composition root/teste — permite um
     * FakeAnalisadorPosSessao nos testes). Mesmo padrão de ownership de
     * setDiarizadorLote — chamar ANTES de inicializar() (o fallback de produção só é
     * criado se não houver um injetado).
     */
    void setAnalisadorPosSessao(IAnalisadorPosSessao* analisador);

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
    // @param silencioFimFalaMs Silêncio sustentado que conta como fim de fala (~700).
    // @param tetoMs            Teto duro de acúmulo, em ms (~60000).
    // @param minFalaMs         Mínimo de fala REAL no buffer (duracaoBuffer − silêncio
    //                          final) para despachar por pausa. Abaixo disso o chunk é
    //                          fragmento (micro-pausa entre palavras) e acumula com a
    //                          próxima fala — não despacha por fim-de-fala. O teto ignora
    //                          este mínimo (fail-safe incondicional).
    // @param silencioRespostaCurtaMs ID-378: silêncio contíguo no fim a partir do qual uma
    //                          fala CURTA (abaixo de minFalaMs) é despachada mesmo assim —
    //                          resposta curta legítima ("sim", "uhum") não deve esperar o
    //                          teto (auditoria C4). Parâmetro NOVO no FIM da assinatura,
    //                          COM DEFAULT: C++ não tem argumento nomeado por posição, e há
    //                          ~10 call sites existentes em tests/test_foundation.cpp que
    //                          passam 6 args — inserir no meio renumeraria todos e quebraria
    //                          a build. No fim + default preserva esses call sites intactos.
    // @return true = despachar a janela agora; false = continuar acumulando.
    [[nodiscard]] static bool deveDespacharJanela(bool houveFala, int64_t silencioFinalMs,
                                                  int64_t duracaoBufferMs,
                                                  int64_t silencioFimFalaMs, int64_t tetoMs,
                                                  int64_t minFalaMs,
                                                  int64_t silencioRespostaCurtaMs = 2500);

    // ── Detecção de fim-de-fala INCREMENTAL e BARATA O(bloco) (fix de performance) ──
    //
    // Substitui a derivação de `silencioFinalMs` via VAD NEURAL (segmentosFala) sobre o
    // BUFFER INTEIRO a cada callback (~100 ms) — que era O(n²): o buffer cresce
    // (1 s→…→30 s) e o whisper_vad (~3,3 s para 5 s de áudio) reprocessava tudo a cada
    // bloco, entupindo o slot e impedindo o despacho ao STT (sintoma: "transcreveu muito
    // pouco"). Aqui o silêncio contíguo no FIM do buffer é rastreado INCREMENTALMENTE:
    // a cada bloco novo (~70–100 ms), se o bloco tem fala (RMS), zera o acumulado; se é
    // silêncio, soma a duração do bloco. Custo O(bloco) — independe do tamanho do buffer.
    //
    // A semântica que alimenta deveDespacharJanela é a MESMA (≥700 ms de silêncio fecha a
    // frase), mas obtida sem inferência neural sobre o buffer todo.
    //
    // Pura (sem estado/IO) e estática → unit-testável sem o pipeline nem threads.
    //
    // @param silencioFinalMsAtual Silêncio contíguo no fim acumulado até o bloco anterior.
    // @param blocoTemFala         O bloco recém-chegado contém fala? (RMS via temEnergiaDeFala)
    // @param duracaoBlocoMs       Duração do bloco recém-chegado, em ms.
    // @return Novo silêncio contíguo no fim: 0 se o bloco tem fala; +duracaoBlocoMs senão.
    [[nodiscard]] static int64_t atualizarSilencioFinal(int64_t silencioFinalMsAtual,
                                                        bool blocoTemFala, int64_t duracaoBlocoMs);

    // ── Detecção de PAUSA RELATIVA ao nível de fala recente (pura, testável) ───────
    //
    // O gate de ONSET (temEnergiaDeFala) usa um limiar ABSOLUTO (~0.008). Ambientes
    // ruidosos (mic do líder: RMS de ambiente ~0.035, ACIMA do limiar absoluto) faziam
    // TODA pausa entre palavras ser classificada como "fala" → silencioFinalMs nunca
    // subia → a janela só despachava no teto/stop (fala contínua nunca disparava).
    //
    // Aqui o fim-de-fala é RELATIVO ao nível de fala recente (EMA): um bloco é PAUSA se
    // sua energia caiu bem abaixo da fala recente (pausa ~0.035 vs fala ~0.2 = ~6x menor).
    // Relativo → calibra automaticamente a qualquer microfone/ambiente.
    //
    // Pura (sem estado/IO) e estática → unit-testável sem o pipeline nem threads.
    //
    // @param rmsBloco      Energia (RMS) do bloco recém-chegado.
    // @param nivelFalaEma  Nível de fala recente (EMA). <=0 = sem referência ainda.
    // @return true = o bloco é PAUSA (energia << fala recente); false = fala / sem ref.
    [[nodiscard]] static bool ehPausa(double rmsBloco, double nivelFalaEma);

    // RMS de um bloco de PCM float: sqrt(média dos quadrados). 0 se vazio. Pura/estática.
    [[nodiscard]] static double calcularRmsBloco(const std::vector<float>& bloco);

    // ── ID-347: política de decode INTERMEDIÁRIO (texto parcial ao vivo) (pura) ─────
    //
    // Decide se o re-decode INTERMEDIÁRIO (texto parcial provisório) deve disparar AGORA
    // para a frase em curso. Independente da política de DESPACHO FINAL (deveDespacharJanela):
    // o intermediário é best-effort, NÃO consome o bufferAcumulado e NÃO interfere no caminho
    // final. Reusa o recognizer já carregado (cópia da CAUDA do buffer) para mostrar a
    // "suavidade" do speechnote enquanto o usuário fala.
    //
    // Regra (todas obrigatórias):
    //  1. houveFala               — só re-decoda uma frase que CONTÉM fala (silêncio puro não
    //                               tem o que transcrever; evita decode de buffer vazio);
    //  2. duracaoBufferMs >= minBufferMs — há áudio suficiente (~1 s) para um parcial útil
    //                               (chunks curtíssimos geram lixo, como no fim-de-fala);
    //  3. msDesdeUltimo >= intervaloMs   — passou o INTERVALO desde o último parcial (~1200 ms):
    //                               evita inundar a UI e a CPU/GPU com decodes a cada bloco;
    //  4. !emVoo                  — best-effort: PULA se um decode intermediário já está em
    //                               voo (não enfileira; o próximo bloco reavalia). Garante ≤1
    //                               intermediário concorrente — o FINAL nunca espera no mutex
    //                               do motor por mais de 1 decode.
    //
    // Pura (sem estado/IO) e estática → unit-testável sem o pipeline nem threads.
    //
    // @param houveFala       Houve fala em ALGUM ponto do buffer acumulado (frase em curso)?
    // @param duracaoBufferMs Duração total do PCM acumulado, em ms.
    // @param msDesdeUltimo   ms decorridos desde o último intermediário disparado nesta frase.
    // @param intervaloMs     Intervalo mínimo entre intermediários (~1200 ms).
    // @param emVoo           Há um decode intermediário em voo agora? (skip best-effort)
    // @param minBufferMs     Mínimo de buffer para valer um parcial (~1000 ms).
    // @return true = disparar o re-decode intermediário agora; false = pular.
    [[nodiscard]] static bool deveDispararIntermediario(bool houveFala, int64_t duracaoBufferMs,
                                                        int64_t msDesdeUltimo, int64_t intervaloMs,
                                                        bool emVoo, int64_t minBufferMs);

    // ── R2-T3a: casamento turno↔texto por SOBREPOSIÇÃO TEMPORAL (pura, testável) ──
    //
    // Atribui o `pessoa_id` do clustering em LOTE (pós-stop) a cada SegmentoTranscricao
    // já transcrito, por SOBREPOSIÇÃO TEMPORAL (whisperX, spec §4.3). Cada segmento de
    // transcrição é gravado ao vivo com falante PROVISÓRIO (kFalantePendente); aqui ele
    // recebe o falante do turno de diarização que melhor cobre o seu intervalo.
    //
    // Bases de tempo: `segmentos[i].ts_ms` é wall-clock ABSOLUTO (Unix ms) do momento
    // em que a janela de fala foi emitida (fim do trecho transcrito); `turnos[j].
    // inicio_ms/fim_ms` são RELATIVOS ao início da gravação (0 = começo do áudio). A
    // função converte o ts_ms absoluto para offset relativo subtraindo `inicioSessaoMs`
    // e mede a sobreposição contra cada turno.
    //
    // Regra de atribuição (em ordem):
    //  1. Modela o segmento de transcrição como o intervalo [inicio, ts_rel], onde
    //     ts_rel = ts_ms - inicioSessaoMs (fim) e inicio = ts_rel - dur (a duração REAL
    //     da janela transcrita, `seg.duracao_ms`, capturada no momento do despacho ao
    //     STT — ID-373). Segmentos LEGADOS (duracao_ms == 0, gravados antes do ID-373)
    //     usam `duracaoSegMs` como fallback estimado — o ts_ms marca o FIM da janela.
    //  2. Escolhe o turno de MAIOR sobreposição com esse intervalo.
    //  3. Empate / sem sobreposição: escolhe o turno cujo ponto médio é o mais próximo
    //     do ts_rel (fallback determinístico — nunca deixa um segmento sem falante se
    //     há ao menos um turno).
    //  4. Sem turnos (diarização vazia): mantém o falante provísorio (kFalantePendente)
    //     — não inventa "pessoa_0" (a UI mostra o texto sem rótulo de pessoa).
    //
    // Pura (sem estado/IO) e estática → unit-testável sem o pipeline, threads ou modelos.
    //
    // @param segmentos       Segmentos transcritos (ts_ms absoluto), ordem de chegada.
    //                        Usa `seg.duracao_ms` (ID-373) quando > 0; caso contrário
    //                        cai no fallback `duracaoSegMs` (segmento legado).
    // @param turnos          Turnos do clustering em lote (inicio/fim relativos, ms).
    // @param inicioSessaoMs  Wall-clock (Unix ms) do início da gravação (âncora 0 dos turnos).
    // @param duracaoSegMs    Fallback de duração SÓ para segmentos legados sem duracao_ms
    //                        (pré-ID-373). Não reflete mais a janela real do pipeline atual.
    // @return Cópia dos segmentos com `falante_id` reescrito pelo casamento temporal.
    [[nodiscard]] static QVector<SegmentoTranscricao>
    atribuirFalantesPorSobreposicao(const QVector<SegmentoTranscricao>& segmentos,
                                    const std::vector<SegmentoFalante>& turnos,
                                    int64_t inicioSessaoMs, int64_t duracaoSegMs = 3000);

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

    /**
     * Despacha uma janela de PCM acumulado ao motor STT (backpressure + worker).
     *
     * Extraído de processarAudio para ser reutilizado pelo flush de pararSessao (a
     * última frase residual, não fechada por fim-de-fala, é despachada no stop).
     * Recebe o PCM por move (zero-cópia). Aplica o backpressure (ID-115, ≤3 workers)
     * e dispara um worker QtConcurrent que chama processarBufferCompleto. Buffer vazio
     * = no-op. LGPD: no caminho de descarte por backpressure, o PCM cru é zerado.
     */
    void despacharAoMotor(std::vector<float>&& audio);

    /**
     * ID-347: agenda o re-decode INTERMEDIÁRIO (texto parcial ao vivo) da frase em curso.
     *
     * Chamado por processarAudio NO CAMINHO DE ACÚMULO (quando a janela final ainda NÃO
     * fechou). Best-effort: avalia deveDispararIntermediario e, se positivo, marca
     * intermediarioEmVoo, copia a CAUDA (até ~30 s — o whisper sherpa descarta >30 s
     * silenciosamente, ID-345) do `bufferAcumulado` e dispara um worker QtConcurrent que
     * chama motor->transcrever() sobre a CÓPIA (não consome o buffer — o acúmulo segue para
     * o despacho final). No retorno, marshala emit transcricaoIntermediaria via
     * QueuedConnection na thread do objeto e zera intermediarioEmVoo. A cópia do PCM é
     * zerada (LGPD) ao fim do worker (SecureVec auto-zerável + cleanse explícito).
     *
     * @param buffer Snapshot do bufferAcumulado atual (referência só-leitura; copiamos a cauda).
     * @param duracaoBufferMs Duração do buffer (para a decisão e o ms-desde-último).
     */
    void agendarIntermediario(const std::vector<float>& buffer, int64_t duracaoBufferMs);

    /**
     * R2-T3a: corpo do worker QtConcurrent de diarização em LOTE pós-stop.
     *
     * Recebe o PCM da sessão inteira (16 kHz mono, por valor/move num SecureVec
     * auto-zerável), o id da sessão e a âncora temporal — todos SNAPSHOT do estado
     * congelado em pararSessao() (após a captura ter parado e os workers de transcrição
     * terem drenado, sem acesso concorrente). Executa:
     *   1. MotorDiarizacaoSherpa::diarizar(pcm, 16000) → turnos de falante;
     *   2. carrega os segmentos persistidos da sessão (já transcritos ao vivo);
     *   3. atribuirFalantesPorSobreposicao() → reescreve o falante de cada segmento;
     *   4. UPDATE de cada falante no banco (na thread do objeto, QSqlDatabase-safe);
     *   5. emite sessaoCarregada (UI re-renderiza com os pessoa_x) + diarizacaoEmProgresso(false).
     *
     * O emit/persistência são reenfileirados na thread do objeto (QueuedConnection):
     * QSqlDatabase não é thread-safe e os sinais Qt cross-thread exigem marshalling.
     */
    void diarizarLote(SecureVec<float> pcm, int sessaoId, int64_t inicioSessaoMs);

    /**
     * W-M2 BLOCO 3: handler de IAnalisadorPosSessao::analiseConcluida (Queued, thread
     * do objeto). Converte os `inicio_ms`/`fim_ms` RELATIVOS do sidecar em `ts_ms`/
     * `duracao_ms` ABSOLUTOS (âncora = sessaoIdEmAnalise_/inicioSessaoMsEmAnalise_,
     * capturados no STOP), substitui o conjunto de segmentos da sessão via
     * substituirSegmentosSessao (transacional) e reflete na UI (sessaoCarregada).
     * Fecha com finalizarAnalisePosSessao (WAV temp + fim do estado "processando").
     */
    void onAnaliseConcluida(const ResultadoSidecar& resultado);

    /**
     * W-M2 BLOCO 3: handler de IAnalisadorPosSessao::analiseFalhou (Queued, thread do
     * objeto). Os segmentos ao vivo permanecem INTACTOS (nenhum substituirSegmentosSessao)
     * — só avisa a UI via analisePosSessaoFalhou com o NOME do enum (nunca texto livre
     * do processo/PII). Fecha com finalizarAnalisePosSessao.
     */
    void onAnaliseFalhou(ErroSidecar erro);

    /**
     * W-M2 BLOCO 3: desfecho comum da análise pós-sessão — sucesso (onAnaliseConcluida),
     * falha (onAnaliseFalhou) OU erro SÍNCRONO de escrita do WAV (pararSessao, antes de
     * sequer chamar analisar()). Apaga o WAV temporário com zeroing (LGPD,
     * apagarWavComZeroing é idempotente — NOOP se o caminho já não existe) e sinaliza o
     * fim do estado "processando" à UI (diarizacaoEmProgresso(false)). Single-path:
     * nenhum dos 3 desfechos pode esquecer o cleanup.
     */
    void finalizarAnalisePosSessao();

signals:
    // ID-158: novaTranscricao/falanteAtivoAlterado/ajudaSolicitada/sessaoCarregada
    // herdados de IFoundation. Estes permanecem no concreto (sem consumidor na porta).
    void statusAlterado(const QString& status);
    void erroOcorrido(const QString& mensagem);

    /**
     * R2-T3a: a diarização em LOTE (pós-stop) começou/terminou. A UI usa para mostrar
     * um estado "processando falantes…" não-bloqueante (true ao iniciar, false ao
     * concluir). Emitido na thread do objeto (o worker QtConcurrent marshala via
     * QueuedConnection). NÃO carrega resultado — os rótulos chegam por sessaoCarregada.
     */
    void diarizacaoEmProgresso(bool emProgresso);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
