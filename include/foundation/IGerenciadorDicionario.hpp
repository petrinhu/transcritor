#pragma once

#include <QString>

/**
 * @brief Port: cadastro de termos técnicos no dicionário (siglas, medicamentos).
 *
 * Camada: Foundation (porta consumida pelo Frontend, implementada por Middleware)
 * Implementado por: GerenciadorDicionario
 * ISP: expõe apenas as operações de escrita que a UI usa (ID-156). Leitura de
 * caminhos (getCaminho*) é detalhe da implementação, fora deste contrato.
 */
class IGerenciadorDicionario {
public:
    virtual ~IGerenciadorDicionario() = default;

    /// Adiciona uma sigla (ex: "PA" → "Pressão Arterial"). @return sucesso.
    virtual bool adicionarSigla(const QString& sigla, const QString& significado) = 0;

    /// Adiciona um medicamento pelo nome. @return sucesso.
    virtual bool adicionarMedicamento(const QString& nome) = 0;
};
