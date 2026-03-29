#include "frontend/lista_falantes.hpp"
#include <QVBoxLayout>
#include <QListWidget>
#include <QDebug>

ListaFalantes::ListaFalantes(QWidget* parent)
    : QWidget(parent)
    , lista_(new QListWidget(this)) {
    
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(lista_);
    
    // Adicionar médico como padrão
    adicionarFalante("médico", Qt::blue);
    
    connect(lista_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        emit falanteSelecionado(item->text());
    });
}

ListaFalantes::~ListaFalantes() = default;

void ListaFalantes::adicionarFalante(const QString& nome, const QColor& cor) {
    if (cores_.contains(nome)) return;
    
    cores_[nome] = cor;
    auto* item = new QListWidgetItem(nome, lista_);
    item->setForeground(cor);
}

void ListaFalantes::atualizarCor(const QString& nome, const QColor& cor) {
    if (!cores_.contains(nome)) return;
    
    cores_[nome] = cor;
    for (int i = 0; i < lista_->count(); ++i) {
        auto* item = lista_->item(i);
        if (item->text() == nome) {
            item->setForeground(cor);
            break;
        }
    }
}

void ListaFalantes::removerFalante(const QString& nome) {
    if (!cores_.contains(nome)) return;
    
    cores_.remove(nome);
    for (int i = 0; i < lista_->count(); ++i) {
        auto* item = lista_->item(i);
        if (item->text() == nome) {
            delete item;
            break;
        }
    }
}

void ListaFalantes::limpar() {
    cores_.clear();
    lista_->clear();
    // readicionar médico
    adicionarFalante("médico", Qt::blue);
}
