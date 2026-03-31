#ifndef GERENCIADOR_DICIONARIO_HPP
#define GERENCIADOR_DICIONARIO_HPP

#include <QObject>
#include <QStringList>
#include <QVariantMap>

/**
 * @class GerenciadorDicionario
 * @brief Gerencia a persistência de siglas e medicamentos personalizados
 * 
 * Camada: Middleware
 * Responsabilidade: CRUD de termos técnicos em arquivos JSON locais
 */
class GerenciadorDicionario : public QObject {
    Q_OBJECT
public:
    explicit GerenciadorDicionario(QObject* parent = nullptr);
    ~GerenciadorDicionario() override = default;

    /**
     * @brief Adiciona uma nova sigla ao dicionário
     * @param sigla A abreviação (ex: "PA")
     * @param significado O termo por extenso (ex: "Pressão Arterial")
     */
    bool adicionarSigla(const QString& sigla, const QString& significado);

    /**
     * @brief Adiciona um novo medicamento
     * @param nome Nome do medicamento
     */
    bool adicionarMedicamento(const QString& nome);

    /**
     * @brief Garante que os arquivos JSON existam no diretório de escrita
     */
    void prepararArquivosLocais();

    QString getCaminhoSiglas() const;
    QString getCaminhoMedicamentos() const;

private:
    void copiarRecursoSeNecessario(const QString& recurso, const QString& destino);
};

#endif // GERENCIADOR_DICIONARIO_HPP
