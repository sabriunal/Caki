#include "theme.h"

#include <KColorScheme>
#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QApplication>
#include <QDir>
#include <QPalette>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace caki::theme {
namespace {

QString breezePath(const QString &id)
{
    const QString scheme = id == "light"_L1 ? u"BreezeLight"_s : id == "dark"_L1 ? u"BreezeDark"_s : QString();
    return scheme.isEmpty() ? QString() : QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"color-schemes/%1.colors"_s.arg(scheme));
}

const Theme *find(const QString &id)
{
    const auto &all = themes();
    const auto item = std::ranges::find(all, id, &Theme::id);
    return item == all.end() ? nullptr : &*item;
}

bool isDark(const QColor &background)
{
    return background.lightness() < 128;
}

QColor mix(const QColor &a, const QColor &b, float amount)
{
    const auto part = [amount](float x, float y) {
        return x + (y - x) * amount;
    };
    return QColor::fromRgbF(part(a.redF(), b.redF()), part(a.greenF(), b.greenF()), part(a.blueF(), b.blueF()));
}

QColor windowColor(const QColor &background, const QColor &text)
{
    // Black cannot get any darker.
    return isDark(background) && background != Qt::black ? mix(background, Qt::black, 0.15F) : mix(background, text, 0.06F);
}

void writeColors(KConfigGroup &&group, const Theme &theme, const QColor &base)
{
    const QColor text(theme.text);
    const QColor accent(theme.accent);
    group.writeEntry("BackgroundNormal", base);
    group.writeEntry("BackgroundAlternate", mix(base, text, 0.04F));
    group.writeEntry("ForegroundNormal", text);
    group.writeEntry("ForegroundInactive", mix(text, base, 0.25F));
    for (const char *key : {"ForegroundActive", "ForegroundLink", "DecorationFocus", "DecorationHover"}) {
        group.writeEntry(key, accent);
    }
    group.writeEntry("ForegroundVisited", mix(accent, text, 0.4F));
    group.writeEntry("ForegroundNegative", QColor(theme.negative));
    group.writeEntry("ForegroundNeutral", QColor(theme.neutral));
    group.writeEntry("ForegroundPositive", QColor(theme.positive));
}

/// Writes a KDE color scheme for the theme, based on the one of Breeze.
bool writeScheme(const Theme &theme, const QString &path)
{
    const QColor background(theme.background);
    const QColor text(theme.text);
    const bool dark = isDark(background);
    const QColor window = windowColor(background, text);
    const QColor header = mix(window, text, 0.05F);
    const std::pair<QString, QColor> backgrounds[] = {
        {u"View"_s, background},
        {u"Window"_s, window},
        {u"Header"_s, header},
        {u"Button"_s, mix(background, text, 0.08F)},
        {u"Selection"_s, mix(background, QColor(theme.accent), dark ? 0.4F : 0.3F)},
        {u"Tooltip"_s, window},
        {u"Complementary"_s, window},
    };

    const KConfig breeze(breezePath(dark ? u"dark"_s : u"light"_s), KConfig::SimpleConfig);
    const std::unique_ptr<KConfig> scheme(breeze.copyTo(path));
    for (const auto &[kind, color] : backgrounds) {
        const KConfigGroup group = scheme->group(u"Colors:"_s + kind);
        writeColors(KConfigGroup(group), theme, color);
        for (const QString &state : group.groupList()) {
            writeColors(scheme->group(group.name()).group(state), theme, color);
        }
    }
    KConfigGroup titleBar = scheme->group(u"WM"_s);
    titleBar.writeEntry("activeBackground", header);
    titleBar.writeEntry("inactiveBackground", header);
    titleBar.writeEntry("activeForeground", text);
    titleBar.writeEntry("inactiveForeground", mix(text, window, 0.4F));
    KConfigGroup general = scheme->group(u"General"_s);
    general.deleteGroup();
    general.writeEntry("ColorScheme", u"Caki"_s + theme.id);
    general.writeEntry("Name", theme.name);
    return scheme->syncNow();
}

QString schemePath(const QString &id)
{
    const Theme *theme = find(id);
    if (!theme || !isAvailable()) {
        return breezePath(id);
    }
    const QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/color-schemes"_L1);
    const QString path = cache.filePath(id + ".colors"_L1);
    return cache.mkpath(u"."_s) && writeScheme(*theme, path) ? path : QString();
}

} // namespace

const std::vector<Theme> &themes()
{
    static const std::vector<Theme> all{
        {u"atom-one-dark"_s, u"Atom One Dark"_s, u"#282c34"_s, u"#abb2bf"_s, u"#61afef"_s, u"#f44747"_s, u"#d19a66"_s, u"#98c379"_s},
        {u"atom-one-light"_s, u"Atom One Light"_s, u"#fafafa"_s, u"#383a42"_s, u"#4078f2"_s, u"#e45649"_s, u"#986801"_s, u"#50a14f"_s},
        {u"ayu-dark"_s, u"ayu Dark"_s, u"#0a0e14"_s, u"#b3b1ad"_s, u"#59c2ff"_s, u"#ff3333"_s, u"#e6b450"_s, u"#c2d94c"_s},
        {u"ayu-light"_s, u"ayu Light"_s, u"#fafafa"_s, u"#575f66"_s, u"#399ee6"_s, u"#f51818"_s, u"#fa8d3e"_s, u"#86b300"_s},
        {u"ayu-mirage"_s, u"ayu Mirage"_s, u"#1f2430"_s, u"#cbccc6"_s, u"#73d0ff"_s, u"#ff3333"_s, u"#ffcc66"_s, u"#bae67e"_s},
        {u"catppuccin-frappe"_s, u"Catppuccin Frappé"_s, u"#303446"_s, u"#c6d0f5"_s, u"#8caaee"_s, u"#e78284"_s, u"#ef9f76"_s, u"#a6d189"_s},
        {u"catppuccin-latte"_s, u"Catppuccin Latte"_s, u"#eff1f5"_s, u"#4c4f69"_s, u"#1e66f5"_s, u"#d20f39"_s, u"#fe640b"_s, u"#40a02b"_s},
        {u"catppuccin-macchiato"_s, u"Catppuccin Macchiato"_s, u"#24273a"_s, u"#cad3f5"_s, u"#8aadf4"_s, u"#ed8796"_s, u"#f5a97f"_s, u"#a6da95"_s},
        {u"catppuccin-mocha"_s, u"Catppuccin Mocha"_s, u"#1e1e2e"_s, u"#cdd6f4"_s, u"#89b4fa"_s, u"#f38ba8"_s, u"#fab387"_s, u"#a6e3a1"_s},
        {u"dracula"_s, u"Dracula"_s, u"#282a36"_s, u"#f8f8f2"_s, u"#bd93f9"_s, u"#ff5555"_s, u"#ffb86c"_s, u"#50fa7b"_s},
        {u"falcon"_s, u"Falcon"_s, u"#223333"_s, u"#ddddcc"_s, u"#7799cc"_s, u"#ee2222"_s, u"#ffaa33"_s, u"#88ee33"_s},
        {u"github-dark"_s, u"GitHub Dark"_s, u"#24292e"_s, u"#e1e4e8"_s, u"#79b8ff"_s, u"#f97583"_s, u"#ffab70"_s, u"#85e89d"_s},
        {u"github-light"_s, u"GitHub Light"_s, u"#ffffff"_s, u"#24292e"_s, u"#005cc5"_s, u"#d73a49"_s, u"#e36209"_s, u"#22863a"_s},
        {u"gruvbox-dark"_s, u"gruvbox Dark"_s, u"#282828"_s, u"#ebdbb2"_s, u"#83a598"_s, u"#fb4934"_s, u"#fe8019"_s, u"#b8bb26"_s},
        {u"gruvbox-light"_s, u"gruvbox Light"_s, u"#fbf1c7"_s, u"#3c3836"_s, u"#076678"_s, u"#cc241d"_s, u"#af3a03"_s, u"#79740e"_s},
        {u"homunculus"_s, u"Homunculus"_s, u"#f7f3f3"_s, u"#303030"_s, u"#5317ac"_s, u"#bf0303"_s, u"#aa5500"_s, u"#006e28"_s},
        {u"monokai"_s, u"Monokai"_s, u"#272822"_s, u"#f8f8f2"_s, u"#66d9ef"_s, u"#f92672"_s, u"#fd971f"_s, u"#a6e22e"_s},
        {u"nord"_s, u"Nord"_s, u"#2e3440"_s, u"#d8dee9"_s, u"#88c0d0"_s, u"#bf616a"_s, u"#d08770"_s, u"#a3be8c"_s},
        {u"oblivion"_s, u"Oblivion"_s, u"#201f1f"_s, u"#d3d7c1"_s, u"#729fcf"_s, u"#e85848"_s, u"#edd400"_s, u"#30a100"_s},
        {u"printing"_s, u"Printing"_s, u"#ffffff"_s, u"#000000"_s, u"#0057ae"_s, u"#bf0303"_s, u"#b08000"_s, u"#006e28"_s},
        {u"radical"_s, u"Radical"_s, u"#141322"_s, u"#7c9c9e"_s, u"#d5358f"_s, u"#ff427b"_s, u"#ffd000"_s, u"#a8ffdb"_s},
        {u"solarized-dark"_s, u"Solarized Dark"_s, u"#002b36"_s, u"#93a1a1"_s, u"#268bd2"_s, u"#dc322f"_s, u"#cb4b16"_s, u"#859900"_s},
        {u"solarized-light"_s, u"Solarized Light"_s, u"#fdf6e3"_s, u"#586e75"_s, u"#268bd2"_s, u"#dc322f"_s, u"#cb4b16"_s, u"#859900"_s},
        {u"tokyo-night"_s, u"Tokyo Night"_s, u"#1a1b26"_s, u"#a9b1d6"_s, u"#7aa2f7"_s, u"#db4b4b"_s, u"#ff9e64"_s, u"#9ece6a"_s},
        {u"tokyo-night-light"_s, u"Tokyo Night Light"_s, u"#d5d6db"_s, u"#343b58"_s, u"#34548a"_s, u"#bd4040"_s, u"#965027"_s, u"#485e30"_s},
        {u"tokyo-night-storm"_s, u"Tokyo Night Storm"_s, u"#24283b"_s, u"#a9b1d6"_s, u"#7aa2f7"_s, u"#db4b4b"_s, u"#ff9e64"_s, u"#9ece6a"_s},
        {u"vim-dark"_s, u"Vim Dark"_s, u"#000000"_s, u"#b2b2b2"_s, u"#5fd7ff"_s, u"#ff0000"_s, u"#ffaa00"_s, u"#87ffaf"_s},
        {u"vscodium-dark"_s, u"VSCodium Dark"_s, u"#1f1f1f"_s, u"#d4d4d4"_s, u"#569cd6"_s, u"#f44747"_s, u"#ce9178"_s, u"#6a9955"_s},
    };
    return all;
}

bool isAvailable()
{
    return !breezePath(u"light"_s).isEmpty() && !breezePath(u"dark"_s).isEmpty();
}

bool exists(const QString &id)
{
    return id == "light"_L1 || id == "dark"_L1 || find(id);
}

bool isDark(const QString &id)
{
    const Theme *theme = find(id);
    return theme ? isDark(QColor(theme->background)) : id == "dark"_L1;
}

QVariantMap preview(const QString &id)
{
    const auto describe = [](const QColor &background, const QColor &window, const QColor &text, const QColor &accent, const QVariantList &marks) {
        return QVariantMap{
            {u"background"_s, background},
            {u"window"_s, window},
            {u"text"_s, text},
            {u"accent"_s, accent},
            {u"marks"_s, marks},
        };
    };
    if (const Theme *theme = find(id)) {
        const QColor background(theme->background);
        const QColor text(theme->text);
        return describe(background, windowColor(background, text), text, QColor(theme->accent), {QColor(theme->negative), QColor(theme->neutral), QColor(theme->positive)});
    }
    const KConfig breeze(breezePath(id), KConfig::SimpleConfig);
    const KConfigGroup view = breeze.group(u"Colors:View"_s);
    const auto color = [](const KConfigGroup &group, const char *key) {
        return group.readEntry(key, QColor());
    };
    return describe(color(view, "BackgroundNormal"), color(breeze.group(u"Colors:Window"_s), "BackgroundNormal"), color(view, "ForegroundNormal"), color(view, "DecorationFocus"),
                    {color(view, "ForegroundNegative"), color(view, "ForegroundNeutral"), color(view, "ForegroundPositive")});
}

QString syntaxTheme(const QString &id)
{
    const Theme *theme = find(id);
    return theme ? theme->name : QString();
}

// Does what KColorSchemeManager does, which only takes installed schemes. The
// property tells KDE Frameworks, and with it Kirigami, which colors to use.
void apply(QApplication *app, const QString &id)
{
    const QString path = schemePath(id);
    app->setProperty("KDE_COLOR_SCHEME_PATH", path.isEmpty() ? QVariant() : path);
    app->setPalette(path.isEmpty() ? QPalette() : KColorScheme::createApplicationPalette(KSharedConfig::openConfig(path, KConfig::SimpleConfig)));
}

} // namespace caki::theme
