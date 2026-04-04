#ifndef JANELA_PRINCIPAL_HPP
#define JANELA_PRINCIPAL_HPP

#include <QMainWindow>
#include <memory>
#include <vector>
#include <QString>

class QKeyEvent;

/**
 * @class JanelaPrincipal
 * @brief Janela principal da aplicação Transcritor Médico.
 */
class JanelaPrincipal : public QMainWindow {
    Q_OBJECT

public:
    explicit JanelaPrincipal(QWidget* parent = nullptr);
    ~JanelaPrincipal() override;

protected:
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void iniciarGravacao();
    void pararGravacao();
    void onCapturaIniciada();
    void onCapturaParada();
    void onCapturaErro(const QString& mensagem);
    void onDispositivoDesconectado();
    void onAmostrasProntas(const std::vector<int16_t>& amostras);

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
    void sobre();
    void abrirAjuda();

private:
    void setupActions();
    void setupUI();
    void setupMenu();
    void setupToolBar();
    void setupConexoes();
    void verificarHardware();
    void mostrarDialogoSessaoInicial();     // ID-25: escolher Nova ou Continuar sessão
    void verificarModelosDisponibilidade();  // ID-3-A: auto-detect modelos, abrir Wizard se faltam

    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // JANELA_PRINCIPAL_HPP
