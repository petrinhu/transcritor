// src/frontend/lista_falantes.cpp
#include "frontend/lista_falantes.hpp"
#include <QListWidgetItem>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QApplication>
#include <QTimer>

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

    // ID-30: contabiliza pacientes (exclui o médico) e dispara o aviso ao teto.
    // "Desconhecido" é o id que o backend usa quando JÁ estourou o limite
    // (motor_diarizacao.cpp) — tratá-lo como gatilho garante o aviso mesmo que
    // a UI não tenha visto os 9 slots intermediários.
    const bool ehMedico    = falanteId.compare("MEDICO", Qt::CaseInsensitive) == 0;
    const bool ehEstourado = falanteId.compare("Desconhecido", Qt::CaseInsensitive) == 0;
    if (!ehMedico && !ehEstourado) ++pacientes_;

    if (!avisoEmitido_ && (pacientes_ >= LIMITE_PACIENTES || ehEstourado)) {
        avisoEmitido_ = true;
        emit limiteFalantesAtingido(
            QString::fromUtf8("\xe2\x9a\xa0 Limite de pacientes atingido (m\xc3\xa1x %1). "
                              "Inicie uma nova sess\xc3\xa3o para mais falantes.")
                .arg(LIMITE_PACIENTES));
    }
}

int ListaFalantes::totalPacientes() const {
    return pacientes_;
}

bool ListaFalantes::limiteAtingido() const {
    return pacientes_ >= LIMITE_PACIENTES;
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
            aplicarPulse(i);
            return;
        }
    }
}

void ListaFalantes::aplicarPulse(int row) {
    // ID-67: realce de fundo temporário (~PULSE_MS) no item ativo. Um único timer
    // serializa os pulses: se outro falante fica ativo antes do timeout, o fundo
    // do item anterior é restaurado primeiro para não "vazar" o highlight.
    if (row < 0 || row >= count()) return;

    if (pulseRow_ >= 0 && pulseRow_ < count() && pulseRow_ != row) {
        item(pulseRow_)->setBackground(pulseFundoOrig_);
    }

    if (!pulseTimer_) {
        pulseTimer_ = new QTimer(this);
        pulseTimer_->setSingleShot(true);
        connect(pulseTimer_, &QTimer::timeout, this, [this]() {
            if (pulseRow_ >= 0 && pulseRow_ < count())
                item(pulseRow_)->setBackground(pulseFundoOrig_);
            pulseRow_ = -1;
        });
    }

    if (pulseRow_ != row) {
        pulseFundoOrig_ = item(row)->background();
        pulseRow_       = row;
    }

    QColor realce = palette().highlight().color();
    realce.setAlpha(110);
    item(row)->setBackground(QBrush(realce));
    pulseTimer_->start(PULSE_MS);
}

QColor ListaFalantes::corDoFalante(const QString& falanteId) const {
    return cores_.value(falanteId, Qt::gray);
}

void ListaFalantes::limpar() {
    editOriginal_.fill(u'\0');
    editOriginal_.clear();
    editando_ = false;
    // ID-30/ID-67: reinicia contadores e estado de pulse ao reciclar a lista
    // (nova sessão). Sem isso, o aviso de limite ficaria "grudado" entre sessões.
    if (pulseTimer_) pulseTimer_->stop();
    pulseRow_      = -1;
    pulseFundoOrig_ = QBrush();
    pacientes_     = 0;
    avisoEmitido_  = false;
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
