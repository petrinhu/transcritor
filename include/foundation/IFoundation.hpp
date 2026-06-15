#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QObject>
#include <QString>
#include <QVector>
#include <QMap>
#include <vector>

// Forward declares das portas de subsistema (sem arrastar headers pesados).
class IMotorDiarizacao;
class IAudioCaptura;
class IGerenciadorModelos;
class IProcessadorComandos;  // ID-183: porta só-sinais (ADR-0001)

/**
 * @brief Porta de runtime da Foundation (ID-158).
 *
 * QObject abstrato porque o contrato inclui SINAIS de pipeline/sessão (Observer) —
 * ver ADR-0001. O concreto Foundation herda DESTA porta (Qt proíbe 2x QObject) e
 * exige o .cpp âncora (dtor out-of-line = key function) para vtable/moc linkarem.
 *
 * NÃO expõe wiring de composição (setEngineFactory/setRepositorioSegmentos/
 * setAliasCache) nem o construtor de teste DI: isso é responsabilidade do
 * composition root e vive só no concreto. `motor()` também fica fora — a UI não o
 * consome (ISP).
 */
class IFoundation : public QObject {
    Q_OBJECT
public:
    explicit IFoundation(QObject* parent = nullptr) : QObject(parent) {}
    ~IFoundation() override;   // key function — definida em IFoundation.cpp

    // --- Controle de fluxo ---
    [[nodiscard]] virtual bool inicializar()     = 0;
    [[nodiscard]] virtual bool iniciarSessao()   = 0;
    virtual void               pararSessao()     = 0;
    [[nodiscard]] virtual bool estaAtiva() const = 0;

    // --- Sessão ---
    virtual void carregarSessao(int sessaoId)     = 0;
    virtual void definirSessaoAtual(int sessaoId) = 0;

    // --- Telemetria ---
    [[nodiscard]] virtual QString infoHardware() const = 0;

    // --- Acessores de subsistema (ponteiros de interface, DIP) ---
    [[nodiscard]] virtual IMotorDiarizacao*     diarizacao()         const = 0;
    [[nodiscard]] virtual IAudioCaptura*        capturador()         const = 0;
    [[nodiscard]] virtual IGerenciadorModelos*  gerenciadorModelos() const = 0;
    [[nodiscard]] virtual IProcessadorComandos* comandos()           const = 0;

    // --- Gestão nominal de falantes em runtime (ID-293c) ---
    // A UI (ListaFalantes) consome estas operações pela porta. O concreto delega ao
    // motor de diarização pyannote (que mantém a lista de embeddings) via dynamic_cast;
    // no-op seguro quando o motor é o legado MotorDiarizacao. NÃO entram em
    // IMotorDiarizacao (porta plain ≤5 métodos, compartilhada com o motor legado): só o
    // orquestrador pyannote sustenta a invariante clínica e o multi-embedding.

    /// Funde o falante `origem` no `destino` (funde embeddings; origem não ressuscita).
    virtual void fundirFalantes(const QString& origem, const QString& destino) = 0;
    /// Remove o falante `id` da sessão (ex.: descarte de ruído; zera o template biométrico).
    virtual void removerFalante(const QString& id) = 0;

public slots:
    // DoctorLock → Foundation (connect com QOverload no concreto)
    virtual void registrarMedico(float threshold,
                                 const std::vector<float>& embedding) = 0;

signals:
    void novaTranscricao(const SegmentoTranscricao& segmento);
    void falanteAtivoAlterado(const QString& nome);
    void ajudaSolicitada();
    void sessaoCarregada(QVector<SegmentoTranscricao> segmentos,
                         QMap<QString, QString>        aliases);

    /// ID-293a→293c: o teto de falantes (ID-292) foi excedido. AVISO, não corte: o
    /// (teto+1)-ésimo falante já foi criado rastreável. (totalAtual, teto). Emitido na
    /// thread do objeto (o callback do motor marshala via QueuedConnection). A UI usa para
    /// um aviso visual forte não-bloqueante.
    void tetoFalantesExcedido(int totalAtual, int teto);
};
