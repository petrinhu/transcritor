#ifndef PAINEL_CONFIGURACOES_HPP
#define PAINEL_CONFIGURACOES_HPP

#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QTabWidget;
class QCheckBox;

class QRadioButton;
class QButtonGroup;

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
    explicit PainelConfiguracoes(QWidget* parent = nullptr);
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

private:
    void setupUi();
    void carregarConfiguracoes();
    
    // Construtores de Abas
    QWidget* createHardwareTab();
    QWidget* createIATab();
    QWidget* createUITab();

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
};

#endif // PAINEL_CONFIGURACOES_HPP
