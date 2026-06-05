#ifndef CONTROLE_MAX_FALANTES_HPP
#define CONTROLE_MAX_FALANTES_HPP

#include <QWidget>

class QSpinBox;

/**
 * @class ControleMaxFalantes
 * @brief Controle compacto (spinbox + label "(Max 09)") para ajustar o número
 *        máximo de falantes simultâneos antes de iniciar a gravação.
 *
 * Camada: Frontend
 *
 * BUG 3 (c)/(d): replicado ao lado do botão Gravar na tela principal para agilizar
 * o ajuste pré-gravação. Compartilha a chave QSettings SK::kDiarizacaoMaxFalantes
 * com o spinbox da aba Inteligência do PainelConfiguracoes (fonte única da verdade):
 * o controle carrega a chave na construção e a grava imediatamente a cada mudança,
 * de modo que ambas as telas refletem o mesmo valor ao serem (re)abertas.
 *
 * Faixa 1..9; default 2 (SK::kDiarizacaoMaxFalantes*).
 */
class ControleMaxFalantes : public QWidget {
    Q_OBJECT

public:
    explicit ControleMaxFalantes(QWidget* parent = nullptr);
    ~ControleMaxFalantes() override;

    /** Valor atual do controle (espelha o spinbox e a chave QSettings). */
    [[nodiscard]] int valor() const;

signals:
    /** Emitido quando o usuário altera o máximo de falantes (já persistido). */
    void maxFalantesAlterado(int novoMaximo);

private slots:
    void aoMudarValor(int novoValor);

private:
    QSpinBox* spin_ = nullptr;
};

#endif // CONTROLE_MAX_FALANTES_HPP
