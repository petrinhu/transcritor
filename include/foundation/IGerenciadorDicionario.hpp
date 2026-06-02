#pragma once

#include <QString>
#include <QStringList>

/**
 * @brief Port: cadastro de termos técnicos no dicionário (siglas, medicamentos).
 *
 * Camada: Foundation (porta consumida pelo Frontend, implementada por Middleware)
 * Implementado por: GerenciadorDicionario
 * ISP: expõe as operações de escrita + leitura que a UI de gerência usa (ID-156,
 * ID-39). 4 métodos — dentro do limite ISP (≤5). Caminhos (getCaminho*), remoção
 * e importação em lote são detalhes da implementação, FORA deste contrato (ficam
 * só no concreto, para não inflar a porta além do que a UI consome).
 */
class IGerenciadorDicionario {
public:
    virtual ~IGerenciadorDicionario() = default;

    /// Adiciona uma sigla (ex: "PA" → "Pressão Arterial"). @return sucesso.
    virtual bool adicionarSigla(const QString& sigla, const QString& significado) = 0;

    /// Adiciona um medicamento pelo nome. @return sucesso.
    virtual bool adicionarMedicamento(const QString& nome) = 0;

    /// Lista os nomes de medicamentos cadastrados (chaves de medicamentos.json).
    virtual QStringList listarMedicamentos() const = 0;

    /// Lista as chaves de siglas cadastradas (campo "chave" de siglas.json).
    virtual QStringList listarSiglas() const = 0;
};
