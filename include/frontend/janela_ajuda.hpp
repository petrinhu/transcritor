#pragma once

#include <QDialog>
#include <QTextBrowser>

/**
 * @class JanelaAjuda
 * @brief Visualizador interno do README.md (Help F1)
 */
class JanelaAjuda : public QDialog {
    Q_OBJECT
public:
    explicit JanelaAjuda(QWidget* parent = nullptr);
    ~JanelaAjuda() override = default;

private:
    void setupUI();
    void carregarReadme();

    QTextBrowser* visualizador_;
};

