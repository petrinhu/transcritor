#include "frontend/janela_ajuda.hpp"
#include <QVBoxLayout>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QPushButton>

JanelaAjuda::JanelaAjuda(QWidget* parent) : QDialog(parent) {
    setupUI();
    carregarReadme();
}

void JanelaAjuda::setupUI() {
    setWindowTitle("Ajuda do Transcritor Médico");
    resize(800, 600);
    
    auto* layout = new QVBoxLayout(this);
    
    visualizador_ = new QTextBrowser(this);
    visualizador_->setOpenExternalLinks(true);
    visualizador_->setSearchPaths({QDir::currentPath()});
    
    // Configura o visualizador para renderizar Markdown
    visualizador_->setMarkdown(""); // Limpa inicial
    
    layout->addWidget(visualizador_);
    
    auto* btnFechar = new QPushButton("Fechar", this);
    btnFechar->setStyleSheet("padding: 6px 20px; font-weight: bold;");
    connect(btnFechar, &QPushButton::clicked, this, &QDialog::accept);
    
    layout->addWidget(btnFechar, 0, Qt::AlignRight);
}

void JanelaAjuda::carregarReadme() {
    // Busca o README.md no diretório atual (onde o app roda no Fedora)
    // Tenta primeiro no root do projeto (desenvolvimento), depois no local de instalação
    QString path = "README.md";
    if (!QFile::exists(path)) {
        path = "../README.md"; // Se estiver rodando do build/
    }
    
    QFile file(path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        visualizador_->setMarkdown(in.readAll());
        file.close();
    } else {
        visualizador_->setHtml("<h2>Erro</h2><p>Não foi possível carregar o arquivo README.md para exibição.</p>");
    }
}
