// src/frontend/lista_falantes.cpp
#include "frontend/lista_falantes.hpp"
#include <QListWidgetItem>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QApplication>

class FalanteDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& opt,
               const QModelIndex& idx) const override {
        QStyledItemDelegate::paint(p, opt, idx);
        bool hovered = opt.state & QStyle::State_MouseOver;
        p->save();
        p->setOpacity(hovered ? 1.0 : 0.3);
        QRect r{opt.rect.right() - 19, opt.rect.top(), 20, opt.rect.height()};
        p->drawText(r, Qt::AlignVCenter | Qt::AlignHCenter, QString::fromUtf8("\xe2\x9c\x8e"));
        p->restore();
    }
};

ListaFalantes::ListaFalantes(QWidget* parent)
    : QListWidget(parent)
{
    setItemDelegate(new FalanteDelegate(this));
    setMouseTracking(true);
    connect(this, &QListWidget::itemDoubleClicked,
            this, &ListaFalantes::onItemDoubleClicked);
    connect(this, &QListWidget::itemChanged,
            this, &ListaFalantes::onItemChanged);
}

void ListaFalantes::adicionarFalante(const QString& falanteId,
                                     const QString& displayName,
                                     const QColor&  cor) {
    auto* item = new QListWidgetItem(displayName, this);
    item->setForeground(cor);
    item->setData(Qt::UserRole, falanteId);
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    cores_[falanteId] = cor;
}

void ListaFalantes::renomearFalante(const QString& falanteId,
                                    const QString& novoDisplayName) {
    if (novoDisplayName.trimmed().isEmpty()) return;
    for (int i = 0; i < count(); ++i) {
        if (item(i)->data(Qt::UserRole).toString() == falanteId) {
            blockSignals(true);
            item(i)->setText(novoDisplayName);
            blockSignals(false);
            emit falanteRenomeado(falanteId, novoDisplayName);
            return;
        }
    }
}

void ListaFalantes::setFalanteAtivo(const QString& falanteId) {
    for (int i = 0; i < count(); ++i) {
        if (item(i)->data(Qt::UserRole).toString() == falanteId) {
            setCurrentItem(item(i));
            return;
        }
    }
}

QColor ListaFalantes::corDoFalante(const QString& falanteId) const {
    return cores_.value(falanteId, Qt::gray);
}

void ListaFalantes::limpar() {
    editOriginal_.fill(u'\0');
    editOriginal_.clear();
    editando_ = false;
    // LGPD: zerar chaves (falanteId) antes de desalocar
    for (auto it = cores_.begin(); it != cores_.end(); ++it)
        const_cast<QString&>(it.key()).fill(QChar(0));
    cores_.clear();
    clear();
}

void ListaFalantes::onItemDoubleClicked(QListWidgetItem* item) {
    if (!item) return;
    editOriginal_ = item->text();
    editando_     = true;
    editItem(item);
}

void ListaFalantes::onItemChanged(QListWidgetItem* item) {
    if (!editando_ || !item) return;
    editando_ = false;
    QString novoNome = item->text().trimmed();
    if (novoNome.isEmpty()) {
        blockSignals(true);
        item->setText(editOriginal_);
        blockSignals(false);
        return;
    }
    QString falanteId = item->data(Qt::UserRole).toString();
    emit falanteRenomeado(falanteId, novoNome);
}
