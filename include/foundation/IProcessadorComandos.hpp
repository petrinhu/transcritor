#pragma once

#include <QObject>

/**
 * @brief Port: comandos de voz estruturais que NOTIFICAM a UI (ID-183).
 *
 * Camada: Foundation (porta consumida pelo Frontend — JanelaPrincipal — e
 * implementada pelo Middleware ProcessadorComandos).
 *
 * Porta SÓ-SINAIS (ADR-0001): o contrato exposto à UI é puramente observer —
 * a janela apenas conecta sinais. `processar()` NÃO entra na porta: é detalhe
 * de pipeline usado internamente pela Foundation via o membro concreto.
 *
 * É um QObject abstrato porque declara `signals:`. O Qt proíbe herança múltipla
 * de QObject, então o concreto (ProcessadorComandos) herda DESTA porta em vez de
 * herdar QObject diretamente. Exige o .cpp âncora (dtor out-of-line = key
 * function) para a vtable/moc linkarem (Q_OBJECT header-only não linka).
 */
class IProcessadorComandos : public QObject {
    Q_OBJECT
public:
    explicit IProcessadorComandos(QObject* parent = nullptr) : QObject(parent) {}
    // Destrutor out-of-line (definido no .cpp) = key function: emite a vtable e
    // ancora o moc desta porta QObject.
    ~IProcessadorComandos() override;

signals:
    void comandoLimparSolicitado();
    void comandoCopiarSolicitado();
    void comandoSalvarSolicitado();
    void pausarSolicitado();
    void continuarSolicitado();
    void apagarUltimaSolicitado();
    void ajudaSolicitada();
};
