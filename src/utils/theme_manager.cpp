#include "utils/theme_manager.hpp"
#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QPalette>
#include <QStyleHints>

ThemeManager::ThemeManager(QObject* parent) : QObject(parent) {
    // Inicializa com Auto
    applyTheme(Theme::Auto);
}

void ThemeManager::setTheme(Theme theme) {
    if (currentTheme_ == theme)
        return;
    currentTheme_ = theme;
    applyTheme(theme);
    emit themeChanged(theme);
}

void ThemeManager::nextTheme() {
    switch (currentTheme_) {
    case Theme::Light:
        setTheme(Theme::Dark);
        break;
    case Theme::Dark:
        setTheme(Theme::Auto);
        break;
    case Theme::Auto:
        setTheme(Theme::Light);
        break;
    }
}

void ThemeManager::applyTheme(Theme theme) {
    bool dark = false;
    if (theme == Theme::Auto) {
        dark = isSystemDark();
    } else {
        dark = (theme == Theme::Dark);
    }

    QString qssPath = dark ? ":/styles/breeze_dark.qss" : ":/styles/breeze_light.qss";

    QFile file(qssPath);
    if (file.open(QFile::ReadOnly)) {
        QString styleSheet = QLatin1String(file.readAll());
        qApp->setStyleSheet(styleSheet);
        file.close();
        qDebug() << "ThemeManager: Aplicado tema" << (dark ? "Breeze Dark" : "Breeze Light");
    } else {
        qWarning() << "ThemeManager: Falha ao carregar QSS em" << qssPath;
    }
}

QString ThemeManager::themeIconName() const {
    switch (currentTheme_) {
    case Theme::Light:
        return "☀️ Light";
    case Theme::Dark:
        return "🌙 Dark";
    case Theme::Auto:
        return "🌓 Auto";
    }
    return "🌓 Auto";
}

bool ThemeManager::isSystemDark() const {
    // No Qt 6.5+, podemos usar QStyleHints
    return qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}
