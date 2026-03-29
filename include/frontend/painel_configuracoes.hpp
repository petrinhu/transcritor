#ifndef PAINEL_CONFIGURACOES_HPP
#define PAINEL_CONFIGURACOES_HPP

#include <QWidget>
#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QPushButton;

/**
 * @class PainelConfiguracoes
 * @brief Diálogo de configurações do aplicativo
 * 
 * Camada: Frontend
 * Responsabilidade: UI para mic, modelo, pasta de saída, embedding médico
 */
class PainelConfiguracoes : public QDialog {
    Q_OBJECT

public:
    explicit PainelConfiguracoes(QWidget* parent = nullptr);
    ~PainelConfiguracoes() override;

    // Getters
    [[nodiscard]] QString getMicrofone() const;
    [[nodiscard]] QString getModelo() const;
    [[nodiscard]] QString getPastaSaida() const;
    [[nodiscard]] bool temEmbeddingMedico() const;

public slots:
    void aceitarConfig();  // Salva config e fecha

private slots:
    void selecionarPasta();
    void detectarModelos();
    void detectarMicrofones();

private:
    void setupUi();
    void carregarConfiguracoes();

    QComboBox* comboMicrofone_ = nullptr;
    QComboBox* comboModelo_ = nullptr;
    QLineEdit* editPastaSaida_ = nullptr;
    QLineEdit* editEmbeddingMedico_ = nullptr;
    QPushButton* btnPasta_ = nullptr;
    QPushButton* btnTreinarMedico_ = nullptr;
    QSpinBox* spinMaxFalantes_ = nullptr;
};

#endif // PAINEL_CONFIGURACOES_HPP
