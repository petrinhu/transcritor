#include "frontend/janela_principal.hpp"
#include "frontend/setup_wizard.hpp"
#include "utils/logger.hpp"
#include <QApplication>
#include <QStyleFactory>
#include <QDebug>
#include <QSettings>

/**
 * @file main.cpp
 * @brief Ponto de entrada da aplicação
 * 
 * Inicializa Qt, aplica configurações globais e inicia UI.
 */

int main(int argc, char *argv[]) {
    // Inicializa aplicação Qt
    QApplication app(argc, argv);
    
    // Metadados da aplicação
    app.setApplicationName("Voice Medical Transcriber");
    app.setApplicationVersion("0.1.0");
    app.setOrganizationName("Dr. Petrus Silva Costa");
    app.setOrganizationDomain("drpetrus.top");
    
    // Estilo (Fusion para consistência cross-distro)
    app.setStyle(QStyleFactory::create("Fusion"));
    
    // Configura dark palette
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(30, 30, 30));
    palette.setColor(QPalette::WindowText, Qt::white);
    palette.setColor(QPalette::Base, QColor(20, 20, 20));
    palette.setColor(QPalette::AlternateBase, QColor(45, 45, 45));
    palette.setColor(QPalette::ToolTipBase, Qt::white);
    palette.setColor(QPalette::ToolTipText, Qt::white);
    palette.setColor(QPalette::Text, Qt::white);
    palette.setColor(QPalette::Button, QColor(53, 53, 53));
    palette.setColor(QPalette::ButtonText, Qt::white);
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Link, QColor(42, 130, 218));
    palette.setColor(QPalette::Highlight, QColor(42, 130, 218));
    palette.setColor(QPalette::HighlightedText, Qt::black);
    app.setPalette(palette);
    
    // Log inicial
    LOG_INFO("=== Voice Medical Transcriber iniciado ===");
    LOG_INFO(QString("Versão: %1").arg(app.applicationVersion()));

    // Verifica primeira execução
    QSettings settings;
    if (settings.value("geral/primeira_execucao", true).toBool()) {
        LOG_INFO("Primeira execução detectada. Iniciando Wizard...");
        SetupWizard wizard;
        if (wizard.exec() == QDialog::Rejected) {
            LOG_INFO("Wizard cancelado pelo usuário. Encerrando.");
            return 0;
        }
    }
    
    // Cria janela principal
    JanelaPrincipal janela;
    janela.show();
    
    LOG_INFO("Janela principal exibida");
    
    // Loop principal
    int resultado = app.exec();
    
    LOG_INFO("=== Aplicação encerrada ===");
    
    return resultado;
}
