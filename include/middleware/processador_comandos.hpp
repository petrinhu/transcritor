#pragma once

#include <QString>
#include <QMap>
#include "foundation/IProcessadorComandos.hpp"

/**
 * @class ProcessadorComandos
 * @brief Identifica e executa comandos de voz estruturais no texto transcrito.
 *
 * Camada: Middleware
 * Responsabilidade: Traduzir termos falados em caracteres de controle ou ações de UI.
 *
 * ID-183: herda da porta IProcessadorComandos (QObject abstrato só-sinais, ADR-0001)
 * em vez de QObject direto — os 7 sinais vêm da porta. `processar()` permanece no
 * concreto (não faz parte do contrato exposto à UI).
 */
class ProcessadorComandos : public IProcessadorComandos {
    Q_OBJECT
public:
    explicit ProcessadorComandos(QObject* parent = nullptr);
    ~ProcessadorComandos() override = default;

    /**
     * @brief Processa o texto em busca de comandos.
     * @param texto Texto vindo do MotorWhisper.
     * @return Texto processado (com substituições) ou vazio se for um comando de ação pura.
     */
    QString processar(const QString& texto);

private:
    void inicializarDicionario();
    QString processarSecoes(const QString& texto);
    QString processarListas(const QString& texto);
    QString processarNumeros(const QString& texto);

    QMap<QString, QString> m_comandosEstruturais;
    // ID-38: números por extenso → dígito, mantidos em mapa SEPARADO e aplicados
    // DEPOIS dos comandos estruturais. Motivo: se "dois"→"2" estivesse no mesmo
    // QMap, a iteração alfabética substituiria "dois" antes de "dois pontos" ser
    // avaliado, quebrando o comando de voz ":" (vira "2 pontos"). Separar o passo
    // garante que comandos compostos são resolvidos antes de qualquer numeral.
    QMap<QString, QString> m_numerosPorExtenso;
    bool m_emLista;
};

