#pragma once

#include <QDialog>
#include <memory>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QTabWidget;
class QCheckBox;
class QListWidget;

class QRadioButton;
class QButtonGroup;

class GerenciadorDicionario;
class GerenciadorEmbeddings;
class IDownloadModelos;
class RepositorioPerfilVoz; // W-M3/T6: segundo artefato do perfil de voz (perfil_voz_medico.enc)

/**
 * @class PainelConfiguracoes
 * @brief Diálogo de configurações do aplicativo organizado em abas
 *
 * Camada: Frontend
 * Responsabilidade: Interface para Hardware, IA e UI
 */
class PainelConfiguracoes : public QDialog {
    Q_OBJECT

public:
    /**
     * @brief Constrói o painel de configurações.
     *
     * @param parent Widget pai (ownership Qt).
     * @param dicionario Porta para CRUD de siglas (aba Dicionário, ID-276). Não-owning;
     *        se nullptr, o painel cria uma instância própria (composition root é a UI).
     * @param embeddings Gerenciador do template biométrico (revogação, ID-270). Não-owning;
     *        se nullptr, o painel cria uma instância própria — a revogação só toca o path
     *        canônico (caminhoEmbeddingMedico) + QSettings, não exige estado vivo do motor.
     * @param download Porta de download/presença de modelos (BUG 2). Não-owning; o
     *        composition root passa o GerenciadorModelos. O combo de modelo STT lista
     *        SOMENTE modelos baixados (modeloPresente). Se nullptr (teste de widget
     *        puro), o combo cai no comportamento legado (lista estática).
     * @param perfilVoz Repositório NOVO do perfil de voz (W-M3/T3, perfil_voz_medico.enc).
     *        Não-owning; se nullptr, o painel cria uma instância própria — RepositorioPerfilVoz()
     *        sem args resolve a chave-mestra do processo sozinho (mesmo padrão de ownership
     *        duplo de embeddings_). Usado só em revogarPerfilVoz() (ID-270 estendido): a
     *        revogação agora limpa OS DOIS artefatos (legado + novo).
     */
    explicit PainelConfiguracoes(QWidget* parent = nullptr,
                                 GerenciadorDicionario* dicionario = nullptr,
                                 GerenciadorEmbeddings* embeddings = nullptr,
                                 IDownloadModelos* download = nullptr,
                                 RepositorioPerfilVoz* perfilVoz = nullptr);
    ~PainelConfiguracoes() override;

    // Getters para persistência
    [[nodiscard]] QString getMicrofone() const;
    [[nodiscard]] QString getModelo() const;
    [[nodiscard]] QString getPastaSaida() const;

public slots:
    void aceitarConfig(); // Salva config e fecha

private slots:
    void selecionarPasta();
    void detectarModelos();
    void detectarMicrofones();
    void atualizarEstadoPasta();

    // ID-276: aba Dicionário
    void adicionarSiglaDicionario();
    void removerSiglaDicionario();

    // ID-270: revogação do perfil de voz
    void revogarPerfilVoz();

    // BUG 2: reabre o assistente de download de modelos (quando nenhum está baixado).
    void abrirAssistenteModelos();

private:
    void setupUi();
    void carregarConfiguracoes();
    void recarregarListaSiglas();
    // BUG 2: (re)popula comboModelo_ apenas com modelos baixados (via download_);
    // sem nenhum, exibe um item desabilitado e revela o botão do assistente.
    void popularModelosBaixados();

    // Construtores de Abas
    QWidget* createHardwareTab();
    QWidget* createIATab();
    QWidget* createUITab();
    QWidget* createDicionarioTab();  // ID-276
    QWidget* createPrivacidadeTab(); // ID-270

    QTabWidget* tabs_ = nullptr;
    QComboBox* comboMicrofone_ = nullptr;
    QComboBox* comboModelo_ = nullptr;
    QComboBox* comboAcompanhantes_ = nullptr; // ID-351: 0, 1 ou 2 acompanhantes

    QRadioButton* radioPastaPadrao_ = nullptr;
    QRadioButton* radioPastaDesktop_ = nullptr;
    QRadioButton* radioPastaCustom_ = nullptr;
    QLineEdit* editPastaSaida_ = nullptr;
    QPushButton* btnSelecionarPasta_ = nullptr;

    QLineEdit* editEmbeddingMedico_ = nullptr;
    QSpinBox* spinMaxFalantes_ = nullptr;
    QCheckBox* checkAutoInjetar_ = nullptr;
    QCheckBox* checkNotificacoes_ = nullptr;

    // BUG 2: botão (oculto por padrão) que reabre o assistente de download quando
    // nenhum modelo está baixado.
    QPushButton* btnAbrirAssistenteModelos_ = nullptr;

    // ID-276: aba Dicionário
    QLineEdit* editSigla_ = nullptr;
    QLineEdit* editSignificado_ = nullptr;
    QPushButton* btnAdicionarSigla_ = nullptr;
    QPushButton* btnRemoverSigla_ = nullptr;
    QListWidget* listaSiglas_ = nullptr;

    // ID-270: privacidade
    QPushButton* btnRevogarPerfil_ = nullptr;

    // Dependências injetadas (não-owning quem aponta; owned_* segura o fallback).
    GerenciadorDicionario* dicionario_ = nullptr;
    GerenciadorEmbeddings* embeddings_ = nullptr;
    IDownloadModelos* download_ = nullptr;      // BUG 2: presença/lista de modelos (não-owning)
    RepositorioPerfilVoz* perfilVoz_ = nullptr; // W-M3/T6: segundo artefato da revogação
    std::unique_ptr<GerenciadorDicionario> ownedDicionario_;
    std::unique_ptr<GerenciadorEmbeddings> ownedEmbeddings_;
    std::unique_ptr<RepositorioPerfilVoz> ownedPerfilVoz_;
};
