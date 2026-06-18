#pragma once

#include "foundation/IMotorDiarizacao.hpp"
#include <QObject>
#include <QString>
#include <functional>
#include <memory>
#include <vector>

/**
 * @file motor_diarizacao_pyannote.hpp
 * @brief Adapter: orquestrador de diarização C++ puro (pyannote + CAM++ + Silero).
 *
 * Camada: Backend (ID-142, W6). Implementa IMotorDiarizacao combinando os building
 * blocks já entregues nos batches anteriores:
 *   - SegmentadorPyannote (ID-138): segmentação temporal por turno de fala.
 *   - GerenciadorEmbeddings (ID-139): extração de embedding CAM++ 192-dim (sherpa-onnx).
 *   - VadSileroWhisper (ID-323): VAD Silero nativo do whisper.cpp (substituiu VadSilero).
 *
 * MANDATO (W6): ZERO Python em runtime. Toda a inferência é ONNX Runtime + C++ nativo.
 * `ldd build/transcritor | grep python` deve retornar vazio.
 *
 * Seleção em runtime via QSettings["diarizacao/motor"]:
 *   - "pyannote": carrega SegmentadorPyannote + GerenciadorEmbeddings (ONNX).
 *   - "ecapa" (valor legado, migrado para "pyannote" no boot) / qualquer outro: modo legado
 *     (somente GerenciadorEmbeddings).
 *
 * Degradação graciosa: se qualquer modelo ONNX falhar ao carregar, inicializar() emite
 * qWarning e segue em MODO DEGRADADO — a lógica de identificação (R2-T1: clustering
 * não-supervisionado puro, numeração pessoa_x por ordem de aparição) opera sobre
 * embeddings em RAM, independente de o modelo estar presente. inicializar() retorna true
 * desde que o extrator de embeddings esteja utilizável (mesmo em modo stub).
 *
 * Threading: identificarFalante/registrarMedico/reset são serializados por
 * std::mutex (mesmo invariante do ID-143: protege embeddingMedico_ + falantes_ de
 * push_back/clear concorrentes do worker QtConcurrent do pipeline).
 *
 * LGPD: embedding de voz é dado biométrico (art. 11). O destrutor zera (OPENSSL_cleanse)
 * o embedding e o de cada falante antes de liberar o heap (ID-175).
 */
class MotorDiarizacaoPyannoteCpp : public IMotorDiarizacao {
public:
    explicit MotorDiarizacaoPyannoteCpp(QObject* parent = nullptr);
    ~MotorDiarizacaoPyannoteCpp() override;

    MotorDiarizacaoPyannoteCpp(const MotorDiarizacaoPyannoteCpp&) = delete;
    MotorDiarizacaoPyannoteCpp& operator=(const MotorDiarizacaoPyannoteCpp&) = delete;
    MotorDiarizacaoPyannoteCpp(MotorDiarizacaoPyannoteCpp&&) = delete;
    MotorDiarizacaoPyannoteCpp& operator=(MotorDiarizacaoPyannoteCpp&&) = delete;

    // ─── IMotorDiarizacao ──────────────────────────────────────────────────────
    bool inicializar() override;
    std::vector<float> extrairEmbedding(const IAudioFrame& frame) override;
    float compararEmbeddings(const std::vector<float>& emb1,
                             const std::vector<float>& emb2) override;
    void registrarMedico(const std::vector<float>& embedding) override;
    QString identificarFalante(const std::vector<float>& embedding) override;

    /// Método extra do adapter (paridade com MotorDiarizacao): reinicia a sessão de
    /// pacientes preservando o perfil vocal do médico (ID-10). Zera também o estado de
    /// overflow do teto (ID-293a).
    void reset();

    /// Lê QSettings["diarizacao/motor"]; default "pyannote". Estático (testável sem instância).
    static QString motorSelecionado();

    // ─── ID-293a: política de overflow clínico (teto = AVISO, não corte) ──────────
    //
    // A invariante clínica (decisão do líder, não-negociável) proíbe absorver a fala no
    // falante mais próximo e proíbe "Desconhecido" para uma voz real: toda voz não
    // reconhecida vira uma nova pessoa_N rastreável, MESMO além do teto configurado
    // (limiteFalantes() / kDiarizacaoMaxFalantes). O teto passa a ser apenas um LIMIAR DE
    // AVISO. Estes membros expõem o aviso SEM forçar QObject sobre a porta plain
    // IMotorDiarizacao (compartilhada com o motor legado, ISP ≤5). O wiring na UI é a fase
    // 293c — via polling (tetoFoiExcedido/totalFalantesCriados) ou push (callback).

    /// True assim que ≥1 pessoa_N foi criada ALÉM do teto na sessão atual. Thread-safe.
    [[nodiscard]] bool tetoFoiExcedido() const;

    /// Nº de pessoa_N distintas criadas na sessão (R2-T1: clustering puro, sem médico).
    /// Thread-safe.
    [[nodiscard]] int totalFalantesCriados() const;

    /// Registra um observador push-style do aviso de teto: callback(totalAtual, teto),
    /// invocado a cada criação de falante além do teto. Chamar 1× na composição. O callback
    /// roda sob o mutex interno — o consumidor deve apenas marshalar para a thread da UI.
    void definirCallbackTetoExcedido(std::function<void(int, int)> cb);

    // ─── ID-293c: gestão nominal de falantes em runtime ───────────────────────────
    //
    // Operações de gestão da lista nominal disparadas pelo médico durante a sessão.
    // Vivem no CONCRETO (não na porta plain IMotorDiarizacao), pois só o orquestrador
    // pyannote mantém a lista de embeddings e a invariante clínica (ID-293a); promovê-las
    // à porta forçaria um stub no motor legado e inflaria o ISP. A Foundation as alcança
    // via dynamic_cast (no-op seguro quando o motor é o legado). Thread-safe (mutexFalantes_).

    /**
     * @brief Funde o falante `origem` no `destino`: o destino passa a reconhecer também
     * as falas do origem; o origem é removido da lista.
     *
     * Mecanismo: MULTI-EMBEDDING. O destino acumula os embeddings de AMBOS e
     * identificarFalante() casa se QUALQUER um deles bater o THRESHOLD_PACIENTE. NÃO se
     * faz média: as duas vozes viraram slots separados por serem distintas; o centroide
     * cairia abaixo do limiar para ambas (decisão do líder, spec ID-293 item 7 — funde
     * embeddings para o falante não "ressuscitar" na fala seguinte).
     *
     * Idempotente/seguro: no-op se origem/destino não existem ou se origem == destino.
     */
    void fundirFalantes(const QString& origem, const QString& destino);

    /**
     * @brief Remove o falante `id` da lista (ex.: descarte de ruído).
     *
     * LGPD/ID-175: OPENSSL_cleanse de TODOS os embeddings biométricos do falante antes de
     * soltar o slot. No-op seguro se o id não existe.
     */
    void removerFalante(const QString& id);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
