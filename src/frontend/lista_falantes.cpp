#include "frontend/lista_falantes.hpp"
#include <QVBoxLayout>
#include <QListWidget>
#include <QDebug>
#include <QFont>

ListaFalantes::ListaFalantes(QWidget* parent)
    : QWidget(parent)
    , lista_(new QListWidget(this))
    , timerPulso_(new QTimer(this)) {
    
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(lista_);
    
    // Configurar animação de pulso
    connect(timerPulso_, &QTimer::timeout, this, &ListaFalantes::animarPulso);
    timerPulso_->setInterval(500); // 500ms para o efeito de piscar
    
    // Adicionar médico como padrão
    adicionarFalante("médico", Qt::blue);
    
    connect(lista_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        emit falanteSelecionado(item->text().replace(" •", ""));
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
        if (item->text().replace(" •", "") == nome) {
            item->setForeground(cor);
            break;
        }
    }
}

void ListaFalantes::removerFalante(const QString& nome) {
    if (!cores_.contains(nome)) return;
    
    cores_.remove(nome);
    if (falanteAtivo_ == nome) {
        setFalanteAtivo("");
    }
    
    for (int i = 0; i < lista_->count(); ++i) {
        auto* item = lista_->item(i);
        if (item->text().replace(" •", "") == nome) {
            delete item;
            break;
        }
    }
}

void ListaFalantes::limpar() {
    timerPulso_->stop();
    falanteAtivo_.clear();
    cores_.clear();
    lista_->clear();
    adicionarFalante("médico", Qt::blue);
}

void ListaFalantes::setFalanteAtivo(const QString& nome) {
    if (falanteAtivo_ == nome) return;
    
    // Limpar anterior
    for (int i = 0; i < lista_->count(); ++i) {
        auto* item = lista_->item(i);
        QString pureName = item->text().replace(" •", "");
        item->setText(pureName);
        QFont font = item->font();
        font.setBold(false);
        item->setFont(font);
    }
    
    falanteAtivo_ = nome;
    
    if (falanteAtivo_.isEmpty()) {
        timerPulso_->stop();
    } else {
        timerPulso_->start();
    }
}

void ListaFalantes::animarPulso() {
    if (falanteAtivo_.isEmpty()) return;
    
    pulsoEstado_ = !pulsoEstado_;
    
    for (int i = 0; i < lista_->count(); ++i) {
        auto* item = lista_->item(i);
        if (item->text().replace(" •", "") == falanteAtivo_) {
            // Efeito visual: bold + bolinha
            QFont font = item->font();
            font.setBold(pulsoEstado_);
            item->setFont(font);
            
            if (pulsoEstado_) {
                item->setText(falanteAtivo_ + " •");
            } else {
                item->setText(falanteAtivo_);
            }
            break;
        }
    }
}
