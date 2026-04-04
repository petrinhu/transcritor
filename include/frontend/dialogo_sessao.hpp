#ifndef DIALOGO_SESSAO_HPP
#define DIALOGO_SESSAO_HPP

#include <QDialog>
#include <QStringList>

class QPushButton;
class QListWidget;
class QLabel;

/**
 * @class DialogoSessao
 * @brief Diálogo para escolher entre Nova Sessão ou Continuar Anterior.
 *
 * ID-25: Apresenta ao usuário opções de iniciar uma nova sessão ou
 * continuar com uma sessão anteriormente salva.
 *
 * Camada: Frontend
 * Responsabilidade: Exibir lista de sessões e capturar escolha do usuário
 */
class DialogoSessao : public QDialog {
    Q_OBJECT

public:
    enum class Escolha { NovaSessao, ContinuarSessao };

    explicit DialogoSessao(const QStringList& sessoesDisponiveis,
                           QWidget* parent = nullptr);
    ~DialogoSessao() override;

    [[nodiscard]] Escolha escolha() const;
    [[nodiscard]] int     sessaoSelecionadaIdx() const;

private slots:
    void onNovaSessao();
    void onContinuarSessao();

private:
    void setupUi();

    QLabel*      labelTitulo_         = nullptr;
    QListWidget* listaSessoes_        = nullptr;
    QPushButton* btnNova_             = nullptr;
    QPushButton* btnContinuar_        = nullptr;

    Escolha escolha_                  = Escolha::NovaSessao;
    int     sessaoSelecionadaIdx_     = -1;
    QStringList sessoes_;
};

#endif // DIALOGO_SESSAO_HPP
