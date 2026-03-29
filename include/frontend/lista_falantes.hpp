#ifndef LISTA_FALANTES_HPP
#define LISTA_FALANTES_HPP

#include <QWidget>
#include <QListWidget>
#include <QMap>

/**
 * @class ListaFalantes
 * @brief Lista de falantes ativos com cores
 * 
 * Camada: Frontend
 * Responsabilidade: Mostrar médico + pacientes com cores distintas
 */
class ListaFalantes : public QWidget {
    Q_OBJECT

public:
    explicit ListaFalantes(QWidget* parent = nullptr);
    ~ListaFalantes() override;

    void adicionarFalante(const QString& nome, const QColor& cor);
    void atualizarCor(const QString& nome, const QColor& cor);
    void removerFalante(const QString& nome);
    void limpar();

signals:
    void falanteSelecionado(const QString& nome);

private:
    QListWidget* lista_ = nullptr;
    QMap<QString, QColor> cores_;
};

#endif // LISTA_FALANTES_HPP
