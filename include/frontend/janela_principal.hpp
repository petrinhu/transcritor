#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QVector>
#include <memory>
#include <vector>

class QKeyEvent;
class QListWidgetItem;
class AppBootstrap; // W5 ID-185: composition root injetado (forward-declare)

/**
 * @class JanelaPrincipal
 * @brief Janela principal da aplicação Transcritor Médico.
 */
class JanelaPrincipal : public QMainWindow {
    Q_OBJECT

public:
    /**
     * @brief Construtor legado — monta a infraestrutura internamente.
     *
     * Cria um AppBootstrap próprio (owned) e o monta. Mantido para compatibilidade;
     * o caminho preferido é o ctor por injeção abaixo (W5 ID-185 Fase 1).
     */
    explicit JanelaPrincipal(QWidget* parent = nullptr);

    /**
     * @brief Construtor por injeção (W5 ID-185 Fase 1) — recebe o composition root.
     *
     * A infraestrutura (Foundation, banco, cache, dicionário, cripto, formatadores)
     * já foi montada por @p bootstrap em main(). A janela recebe ponteiros
     * NÃO-owning; o bootstrap deve sobreviver à janela (declarado antes em main).
     */
    explicit JanelaPrincipal(AppBootstrap* bootstrap, QWidget* parent = nullptr);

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
    void exportarDiarizadoSrtTxt(); // ID-SDD-TASK3: exporta SRT + TXT em par atomico
    void alternarModoMini();
    void alternarPrivacidade();
    void adicionarTermoDicionario();
    void realizarBackupEmergencia();
    void verificarSessaoPerdida();
    void atualizarStatusHardware();
    void sobre();
    void abrirAjuda();

    // ID-27-28-29: slots de data model e historico
    void onSessaoCarregada(QVector<SegmentoTranscricao> segmentos, QMap<QString, QString> aliases);
    void onFalanteRenomeado(const QString& falanteId, const QString& novoNome);
    void onHistoricoItemClicado(QListWidgetItem* item);

    // ID-347: texto parcial ao vivo (decode intermediário) — linha provisória no editor.
    void onTranscricaoIntermediaria(const QString& textoParcial);

    // ID-293c: gestão nominal em runtime + reconciliação reversível.
    void onFalanteAdicionadoManual(const QString& falanteId, const QString& displayName);
    void onFalanteRemovido(const QString& falanteId);
    void onFalantesFundidos(const QString& idOrigem, const QString& idDestino);
    void desfazerUltimoMerge();

private:
    void setupActions();
    void setupUI();
    void setupMenu();
    void setupToolBar();
    void setupConexoes();
    void verificarHardware();
    void mostrarDialogoSessaoInicial();      // ID-25: escolher Nova ou Continuar sessão
    bool mostrarDialogoSessaoInterrompida(); // ID-76: crash recovery (Retomar/Descartar)
    void verificarModelosDisponibilidade();  // ID-3-A: auto-detect modelos, abrir Wizard se faltam

    /**
     * ID-306: gate de ajuste GPU ANTES de iniciar a captura.
     *
     * Avalia se o modelo STT selecionado cabe na VRAM (MotorWhisper::avaliarModeloNaGpu
     * via PoliticaModeloGpu). Se couber, libera direto. Se não couber, mostra o
     * DialogoModeloGpu (bloqueante) com 3 escolhas e age conforme:
     *   - Usar na CPU   → forcarCpuNaProximaCarga(true), grava;
     *   - Trocar modelo → abre Configurações → Modelos, NÃO grava;
     *   - Cancelar      → NÃO grava.
     *
     * Não repete o diálogo na mesma sessão para o mesmo modelo (escolhaGpuFeitaPara_).
     *
     * @return true se a captura deve prosseguir; false se deve abortar.
     */
    bool verificarAjusteGpuAntesDeGravar();
    void _renderizarEditor(); // ID-27: re-render completo do editor com rich-text

    /**
     * ID-347: remove do editor o bloco da linha provisória (texto parcial ao vivo),
     * se houver. Idempotente: no-op quando não há linha provisória ativa. Usado antes
     * do append final (`novaTranscricao`) e nas limpezas (parar/recarregar sessão)
     * para nunca deixar um bloco provisório órfão. Mantém o flag de estado coerente.
     */
    void _removerLinhaProvisoria();
    void _rolarParaFim(); // ID-347: mantém o editor no fim (UX de ditado ao vivo)

    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
