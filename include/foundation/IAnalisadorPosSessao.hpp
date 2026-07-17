#pragma once

#include "foundation/erros_sidecar.hpp"
#include "foundation/perfil_voz.hpp"
#include "foundation/resultado_analise.hpp"
#include <QObject>
#include <QString>
#include <vector>

/**
 * @struct ParamsAnalise
 * @brief Parâmetros de entrada de uma análise em lote pelo sidecar (modo "diarize").
 *
 * Tipo valor puro — espelha os campos que o adapter concreto (AnalisadorSidecar)
 * empacota no JSON de params enviado por STDIN ao processo sidecar.
 */
struct ParamsAnalise {
    QString wavPath;
    int minFalantes = 2;
    int maxFalantes = 4;
    QString device = "auto";
    std::vector<float> embeddingMedico; ///< vazio = sem perfil de médico cadastrado
    int embeddingDim = 0;               ///< 0 = embeddingMedico não deve ser enviado

    // Diretórios dos modelos locais do sidecar (contrato.py §0.2: modelos.{whisper_dir,
    // align_dir,pyannote_dir} — obrigatórios no modo "diarize"). Default vazio: quem
    // POPULA é o composition root (Foundation, BLOCO 3) via QSettings interino — não é
    // responsabilidade do adapter nem desta struct decidir onde os modelos moram.
    QString whisperDir;
    QString alignDir;
    QString pyannoteDir;
};

/**
 * @struct ParamsEnroll
 * @brief Parâmetros de entrada do modo "enroll" do sidecar (extrai o embedding de
 * voz do médico a partir de um áudio de calibração curto).
 *
 * Tipo valor puro — espelha o subconjunto de campos que o modo "enroll" do
 * contrato exige (sidecar/transcritor_sidecar/contrato.py::
 * MODELOS_OBRIGATORIOS_POR_MODO["enroll"] = (pyannote_dir,) — não usa
 * whisper_dir/align_dir, pois não roda ASR nem alinhamento).
 */
struct ParamsEnroll {
    QString wavPath;
    QString device = "auto";
    QString pyannoteDir;
};

/**
 * @brief Port: análise pós-sessão em lote via sidecar Python (whisperX+pyannote).
 *
 * Camada: Foundation (porta consumida pelo Frontend/Foundation — disparo da análise
 * ao fim da sessão — e implementada pelo Backend AnalisadorSidecar, W-M2 pivô híbrido).
 *
 * QObject abstrato porque o contrato inclui SINAIS de progresso/conclusão (mesmo
 * padrão de IDownloadModelos, ADR-0001). O concreto herda DESTA porta em vez de
 * QObject diretamente (Qt proíbe herança múltipla de QObject).
 */
class IAnalisadorPosSessao : public QObject {
    Q_OBJECT
public:
    explicit IAnalisadorPosSessao(QObject* parent = nullptr) : QObject(parent) {}
    // Destrutor out-of-line (definido no .cpp) = key function: emite a vtable e
    // ancora o moc desta porta QObject (senão link falha com header-only, cf. ID-155).
    ~IAnalisadorPosSessao() override;

    /// Dispara a análise em lote (assíncrona — o resultado chega via sinal).
    virtual void analisar(const ParamsAnalise& params) = 0;

    /// Dispara a extração do embedding de voz do médico a partir de um áudio de
    /// calibração curto (assíncrona — o resultado chega via sinal). Modo "enroll"
    /// do contrato — não compartilha timeout/heurística de duração do modo
    /// "diarize" (áudio de calibração é curto por natureza).
    virtual void extrairPerfilVoz(const ParamsEnroll& params) = 0;

    /// Consulta LEVE: o sidecar está resolvível (comando configurado + executável
    /// existente)? NÃO garante que a análise vai suceder (modelo/GPU ausentes só
    /// se sabe em runtime), mas permite à UI desabilitar a ação de antemão.
    [[nodiscard]] virtual bool disponivel() const = 0;

signals:
    /// Análise concluída com sucesso — resultado tipado completo (ver parsearSaidaSidecar).
    void analiseConcluida(const ResultadoSidecar& resultado);
    /// Análise falhou — causa tipada (ADR-0003), nunca texto livre do processo (PII).
    void analiseFalhou(ErroSidecar erro);
    /// Progresso reportado pelo sidecar via stderr (linhas "PROGRESSO <fase> <pct>").
    void progressoAnalise(const QString& fase, int pct);
    /// Extração do perfil de voz do médico concluída com sucesso.
    void perfilVozExtraido(const PerfilVoz& perfil);
    /// Extração do perfil de voz falhou — causa tipada, nunca texto livre (PII).
    void perfilVozFalhou(ErroSidecar erro);
};

// NOTA: qRegisterMetaType<ResultadoSidecar>() e qRegisterMetaType<PerfilVoz>() são
// feitos no ponto de composição (Foundation, BLOCO 3) — sem isso o connect Queued
// (cross-thread) dos sinais analiseConcluida/perfilVozExtraido falha em RUNTIME
// (warning silencioso), não em tempo de compilação.
