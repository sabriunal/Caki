# Development notes

Notes for everyone who works on Caki, people and coding agents alike. Keep the
[README](README.md) short: what the application is, one screenshot, where to send requests,
credits and license. Everything else belongs here. Update this file when a change makes a line untrue.

## What the tools do

| Tool | What it does |
| --- | --- |
| JSON ↔ YAML | Both directions on one page; also reads Flatpak manifests with comments |
| Format XML | Indents or minifies; leaves mixed content and `xml:space` alone |
| Validate XML | Syntax and, optionally, XSD, RELAX NG (`.rng`) or DTD |
| Format JSON | Indents, minifies, sorts; keeps the spelling of numbers such as `1.10` |
| Validate JSON | Syntax and duplicate keys |
| Beautify JavaScript, CSS | Indents, then checks that the code itself did not change |
| Minify JavaScript, CSS | Removes comments and whitespace; does not rename anything |
| File Checksums | SHA-256 by default, SHA-512, SHA-1 and MD5 of files and of downloads |
| Sort MetaInfo | Sorts the tags of an AppStream file and updates old formats; the weights are in `groups()` of `core/metainfo.cpp` |
| NuGet Sources | JSON with the sources for a Flatpak manifest, from the names of packages |

Undo brings the text from before a tool back. Comments are lost when converting.

## Decisions to keep

- C++ and Qt 6. The application was in Python first and was rewritten to make the Flatpak
  smaller, so do not add anything that has to be bundled if the KDE runtime has it. Never
  use PySide. The interface is QML with **Kirigami** and Kirigami Addons, and follows the
  current KDE design.
- The source language is English; every visible string is translatable. The name is
  "Caki" in English and "Çakı" in Turkish. Do not go back to the former name, "chaki".
- Every tool for text has a **single editor** whose text is changed in place. There is no
  input/output split view.
- The sidebar order is fixed and does not depend on the language. The first category is
  Flatpak, with JSON ↔ YAML, Sort MetaInfo and NuGet Sources in this order.
- The default indent is 4 spaces.
- The buttons above the editor are on the left and have text beside their icons by default.
  That and the color theme are in the settings. Themes are chosen from
  cards with a preview, not from a drop-down list. The settings have tabs, as in Civi: General, Editor, dark
  and light themes. Light and Dark are only in the menu, and are the theme of this kind chosen last
  (`Themes::mode()`); Breeze itself is the first one on each tab.
- The font is chosen in the dialog of KDE (`KFontChooserDialog`), not from a list.
- A new option also goes into `Backend::resetSettings()`, with its key. The options of the tools and the lists of
  files are no settings; the former are only reset if the user ticks that.
- The translations of Kirigami are loaded before the interface (`loadLibraryTranslations()`), or the first
  window has English tooltips and menus. Actions take `standardKeys(StandardKey.Open)` and not the
  key itself, of which Kirigami shows the number.
- The language can be chosen in the settings (`ui/language.cpp`). It is set before Qt starts, so changing
  it needs a restart. The manifest has `separate-locales: false`, or only the languages of the
  desktop would be installed.
- Every shortcut is listed in `ShortcutsPage`; add new ones there. The menu shows none, so its entries
  have theirs in a `Shortcut` in `Main.qml` and not in the action.
- Settings, Keyboard Shortcuts and About are in the menu at the right end of the toolbar, as in Civi, and not in the
  sidebar, which only has the tools. At the top of the menu are the buttons for system, light and dark.
- JSON → YAML puts a blank line before each module of a Flatpak manifest.
- Meson builds the application.

## Changelog

Add every change that users notice to `CHANGELOG.md`, under a heading `## Unreleased` at the
top, together with the change itself. Leave out changes that only matter to the code.

## Layout

| Path | Contents |
| --- | --- |
| `src/core/` | Tool contract, formats and checksums. Uses Qt Core, Network and Qml, no interface |
| `src/tools/` | The tools; `tools.cpp` has the list of them |
| `src/js-beautify/` | js-beautify 2.0.3, unchanged; see "Formats" below |
| `src/ui/backend.cpp` | `Backend`, the context object of QML |
| `src/ui/toolcontroller.cpp` | `ToolController`, one for each tool: name and options |
| `src/ui/textcontroller.cpp` | `TextController`, for the tools with an editor: text, files, running |
| `src/ui/listcontroller.cpp` | `ListController`, for the tools with a list: computing, progress, saving the list |
| `src/ui/checksumcontroller.cpp`, `nugetcontroller.cpp` | The tools with a list |
| `subprojects/civit/` | Color themes, with `ThemeAction` (the top of the menu) and `ThemeGrid` (the cards of the settings) |
| `src/ui/decorations.cpp` | Line numbers and line marks of the editor |
| `src/ui/application.cpp` | Style, icon theme and QML engine; shared by `main.cpp` and the tests |
| `src/ui/qml/` | `Main` (window, sidebar), `ToolPage`, `TextView`, `ChecksumView`, `NugetView`, `FileList`, `OptionsBar`, `CodeEditor`, `SettingsPage`, `ShortcutsPage` |
| `src/caki.qrc` | QML and js-beautify, which are compiled into the program |
| `data/` | Desktop file, metainfo and icons |
| `po/` | Translations, including those of the desktop file and metainfo |
| `data/flatpak/` | Templates of the web page, `.flatpakref` and `.flatpakrepo` |
| `tools/` | Scripts for a release, its Flatpak repository and the screenshots |
| `tests/` | `coretest`, `webtest`, `potest` need no interface; `uitest` drives the real QML |

The version is only in `meson.build`.

## Building

The color themes are in the submodule `subprojects/civit`, which Civi, Caki and Sancar share. A clone
needs `git submodule update --init`. Change a theme, the round buttons or the cards there: its README tells how to
work on it and to take a change over. Push Civit before the application, or GitHub does not find the commit.

The SDK of the Flatpak has everything that is needed except libyaml, which Meson downloads
(`subprojects/libyaml.wrap`):

```sh
flatpak run --filesystem="$PWD" --share=network --command=bash --devel org.kde.Sdk//6.12
meson setup build -Dui_tests=true
meson compile -C build
```

The application is distributed as a Flatpak. To build and install that:

```sh
flatpak-builder --user --install --force-clean --install-deps-from=flathub build-dir io.github.sabriunal.Caki.yml
flatpak run io.github.sabriunal.Caki
```

Without the SDK, the development files of Qt 6 (Base, Declarative), KConfig,
KCoreAddons, KColorScheme, libxml2, libyaml and OpenSSL are needed to build, and Kirigami, Kirigami
Addons, KSyntaxHighlighting and qqc2-desktop-style to run.

## Adding a tool

1. Write a class derived from `Tool` in `src/tools/`. For a new file, add its function to
   `tools.h` and `tools.cpp`, and the file to `src/meson.build`.
2. Add new files with translatable strings to `po/POTFILES`, which is sorted by name.
3. Add its id to `toolsAndTheirOrder` in `tests/coretest.cpp`, and tests for it.
4. Run `po/update.sh` and translate the new strings.

The sidebar, option controls, background execution and error display need no change.

```cpp
class Base64Decode : public Tool
{
public:
    Base64Decode()
    {
        id = u"base64-decode"_s;
        name = _("Decode Base64");
        category = categories::encoding();
        description = _("Decodes Base64 text.");
        action = _("Decode");
        converts = true;
        options = {Option::boolean(u"urlsafe"_s, _("URL safe"))};
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        QByteArray::Base64Options flags = QByteArray::AbortOnBase64DecodingErrors;
        flags.setFlag(QByteArray::Base64UrlEncoding, options[u"urlsafe"_s].toBool());
        const auto decoded = QByteArray::fromBase64Encoding(text.trimmed().toLatin1(), flags);
        if (!decoded) {
            throw ToolError(_("This is not Base64"));
        }
        return {QString::fromUtf8(*decoded), {}};
    }
};
```

- Option types: `boolean`, `choice`, `format`, `file`
- `action` is the label of the button that replaces the text with the output
- Set `converts = true` if the output is in another format than the input
- Tools that only validate set `hasOutput = false`
- For errors with a known position, use `ToolError(message, line, column)` or
  `ToolError(message, text, offset)`
- `icon` is the name of a Breeze icon with a single color, which follows the theme. The name
  alone does not tell: `package-x-generic-symbolic` was shown in blue.
- Categories and their order are in `core/categories.h`.
- If the formats depend on the options, override `languages()`, `suffix()`,
  `hiddenOptions()` and `optionsForFile()`, as `converttools.cpp` does.
- `run()` is called in a background thread, so it must not touch the interface.
- An unexpected exception is shown as an error message; it does not end the application.

## How tools run

This is about the tools for text; the others have a controller and a QML file of their own,
chosen with `Tool::view`.

- `TextController` waits 250 ms after typing, then runs the tool in one background thread.
  Each change raises a revision number, and results of older revisions are dropped.
- While typing, only errors are shown. The text changes on request: the action button,
  Ctrl+Enter, opening a file, pasting with the button, or changing an option.
- Text is read with `toRawText()`, because `toPlainText()` turns no-break spaces into
  plain ones. Text is replaced through a `QTextCursor`, so that it can be undone.
- `m_applied` is the text the tool produced last and `m_original` the one before it. They
  tell output from input, also after undo and redo.
- `Backend::shutdown()` stops the controllers and waits for the thread, so that closing the
  window right after typing is safe.

## Pitfalls

**Syntax highlighting**

- Changing the definition or theme of text that is already there takes quadratic time:
  2 s for 4,000 lines and more than 25 s for 8,000. It is fast while the document reports
  a change, so `CodeEditor` does it between `beginChange()` and `endChange()`. For a new
  theme the text is replaced with itself, which leaves an undo step.
- `SyntaxHighlighter` crashes if its `textEdit` becomes null. Point it to the spare
  `TextEdit` instead.
- Highlighting is off above 500,000 characters, 20,000 lines or 10,000 characters in a
  line (`isHeavy`). It has to go off *before* such text arrives, which is why the
  keyboard shortcuts for paste, undo and redo are intercepted.
- Undo and paste from the context menu are not intercepted, so huge text can still block
  the interface for a moment there.

**Formats**

- `core/json.cpp` is our own reader, because `QJsonDocument` loses the spelling of numbers,
  the order of the keys and duplicate keys.
- libyaml only splits YAML into events. `yamlreader.cpp` gives them their types after the
  1.2 core schema: `on`, `yes` and dates are strings. `yamlwriter.cpp` follows PyYAML, so
  that the output is the same as that of flatpak-json2yaml.
- The CSS and JavaScript minifiers are our own. rjsmin and rcssmin were tried and
  silently changed the meaning of some code. When in doubt, keep the space or line break.
- The beautifiers run js-beautify in a `QJSEngine`, and then compare the tokens before
  and after. If they differ, the tool reports an error instead of returning broken code.
- `RegExp.prototype.source` escapes, in Qt 6.11 and 6.12, a slash that is escaped already. With that,
  js-beautify loops forever at the first block comment; `beautifier.cpp` repairs it.
- To update js-beautify, replace the files with `js/lib/beautify.js` and
  `js/lib/beautify-css.js` of its npm package.
- `Modernizer` in `core/metainfo.cpp` keeps an id that ends with `.desktop`, because the
  AppStream specification asks not to change that of an existing application.
- libxml2 must not load anything from outside of the document, except the schema that the
  user has picked.

**Downloads**

- `checksum::ofDownload()` asks for the answer without compression. Qt would unpack it, and
  the hash would be that of another file.
- It blocks and has an event loop of its own, for the thread pool of `ListController`.
- The hashes come from OpenSSL. `QCryptographicHash` needed ten times as long, which is
  minutes for the image of a disk.
- A download gets the hashes of all algorithms at once, so that it is never repeated.
- The lists are kept in `checksums.conf` and `nuget.conf` beside the settings, without passwords of addresses.
  Nothing is computed again at the start, so each row shows when its hash was computed.

**Interface**

- `org.kde.desktop` draws with QStyle, so the application needs `QApplication`;
  `QGuiApplication` is not enough.
- `QStyleHints.setColorScheme()` has no effect with the KDE platform theme.
  `theme.cpp` does what `KColorSchemeManager` does: a property with the path of the color
  scheme, and a palette.
- Caki has all themes of KSyntaxHighlighting, which are those of Kate; `themesOfKate` in
  `uitest` tells if one is missing. The web page has their number.
- To add a color theme, add it to the list in `theme.cpp`. `name` must be a theme of
  KSyntaxHighlighting; the scheme for the interface is derived and written to the cache.
- Give `pushDialogLayer()` a finished page. With a component Kirigami creates the page
  outside of any window and prints warnings.
- Qt must not keep compiled QML (`QML_DISK_CACHE` in `setupStyle()`). Files in a Flatpak all have
  the same time, so an update would run with some QML of the version before.
- The QML engine must be deleted before the `Backend` it is bound to; see `main()`.
- `StartupWMClass` is `caki`, the class of the window on X11. Wayland uses the application id.
- A function called without its object, such as `show()`, is that of the main window where QML does not find
  another one, as in a `Timer`: that ended the maximized state of the window. Call it by the `id` of its object.
- In a delegate `currentIndex` means that of the view, hence `contextIndex` in `Main.qml`.

**Messages in the terminal that are harmless**

- `kf.solid.backends.udisks2: Failed to fetch all devices`: the sandbox hides the disks.
  `setupStyle()` filters it out. Do not give the application access to UDisks2 for this.
- `QObject::installEventFilter(): Cannot filter events for objects in a different thread`
  with an empty `""` line, once, when the About page opens.

## Testing

```sh
meson test -C build
```

`uitest` and `screenshots` are only built with `-Dui_tests=true`. They need a system, or
SDK, that has Kirigami. Building the Flatpak runs the other tests.

- Tests run in English; `tests/meson.build` sees to that.
- `uitest` fails on any warning that our QML files cause. `build/tests/uitest NAME` runs one
  of its functions; set `QT_QPA_PLATFORM=offscreen` and `QT_QUICK_BACKEND=software`.
- The desktop file and the metainfo are checked as well.
- After changing Sort MetaInfo, check files that it has sorted with the AppStream version
  that Flathub is close to, before and after, for example with
  `flatpak run org.freedesktop.appstream.cli validate --no-net --explain FILE`.
- Drag and drop and the look on a real screen can only be checked by hand.

## Flatpak

- Runtime `org.kde.Platform` 6.12, which has every library that Caki uses except libyaml. That one is a module
  of the manifest; `subprojects/libyaml.wrap` has the same version, for building in the SDK.
- The SDK no longer has `appstreamcli`, so the test of the metainfo is left out there. Run
  `flatpak run --filesystem="$PWD":ro org.freedesktop.appstream.cli validate --no-net --explain FILE`.
- Files are opened through portals, so the application has no access to the file system.
  Their paths in the sandbox mean nothing to the user, so do not show them.
- The paths of a drop do not exist in the sandbox. `Backend::droppedFiles()` asks the portal
  for others with the key that comes with the drop; do not use `drop.urls` directly.
- Only the checksums of downloads and the NuGet packages need the network. Texts must never be sent anywhere.

## Releases

The source is at <https://github.com/sabriunal/Caki>, the Flatpak repository and its page at
<https://sabriunal.github.io/Caki/>. The path is case-sensitive.

Users install it from there, and get updates with `flatpak update`:

```sh
flatpak install --user https://sabriunal.github.io/Caki/io.github.sabriunal.Caki.flatpakref
```

A release on GitHub also has the application as a single file.

1. Add a `<release>` of today with the main points to the metainfo, run `po/update.sh` and
   translate it. Patch releases without a new tool are numbered `0.2.1`, others `0.3.0`.
2. Run `tools/release.sh prepare VERSION`. It sets the version in `meson.build` and
   `CHANGELOG.md`, builds, runs all tests and takes the screenshots, but not for a patch
   release without a new tool. `--screenshots` and `--no-screenshots` decide otherwise.
3. Look at the changes and pictures, then run `tools/release.sh publish VERSION`. It commits,
   signs the tag with the GPG key of the maintainer, pushes, and publishes the release with the
   text from `CHANGELOG.md`. The tag is the version alone, such as `0.1.0`.

`tools/screenshots.sh` uses a hidden KWin and writes three pictures to `data/screenshots/`:
light, dark and a collage of other themes, and the same in Turkish in `tr/` for the web page.
They show the desktop layout only. The metainfo names them at the web page, so they are only
found once a release is published.

`.github/workflows/release.yml` then runs `tools/flatpak-release.sh`, which builds and signs
the repository and makes the page, so the page always has the version, pictures and text of
the latest release. It needs GitHub Pages set to "GitHub Actions" and the
armoured private key in the secret `FLATPAK_GPG_PRIVATE_KEY`. Never commit the key. The
environment `github-pages` has to allow tags, because a release runs on its tag. The
script works in `_release/`, and can be tried with a `file://` URL and a temporary key.

### The web page

`data/flatpak/index.html.in` is the whole page, without anything from other servers. Every
text is there twice, in elements with `lang="en"` and `lang="tr"`; `?lang=tr` in the address
picks a language. It does not count or list the tools, because more will come,
and does not present Caki as an application for text only, because it will not stay one.

## Translating

- `po/POTFILES` lists the files with translatable strings, for Damned Lies and similar
  tools. `tests/potest.cpp` tells if one is missing.
- After changing strings run `po/update.sh`, or `meson compile -C build caki-update-po`.
- xgettext does not know QML and reads it as C; its warning about that is harmless.
  C++ uses `_()` and `ngettext()`, QML uses `i18n()`. Placeholders are written `{name}`.
- The desktop file and metainfo get their translations from `po/` too. Do not write
  `Name[tr]` or `xml:lang` into the `.in` files.

To start a new language, for example German:

```sh
po/update.sh
msginit -i po/caki.pot -o po/de.po -l de
echo de >> po/LINGUAS
```

## Licenses

The application is GPL-3.0-or-later. These notices are in `LICENSES/`, are installed and
must stay: flatpak-json2yaml (the JSON → YAML conversion), PyYAML (`yamlwriter.cpp`) and
js-beautify, all MIT.
