#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include "foundation/IGerenciadorDicionario.hpp"

/**
 * @class GerenciadorDicionario
 * @brief Gerencia a persistência de siglas e medicamentos personalizados
 *
 * Camada: Middleware
 * Responsabilidade: CRUD de termos técnicos em arquivos JSON locais
 * Implementa IGerenciadorDicionario (ID-156) — Frontend depende da porta.
 */
class GerenciadorDicionario : public QObject, public IGerenciadorDicionario {
    Q_OBJECT
public:
    explicit GerenciadorDicionario(QObject* parent = nullptr);
    ~GerenciadorDicionario() override = default;

    /**
     * @brief Adiciona uma nova sigla ao dicionário
     * @param sigla A abreviação (ex: "PA")
     * @param significado O termo por extenso (ex: "Pressão Arterial")
     */
    bool adicionarSigla(const QString& sigla, const QString& significado) override;

    /**
     * @brief Adiciona um novo medicamento
     * @param nome Nome do medicamento
     */
    bool adicionarMedicamento(const QString& nome) override;

    /**
     * @brief Garante que os arquivos JSON existam no diretório de escrita
     */
    void prepararArquivosLocais();

    QString getCaminhoSiglas() const;
    QString getCaminhoMedicamentos() const;

private:
    void copiarRecursoSeNecessario(const QString& recurso, const QString& destino);
};

