#ifndef THEME_MANAGER_HPP
#define THEME_MANAGER_HPP

#include <QObject>
#include <QString>

/**
 * @brief Gerenciador de Temas (Breeze Light/Dark/Auto)
 * 
 * Camada: Utils
 * Responsabilidade: Aplicar estilos QSS e gerenciar ícones dinâmicos
 */
class ThemeManager : public QObject {
    Q_OBJECT

public:
    enum class Theme { Light, Dark, Auto };

    explicit ThemeManager(QObject* parent = nullptr);

    /**
     * @brief Define o tema atual
     */
    void setTheme(Theme theme);

    /**
     * @brief Retorna o tema atual
     */
    Theme currentTheme() const { return currentTheme_; }

    /**
     * @brief Retorna o nome do ícone baseado no tema
     */
    QString themeIconName() const;

    /**
     * @brief Alterna para o próximo tema no ciclo (Light -> Dark -> Auto)
     */
    void nextTheme();

signals:
    void themeChanged(Theme newTheme);

private:
    void applyTheme(Theme theme);
    bool isSystemDark() const;

    Theme currentTheme_ = Theme::Auto;
};

#endif // THEME_MANAGER_HPP
