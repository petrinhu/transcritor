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
#include "foundation/segmento_transcricao.hpp"
#include <QObject>
#include <QVector>
#include <QMap>
#include <memory>
#include <vector>
#include <QString>

class ProcessadorComandos; // ainda sem interface em ID 00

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
class Foundation : public QObject {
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

    // Controle de Fluxo
    bool inicializar();
    bool iniciarSessao();
    void pararSessao();
    bool estaAtiva() const;

    // Acessores — retornam ponteiros de interface (DIP)
    IMotorTranscricao*   motor()              const;
    IMotorDiarizacao*    diarizacao()         const;
    IAudioCaptura*       capturador()         const;
    IGerenciadorModelos* gerenciadorModelos() const;
    ProcessadorComandos* comandos()           const; // sem interface ainda — ID futuro

    // Setters de ports opcionais — raw non-owning (ownership na JanelaPrincipal)
    void setEngineFactory(IEngineFactory* factory);
    void setRepositorioSegmentos(IRepositorioSegmentos* repo);
    void setAliasCache(IAliasMapCache* cache);

    // Carregar sessão existente e emitir sessaoCarregada
    void carregarSessao(int sessaoId);

    // ID-150: define sessão ativa para persistência de segmentos
    void definirSessaoAtual(int sessaoId);

    // Status e Telemetria
    QString infoHardware() const;

public slots:
    // ID-18+19: Registrar embedding do médico após DoctorLock calibração
    void registrarMedico(float threshold, const std::vector<float>& embedding);

private slots:
    void processarAudio(const std::vector<int16_t>& amostras);

signals:
    void novaTranscricao(const SegmentoTranscricao& segmento);
    void falanteAtivoAlterado(const QString& nome);
    void ajudaSolicitada();
    void statusAlterado(const QString& status);
    void erroOcorrido(const QString& mensagem);
    void sessaoCarregada(QVector<SegmentoTranscricao> segmentos,
                         QMap<QString, QString>        aliases);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

