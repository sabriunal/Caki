// Color themes of the interface and the editor
#pragma once

#include <QString>
#include <QVariantMap>

#include <vector>

class QApplication;

namespace caki::theme {

/// A theme of KSyntaxHighlighting and the colors for an interface that fits it
struct Theme {
    QString id;
    QString name; // as KSyntaxHighlighting calls it
    QString background;
    QString text;
    QString accent;
    QString negative;
    QString neutral;
    QString positive;
};
const std::vector<Theme> &themes();

/// Whether the color schemes of Breeze are installed, which all themes need
bool isAvailable();

/// "light" and "dark" of Breeze, and those in themes()
bool exists(const QString &id);

/// Whether the theme, which exists, has a dark background
bool isDark(const QString &id);

/// The colors to draw a small picture of the theme with
QVariantMap preview(const QString &id);

/// The KSyntaxHighlighting theme; empty for Breeze, light or dark as the interface
QString syntaxTheme(const QString &id);

/// Any id that is not a theme follows the system.
void apply(QApplication *app, const QString &id);

} // namespace caki::theme
