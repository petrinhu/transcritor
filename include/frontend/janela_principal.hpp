#pragma once

#include <QMainWindow>
#include <memory>
#include <vector>
#include <QString>
#include <QVector>
#include <QMap>
#include "foundation/segmento_transcricao.hpp"

class QKeyEvent;
class QListWidgetItem;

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

    // ID-27-28-29: slots de data model e historico
    void onSessaoCarregada(QVector<SegmentoTranscricao> segmentos,
                           QMap<QString,QString> aliases);
    void onFalanteRenomeado(const QString& falanteId, const QString& novoNome);
    void onHistoricoItemClicado(QListWidgetItem* item);

private:
    void setupActions();
    void setupUI();
    void setupMenu();
    void setupToolBar();
    void setupConexoes();
    void verificarHardware();
    void mostrarDialogoSessaoInicial();     // ID-25: escolher Nova ou Continuar sessão
    bool mostrarDialogoSessaoInterrompida(); // ID-76: crash recovery (Retomar/Descartar)
    void verificarModelosDisponibilidade();  // ID-3-A: auto-detect modelos, abrir Wizard se faltam
    void _renderizarEditor();               // ID-27: re-render completo do editor com rich-text

    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

