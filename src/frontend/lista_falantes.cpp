// src/frontend/lista_falantes.cpp
#include "frontend/lista_falantes.hpp"
#include "utils/settings_keys.hpp"
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QInputDialog>
#include <QListWidgetItem>
#include <QMenu>
#include <QPainter>
#include <QStyledItemDelegate>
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

ListaFalantes::ListaFalantes(QWidget* parent) : QListWidget(parent) {
    setItemDelegate(new FalanteDelegate(this));
    setMouseTracking(true);
    connect(this, &QListWidget::itemDoubleClicked, this, &ListaFalantes::onItemDoubleClicked);
    connect(this, &QListWidget::itemChanged, this, &ListaFalantes::onItemChanged);
}

void ListaFalantes::adicionarFalante(const QString& falanteId, const QString& displayName,
                                     const QColor& cor) {
    auto* item = new QListWidgetItem(displayName, this);
    item->setForeground(cor);
    item->setData(Qt::UserRole, falanteId);
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    cores_[falanteId] = cor;

    // ID-30 / R2-T1: contabiliza falantes (pessoa_x) e dispara o aviso ao teto. NÃO há
    // mais médico — a diarização é clustering puro, todos os falantes são pessoas
    // genéricas para contagem/cor. "Desconhecido" é o id usado quando o embedding é
    // vazio (frame sem áudio) — tratá-lo como gatilho garante o aviso mesmo que a UI
    // não tenha visto os slots intermediários.
    const bool ehEstourado =
        falanteId.compare(QLatin1String(SK::kFalanteDesconhecido), Qt::CaseInsensitive) == 0;
    if (!ehEstourado)
        ++pacientes_;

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

void ListaFalantes::renomearFalante(const QString& falanteId, const QString& novoDisplayName) {
    if (novoDisplayName.trimmed().isEmpty())
        return;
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

QString ListaFalantes::adicionarFalanteManual(const QString& displayName) {
    // Id sintético rastreável. O gate 293b trata MANUAL_\d+ como genérico: se o
    // médico já forneceu um nome real aqui, o display NÃO é genérico e passa; se
    // veio vazio, cai no fallback MANUAL_N e o gate exige nomear depois.
    const QString id = QStringLiteral("MANUAL_%1").arg(++contadorManual_);
    const QString nome = displayName.trimmed().isEmpty() ? id : displayName.trimmed();

    // Cor estável derivada do índice manual (HSV espalhado pela roda de cores).
    QColor cor = QColor::fromHsv((contadorManual_ * 47) % 360, 180, 210);
    adicionarFalante(id, nome, cor);
    emit falanteAdicionadoManual(id, nome);
    return id;
}

void ListaFalantes::removerFalante(const QString& falanteId) {
    for (int i = 0; i < count(); ++i) {
        if (item(i)->data(Qt::UserRole).toString() == falanteId) {
            // R2-T1: clustering puro — todo falante (pessoa_x) conta; só "Desconhecido"
            // (embedding vazio) fica fora da contagem de teto.
            const bool ehEstourado = falanteId.compare(QLatin1String(SK::kFalanteDesconhecido),
                                                       Qt::CaseInsensitive) == 0;
            if (!ehEstourado && pacientes_ > 0)
                --pacientes_;

            // LGPD: zera a chave do mapa de cores antes de remover.
            if (auto it = cores_.find(falanteId); it != cores_.end()) {
                const_cast<QString&>(it.key()).fill(QChar(0));
                cores_.erase(it);
            }
            delete takeItem(i);
            emit falanteRemovido(falanteId);
            return;
        }
    }
}

void ListaFalantes::fundirFalantes(const QString& idOrigem, const QString& idDestino) {
    if (idOrigem == idDestino)
        return;
    // Tira o item de origem da lista (a fala migra para o destino via redirect
    // na janela). Não decrementa pacientes_ além do que removerFalante já faz:
    // reusa a remoção para manter contadores e LGPD coerentes, mas emite o sinal
    // de FUSÃO (não o de remoção) para a janela aplicar o redirect reversível.
    for (int i = 0; i < count(); ++i) {
        if (item(i)->data(Qt::UserRole).toString() == idOrigem) {
            // R2-T1: clustering puro — todo falante (pessoa_x) conta; só "Desconhecido"
            // (embedding vazio) fica fora da contagem de teto.
            const bool ehEstourado =
                idOrigem.compare(QLatin1String(SK::kFalanteDesconhecido), Qt::CaseInsensitive) == 0;
            if (!ehEstourado && pacientes_ > 0)
                --pacientes_;

            if (auto it = cores_.find(idOrigem); it != cores_.end()) {
                const_cast<QString&>(it.key()).fill(QChar(0));
                cores_.erase(it);
            }
            delete takeItem(i);
            break;
        }
    }
    emit falantesFundidos(idOrigem, idDestino);
}

void ListaFalantes::aplicarRealceAvisoTeto() {
    // Aviso visual FORTE e não-bloqueante (spec #5): borda âmbar no widget todo.
    // Não usa modal nem desabilita nada. Reversível ao limpar().
    setStyleSheet(QStringLiteral("ListaFalantes { border: 2px solid #e67e22; "
                                 "background-color: rgba(230,126,34,0.06); }"));
}

void ListaFalantes::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu(this);
    menu.setObjectName("menuFalantes");

    auto* actAdicionar = menu.addAction(QString::fromUtf8("Adicionar falante\xe2\x80\xa6"));
    actAdicionar->setObjectName("actAdicionarFalante");

    QListWidgetItem* alvo = itemAt(event->pos());
    QAction* actRemover = nullptr;
    QMenu* subFundir = nullptr;
    if (alvo) {
        const QString idAlvo = alvo->data(Qt::UserRole).toString();
        menu.addSeparator();

        actRemover = menu.addAction(QStringLiteral("Remover"));
        actRemover->setObjectName("actRemoverFalante");

        subFundir = menu.addMenu(QString::fromUtf8("Fundir com\xe2\x80\xa6"));
        subFundir->setObjectName("menuFundirCom");
        for (int i = 0; i < count(); ++i) {
            const QString idDestino = item(i)->data(Qt::UserRole).toString();
            if (idDestino == idAlvo)
                continue;
            QAction* aDest = subFundir->addAction(item(i)->text());
            aDest->setData(idDestino);
        }
        if (subFundir->isEmpty())
            subFundir->setEnabled(false);
    }

    QAction* escolhido = menu.exec(event->globalPos());
    if (!escolhido)
        return;

    if (escolhido == actAdicionar) {
        bool ok = false;
        const QString nome = QInputDialog::getText(this, QStringLiteral("Adicionar falante"),
                                                   QStringLiteral("Nome do falante:"),
                                                   QLineEdit::Normal, QString(), &ok);
        if (ok)
            adicionarFalanteManual(nome);
        return;
    }
    if (alvo && escolhido == actRemover) {
        removerFalante(alvo->data(Qt::UserRole).toString());
        return;
    }
    if (alvo && subFundir && escolhido->parent() == subFundir) {
        fundirFalantes(alvo->data(Qt::UserRole).toString(), escolhido->data().toString());
        return;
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
    if (row < 0 || row >= count())
        return;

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
        pulseRow_ = row;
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
    if (pulseTimer_)
        pulseTimer_->stop();
    pulseRow_ = -1;
    pulseFundoOrig_ = QBrush();
    pacientes_ = 0;
    avisoEmitido_ = false;
    contadorManual_ = 0;
    setStyleSheet(QString()); // ID-293c: remove o realce de aviso de teto
    // LGPD: zerar chaves (falanteId) antes de desalocar
    for (auto it = cores_.begin(); it != cores_.end(); ++it)
        const_cast<QString&>(it.key()).fill(QChar(0));
    cores_.clear();
    clear();
}

void ListaFalantes::onItemDoubleClicked(QListWidgetItem* item) {
    if (!item)
        return;
    editOriginal_ = item->text();
    editando_ = true;
    editItem(item);
}

void ListaFalantes::onItemChanged(QListWidgetItem* item) {
    if (!editando_ || !item)
        return;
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
