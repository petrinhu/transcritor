#ifndef SETUP_WIZARD_HPP
#define SETUP_WIZARD_HPP

#include <QWizard>
#include <memory>

class QComboBox;
class QListWidget;
class QLabel;
class QProgressBar;
class QPushButton;
class GerenciadorModelos;

/**
 * @class SetupWizard
 * @brief Assistente de configuração inicial para o Transcritor Médico.
 */
class SetupWizard : public QWizard {
    Q_OBJECT

public:
    explicit SetupWizard(QWidget* parent = nullptr);
    ~SetupWizard() override;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

class WelcomePage : public QWizardPage {
    Q_OBJECT
public:
    explicit WelcomePage(QWidget* parent = nullptr);
};

class AudioPage : public QWizardPage {
    Q_OBJECT
public:
    explicit AudioPage(QWidget* parent = nullptr);
    bool validatePage() override;
private:
    QComboBox* comboDispositivos_;
};

class ModelPage : public QWizardPage {
    Q_OBJECT
public:
    explicit ModelPage(QWidget* parent = nullptr);
    bool isComplete() const override;
    bool validatePage() override;

private slots:
    void iniciarDownload();
    void atualizarProgresso(const QString& nome, float percentual);
    void downloadConcluido(const QString& nome);
    void downloadErro(const QString& nome, const QString& erro);

private:
    QListWidget* listaModelos_;
    QPushButton* btnDownload_;
    QProgressBar* barraProgresso_;
    QLabel* labelStatus_;
    std::unique_ptr<GerenciadorModelos> gerenciador_;
    bool baixado_ = false;
};

class FinishPage : public QWizardPage {
    Q_OBJECT
public:
    explicit FinishPage(QWidget* parent = nullptr);
};

#endif // SETUP_WIZARD_HPP
