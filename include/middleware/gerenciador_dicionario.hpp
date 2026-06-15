#pragma once

#include "foundation/IGerenciadorDicionario.hpp"
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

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

    /// @brief Lista os nomes de medicamentos cadastrados (porta IGerenciadorDicionario).
    QStringList listarMedicamentos() const override;

    /// @brief Lista as chaves de siglas cadastradas (porta IGerenciadorDicionario).
    QStringList listarSiglas() const override;

    // ── Operações fora da porta (só no concreto) — ID-39 ────────────────────

    /// @brief Remove um medicamento pelo nome (case-insensitive). @return true se existia.
    bool removerMedicamento(const QString& nome);

    /// @brief Remove uma sigla pela chave (case-insensitive). @return true se existia.
    bool removerSigla(const QString& sigla);

    /// @brief Importa medicamentos em lote. @return quantos foram efetivamente adicionados.
    int importarMedicamentos(const QStringList& nomes);

    /// @brief Importa siglas em lote (chave→significado). @return quantas adicionadas.
    int importarSiglas(const QMap<QString, QString>& siglasSignificado);

    /**
     * @brief Garante que os arquivos JSON existam no diretório de escrita
     */
    void prepararArquivosLocais();

    QString getCaminhoSiglas() const;
    QString getCaminhoMedicamentos() const;

private:
    /// @brief Tipo JSON raiz esperado no arquivo local — usado para validar/auto-curar.
    enum class TipoJson { Array, Objeto };

    /**
     * @brief Garante que `destino` exista E seja JSON válido do tipo esperado.
     *
     * Copia o `recurso` embarcado (:/data/...) quando o destino falta OU está
     * corrompido (JSON inválido / tipo raiz divergente). Cobre dois defeitos reais:
     * (1) destino vazio/ausente porque o Qt Resource não estava inicializado em
     * versões antigas; (2) arquivo legado corrompido em ~/.local/share (ex.: salvo
     * com cerca markdown ```json), que fazia o SanitizadorMedico logar "JSON de
     * siglas em formato inválido" e carregar o dicionário vazio.
     */
    void copiarRecursoSeNecessario(const QString& recurso, const QString& destino, TipoJson tipo);

    /// @brief true se `caminho` é JSON parseável e a raiz casa com `tipo`.
    static bool arquivoJsonValido(const QString& caminho, TipoJson tipo);
};
