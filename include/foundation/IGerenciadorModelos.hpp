#pragma once
#include <QString>

/**
 * @brief Port: contrato mínimo de consulta de modelos para o frontend.
 *
 * Camada: Foundation
 * Implementado por: GerenciadorModelos
 * ISP: apenas os métodos que JanelaPrincipal realmente usa.
 */
class IGerenciadorModelos {
public:
    virtual ~IGerenciadorModelos() = default;
    virtual bool modeloDisponivel(const QString& nomeModelo) const = 0;
    virtual QString caminhoModelo(const QString& nomeModelo) const = 0;
};
