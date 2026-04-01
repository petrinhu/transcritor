#ifndef JANELA_PRINCIPAL_HPP
#define JANELA_PRINCIPAL_HPP

#include <QMainWindow>
#include <memory>

class QKeyEvent;
class QAction;

/**
 * @brief Janela principal da aplicação
 * 
 * Responsabilidade única: Gerenciar interface principal e orquestrar UI
 * 
 * Segue SRP e DIP - delega processamento para middleware/backend
 */
class JanelaPrincipal : public QMainWindow {
    Q_OBJECT

public:
    explicit JanelaPrincipal(QWidget* parent = nullptr);
    ~JanelaPrincipal() override;

private slots:
    void iniciarGravacao();
    void pararGravacao();
    void abrirConfiguracoes();
    void abrirArquivo();
    void alternarTema();
    void copiarParaClipboard();
    void exportarTranscricao();
    void alternarModoMini();
    void alternarPrivacidade();
    void adicionarTermoDicionario();
    void realizarBackupEmergencia();
    void verificarSessaoPerdida();
    void atualizarStatusHardware();
    void alternarModoMini(); // Duplicado, removendo
    void onCapturaIniciada();
    void onCapturaParada();
    void onCapturaErro(const QString& mensagem);
    void onDispositivoDesconectado();
    void sobre();
    void abrirAjuda();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setupActions();
    void setupUI();
    void setupMenu();
    void setupToolBar();
    void setupConexoes();
    void verificarHardware();

    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // JANELA_PRINCIPAL_HPP
