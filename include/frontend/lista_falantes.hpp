#ifndef LISTA_FALANTES_HPP
#define LISTA_FALANTES_HPP

#include <QWidget>
#include <QListWidget>
#include <QMap>
#include <QTimer>

/**
 * @class ListaFalantes
 * @brief Lista de falantes ativos com cores e indicação de quem está falando.
 */
class ListaFalantes : public QWidget {
    Q_OBJECT

public:
    explicit ListaFalantes(QWidget* parent = nullptr);
    ~ListaFalantes() override;

    void adicionarFalante(const QString& nome, const QColor& cor);
    void atualizarCor(const QString& nome, const QColor& cor);
    void removerFalante(const QString& nome);
    void limpar();

    // Novo: Controle de quem está falando agora
    void setFalanteAtivo(const QString& nome);
    QString falanteAtivo() const { return falanteAtivo_; }

signals:
    void falanteSelecionado(const QString& nome);

private slots:
    void animarPulso();

private:
    QListWidget* lista_ = nullptr;
    QMap<QString, QColor> cores_;
    QString falanteAtivo_;
    QTimer* timerPulso_ = nullptr;
    bool pulsoEstado_ = false;
};

#endif // LISTA_FALANTES_HPP
