// include/frontend/lista_falantes.hpp
#pragma once
#include <QListWidget>
#include <QColor>
#include <QMap>

/**
 * @class ListaFalantes
 * @brief Lista de falantes com falanteId (Qt::UserRole) separado do displayName.
 *
 * Camada: Frontend
 * Inline rename via double-click; emite falanteRenomeado(falanteId, novoNome).
 */
class ListaFalantes : public QListWidget {
    Q_OBJECT
public:
    explicit ListaFalantes(QWidget* parent = nullptr);

    void   adicionarFalante(const QString& falanteId,
                            const QString& displayName,
                            const QColor&  cor);
    void   renomearFalante(const QString& falanteId, const QString& novoDisplayName);
    void   setFalanteAtivo(const QString& falanteId);
    QColor corDoFalante(const QString& falanteId) const;
    void   limpar();

signals:
    void falanteRenomeado(const QString& falanteId, const QString& novoNome);

private slots:
    void onItemDoubleClicked(QListWidgetItem* item);
    void onItemChanged(QListWidgetItem* item);

private:
    QMap<QString, QColor> cores_;
    QString               editOriginal_;
    bool                  editando_ = false;
};
