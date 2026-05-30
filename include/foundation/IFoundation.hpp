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
};
