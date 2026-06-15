#include "mini_painel.hpp"
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

MiniPainel::MiniPainel(QWidget* parent) : QWidget(parent) {
    // Configurações críticas para Always-on-top em Wayland/KDE
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);

    setupUI();
    setMinimumSize(220, 80);
}

MiniPainel::~MiniPainel() = default;

void MiniPainel::setupUI() {
    auto* container = new QWidget(this);
    container->setObjectName("mini_container");
    container->setStyleSheet("#mini_container { "
                             "   background-color: #31363b; "
                             "   border: 1px solid #3daee9; "
                             "   border-radius: 10px; "
                             "}");

    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 5, 8, 5);
    layout->setSpacing(5);

    auto* topRow = new QHBoxLayout();
    m_labelStatus = new QLabel("Pronto");
    m_labelStatus->setStyleSheet("color: white; font-size: 11px;");

    m_btnRestaurar = new QPushButton("⇱");
    m_btnRestaurar->setIcon(QIcon(":/icons/restore.png"));
    m_btnRestaurar->setFixedSize(22, 22);
    m_btnRestaurar->setStyleSheet("background-color: #4d5052; color: white; border-radius: 3px;");

    topRow->addWidget(m_labelStatus);
    topRow->addStretch();
    topRow->addWidget(m_btnRestaurar);

    auto* bottomRow = new QHBoxLayout();
    m_btnGravar = new QPushButton("🎤 GRAVAR");
    m_btnGravar->setIcon(QIcon(":/icons/record.png"));
    m_btnGravar->setFixedHeight(32);
    m_btnGravar->setStyleSheet(
        "background-color: #27ae60; color: white; font-weight: bold; border-radius: 5px;");

    m_barraVolume = new QProgressBar();
    m_barraVolume->setFixedHeight(8);
    m_barraVolume->setRange(0, 100);
    m_barraVolume->setTextVisible(false);
    m_barraVolume->setStyleSheet("QProgressBar { background-color: #232629; border: none; } "
                                 "QProgressBar::chunk { background-color: #3daee9; }");

    bottomRow->addWidget(m_btnGravar);

    layout->addLayout(topRow);
    layout->addWidget(m_barraVolume);
    layout->addLayout(bottomRow);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->addWidget(container);

    connect(m_btnGravar, &QPushButton::clicked, this, [this]() {
        if (m_btnGravar->text().contains("GRAVAR"))
            emit solicitarGravacao();
        else
            emit solicitarParada();
    });

    connect(m_btnRestaurar, &QPushButton::clicked, this, &MiniPainel::solicitarRestaurar);
}

void MiniPainel::setGravando(bool gravando) {
    if (gravando) {
        m_btnGravar->setText("⏹ PARAR");
        m_btnGravar->setStyleSheet(
            "background-color: #da4453; color: white; font-weight: bold; border-radius: 5px;");
    } else {
        m_btnGravar->setText("🎤 GRAVAR");
        m_btnGravar->setStyleSheet(
            "background-color: #27ae60; color: white; font-weight: bold; border-radius: 5px;");
    }
}

void MiniPainel::atualizarVolume(float nivel) {
    m_barraVolume->setValue(static_cast<int>(nivel * 100));
}

void MiniPainel::atualizarStatus(const QString& status) {
    m_labelStatus->setText(status);
}

void MiniPainel::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton)
        m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
    event->accept();
}

void MiniPainel::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton)
        move(event->globalPosition().toPoint() - m_dragPos);
    event->accept();
}

#include <QKeyEvent>

void MiniPainel::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        if (m_btnGravar->text().contains("PARAR")) { // Está gravando
            emit solicitarParada(); // Na verdade, aqui o MiniPainel pedirá para pausar via sinais
                                    // futuramente, ou mudamos a lógica para toggle de pausa.
        } else if (m_btnGravar->text().contains("RETOMAR")) {
            emit solicitarGravacao();
        }
        return;
    }
    QWidget::keyPressEvent(event);
}
