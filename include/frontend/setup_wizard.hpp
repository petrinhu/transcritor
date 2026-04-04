#ifndef SETUP_WIZARD_HPP
#define SETUP_WIZARD_HPP

#include <QWizard>
#include <memory>

class QCheckBox;
class QComboBox;
class QListWidget;
class QLabel;
class QProgressBar;
class QPushButton;
class QLineEdit;
class QFrame;
class GerenciadorModelos;

/**
 * @class SetupWizard
 * @brief Assistente de configuração — exibido ao iniciar conforme preferência do usuário.
 *
 * ID 20: lógica "mostrar ao iniciar" com checkbox padrão ✅.
 * Chave QSettings: "geral/exibir_wizard_ao_iniciar" (padrão: true).
 * A preferência é salva SOMENTE ao aceitar (Finish), nunca ao cancelar.
 */
class SetupWizard : public QWizard {
    Q_OBJECT

public:
    explicit SetupWizard(QWidget* parent = nullptr);
    ~SetupWizard() override;

    /** Retorna true se o wizard deve ser exibido ao iniciar (lê QSettings). */
    static bool deveExibir();

private slots:
    void salvarPreferencia();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

// ── Páginas ───────────────────────────────────────────────────────────────────

class WelcomePage : public QWizardPage {
    Q_OBJECT
public:
    explicit WelcomePage(QWidget* parent = nullptr);

    /** Retorna o estado atual do checkbox "Exibir ao iniciar". */
    bool mostrarSempre() const;

private:
    QCheckBox* checkMostrar_ = nullptr;
};

class AudioPage : public QWizardPage {
    Q_OBJECT
public:
    explicit AudioPage(QWidget* parent = nullptr);
    bool validatePage() override;
private:
    QComboBox* comboDispositivos_ = nullptr;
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
    void aoMarcarUrlCustomizada(bool marcado);

private:
    QListWidget* listaModelos_ = nullptr;
    QPushButton* btnDownload_  = nullptr;
    QProgressBar* barraProgresso_ = nullptr;
    QLabel* labelStatus_ = nullptr;
    QCheckBox* checkUrlCustom_  = nullptr;
    QFrame* frameUrlCustom_     = nullptr;
    QLineEdit* editUrlCustom_   = nullptr;
    std::unique_ptr<GerenciadorModelos> gerenciador_;
    bool baixado_ = false;
};

class EcapaPage : public QWizardPage {
    Q_OBJECT
public:
    explicit EcapaPage(QWidget* parent = nullptr);
    bool isComplete() const override;
    bool validatePage() override;

private slots:
    void iniciarDownload();
    void atualizarProgresso(const QString& nome, float percentual);
    void downloadConcluido(const QString& nome);
    void downloadErro(const QString& nome, const QString& erro);
    void aoMarcarUrlCustomizada(bool marcado);

private:
    QPushButton* btnDownload_      = nullptr;
    QProgressBar* barraProgresso_  = nullptr;
    QLabel* labelStatus_           = nullptr;
    QCheckBox* checkUrlCustom_     = nullptr;
    QFrame* frameUrlCustom_        = nullptr;
    QLineEdit* editUrlCustom_      = nullptr;
    std::unique_ptr<GerenciadorModelos> gerenciador_;
    bool baixado_ = false;
};

class FinishPage : public QWizardPage {
    Q_OBJECT
public:
    explicit FinishPage(QWidget* parent = nullptr);
    // Nota: NÃO salva settings no construtor. A preferência é salva pelo
    // SetupWizard ao receber o sinal accepted().
};

#endif // SETUP_WIZARD_HPP
