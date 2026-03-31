#ifndef MINI_PAINEL_HPP
#define MINI_PAINEL_HPP

#include <QWidget>
#include <memory>

class QPushButton;
class QProgressBar;
class QLabel;

/**
 * @class MiniPainel
 * @brief Widget compacto e flutuante (Always-on-top) para o modo discreto
 * 
 * Camada: Frontend
 * Responsabilidade: UX minimalista para uso durante preenchimento de prontuário
 */
class MiniPainel : public QWidget {
    Q_OBJECT

public:
    explicit MiniPainel(QWidget* parent = nullptr);
    ~MiniPainel() override;

    void atualizarVolume(float nivel);
    void atualizarStatus(const QString& status);
    void setGravando(bool gravando);

signals:
    void solicitarGravacao();
    void solicitarParada();
    void solicitarRestaurar();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setupUI();
    
    QPushButton* m_btnGravar;
    QPushButton* m_btnRestaurar;
    QProgressBar* m_barraVolume;
    QLabel* m_labelStatus;
    
    QPoint m_dragPos;
};

#endif // MINI_PAINEL_HPP
