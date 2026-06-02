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
     */
    explicit PainelConfiguracoes(QWidget* parent = nullptr,
                                 GerenciadorDicionario* dicionario = nullptr,
                                 GerenciadorEmbeddings* embeddings = nullptr);
    ~PainelConfiguracoes() override;

    // Getters para persistência
    [[nodiscard]] QString getMicrofone() const;
    [[nodiscard]] QString getModelo() const;
    [[nodiscard]] QString getPastaSaida() const;

public slots:
    void aceitarConfig();  // Salva config e fecha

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

private:
    void setupUi();
    void carregarConfiguracoes();
    void recarregarListaSiglas();

    // Construtores de Abas
    QWidget* createHardwareTab();
    QWidget* createIATab();
    QWidget* createUITab();
    QWidget* createDicionarioTab();   // ID-276
    QWidget* createPrivacidadeTab();  // ID-270

    QTabWidget* tabs_ = nullptr;
    QComboBox* comboMicrofone_ = nullptr;
    QComboBox* comboModelo_ = nullptr;
    
    QRadioButton* radioPastaPadrao_ = nullptr;
    QRadioButton* radioPastaDesktop_ = nullptr;
    QRadioButton* radioPastaCustom_ = nullptr;
    QLineEdit* editPastaSaida_ = nullptr;
    QPushButton* btnSelecionarPasta_ = nullptr;

    QLineEdit* editEmbeddingMedico_ = nullptr;
    QSpinBox* spinMaxFalantes_ = nullptr;
    QCheckBox* checkAutoInjetar_ = nullptr;
    QCheckBox* checkNotificacoes_ = nullptr;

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
    std::unique_ptr<GerenciadorDicionario> ownedDicionario_;
    std::unique_ptr<GerenciadorEmbeddings> ownedEmbeddings_;
};

