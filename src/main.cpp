#include "app/app_bootstrap.hpp"
#include "frontend/janela_principal.hpp"
#include "frontend/setup_wizard.hpp"
#include "middleware/anonimizador_lgpd.hpp"
#include "utils/logger.hpp"
#include <QApplication>
#include <QSettings>
#include <QStyleFactory>

/**
 * @file main.cpp
 * @brief Ponto de entrada da aplicação
 *
 * Inicializa Qt, aplica configurações globais e inicia UI.
 */

/**
 * @brief Handler global de mensagens Qt (ID-151).
 *
 * Roteia qDebug/qInfo/qWarning/qCritical para o Logger, que anonimiza (LGPD)
 * antes de escrever em stderr/arquivo. Sem isso, qDebug vazaria PII crua para
 * o journald. O Logger NÃO usa qXxx internamente → sem recursão.
 */
static void handlerMensagensQt(QtMsgType tipo, const QMessageLogContext&, const QString& msg) {
    switch (tipo) {
    case QtDebugMsg:
        Logger::instancia().debug(msg);
        break;
    case QtInfoMsg:
        Logger::instancia().info(msg);
        break;
    case QtWarningMsg:
        Logger::instancia().warning(msg);
        break;
    case QtCriticalMsg:
    case QtFatalMsg:
        Logger::instancia().error(msg);
        break;
    }
}

int main(int argc, char* argv[]) {
    // Os recursos Qt (QSS de tema, dicionários :/data/*.json, ícones) são compilados
    // DENTRO da static lib `transcritor_core`. Recursos em static lib NÃO se
    // auto-inicializam — o linker descarta os símbolos do construtor global do .qrc.
    // Sem este Q_INIT_RESOURCE o prefixo `:/` fica vazio em runtime: o tema (QSS) não
    // carrega (app herda o dark do KDE) e o fallback de siglas/medicamentos quebra.
    // O argumento = basename do .qrc sem extensão (resources/resources.qrc → resources).
    Q_INIT_RESOURCE(resources);

    // LGPD (ID-151): injeta anonimizador no Logger e captura todas as mensagens Qt
    // ANTES de qualquer log, para que nada vaze em claro para o journald.
    Logger::instancia().definirAnonimizador([](const QString& s) {
        static MascaradorPII anon; // regras imutáveis pós-construção (thread-safe p/ leitura)
        return anon.anonimizar(s);
    });
    qInstallMessageHandler(handlerMensagensQt);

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

    // Exibe Wizard conforme preferência do usuário (padrão: sempre exibir)
    if (SetupWizard::deveExibir()) {
        LOG_INFO("Exibindo Wizard de configuração...");
        SetupWizard wizard;
        // Wizard OBRIGATÓRIO no primeiro uso: o cancelamento está bloqueado dentro
        // do próprio wizard (reject()/closeEvent() ignorados enquanto !jaConcluiuSetup).
        // Defensivo: se ainda assim o exec() retornar Rejected sem o setup ter sido
        // concluído, encerramos. Após a 1ª conclusão, cancelar segue e o app abre.
        if (wizard.exec() == QDialog::Rejected && !SetupWizard::jaConcluiuSetup()) {
            LOG_INFO("Wizard cancelado no primeiro uso. Encerrando.");
            return 0;
        }
    }

    // W5 ID-185 Fase 2: monta a infraestrutura no composition root e INJETA na janela.
    // O bootstrap é declarado ANTES da janela → vive mais que ela (acessores
    // devolvem ponteiros não-owning; o bootstrap continua dono). Em modo degradado
    // (keyring inacessível) montar() retorna false, mas a UI ainda abre (decisão do
    // líder, W5): Foundation/formatadores/dicionário ficam montados.
    AppBootstrap bootstrap;
    if (!bootstrap.montar())
        LOG_WARNING("Infraestrutura em modo degradado (keyring inacessível) — banco indisponível");

    JanelaPrincipal janela(&bootstrap);
    janela.show();

    LOG_INFO("Janela principal exibida");

    // Loop principal
    int resultado = app.exec();

    LOG_INFO("=== Aplicação encerrada ===");

    return resultado;
}
