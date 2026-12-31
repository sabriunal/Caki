import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.caki
import org.kde.kirigami as Kirigami
import org.kde.syntaxhighlighting

ColumnLayout {
    id: editor

    // For screen readers
    property string title
    property string placeholderText
    property string language
    property var diagnostics: []
    property list<Kirigami.Action> actions
    readonly property alias textDocument: area.textDocument

    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

    readonly property string wantedLanguage: highlightsCode ? language : ""
    readonly property string wantedTheme: (dark ? darkCodeScheme : lightCodeScheme) || colorThemes.syntaxTheme || (dark ? "Breeze Dark" : "Breeze Light")

    signal edited
    signal fileDropped(url url)

    // The text has to be replaced with itself, for the colors to change.
    signal rewriteNeeded
    // Emitted before the keyboard changes the text
    signal pasting
    signal undoing

    // Highlighting is off for documents that would freeze the interface.
    property bool heavy: false
    // Changing the highlighting of text that is already there takes quadratic
    // time, unless it happens while the document reports a change.
    property bool changing: false
    property string definition: "None"
    property string theme: "Breeze Light"
    readonly property bool highlighted: definition !== "None"

    // Call before replacing the whole text, so that heavy text is never highlighted.
    function prepareFor(isHeavy: bool): void {
        heavy = isHeavy;
        if (isHeavy) {
            stopHighlighting();
        }
    }

    function beginChange(): void {
        changing = true;
    }

    function endChange(isHeavy: bool): void {
        heavy = isHeavy;
        updateHighlighting();
        changing = false;
    }

    function updateHighlighting(): void {
        const wantedDefinition = !heavy && wantedLanguage ? wantedLanguage : "None";
        if (changing || gutter.lineCount < 1000) {
            theme = wantedTheme;
            definition = wantedDefinition;
        } else if (definition !== wantedDefinition || theme !== wantedTheme) {
            const position = area.cursorPosition;
            const y = scroll.contentItem.contentY;
            editor.rewriteNeeded();
            area.cursorPosition = position;
            scroll.contentItem.contentY = y;
        }
    }

    function stopHighlighting(): void {
        // Leaving the document drops all colors at once.
        highlighter.textEdit = spare;
        definition = "None";
        highlighter.textEdit = area;
    }

    onWantedLanguageChanged: updateHighlighting()
    // Later, because the colors of the interface may change in several steps.
    onWantedThemeChanged: Qt.callLater(updateHighlighting)
    Component.onCompleted: updateHighlighting()

    TextEdit {
        id: spare
        visible: false
    }

    readonly property var marks: diagnostics
        .filter(d => d.line > 0 && d.severity !== "ok")
        .map(d => ({
            line: d.line,
            color: d.severity === "error" ? Kirigami.Theme.negativeBackgroundColor : Kirigami.Theme.neutralBackgroundColor
        }))

    function goToStart(): void {
        area.cursorPosition = 0;
    }

    function goTo(position: int): void {
        area.cursorPosition = position;
        area.forceActiveFocus();
    }

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    spacing: 0

    Kirigami.ActionToolBar {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        alignment: Qt.AlignLeft
        actions: editor.actions

        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Kirigami.Theme.backgroundColor
        clip: true

        LineDecorations {
            anchors.fill: parent
            document: area.textDocument
            offset: gutter.offset
            marks: editor.marks
        }

        LineDecorations {
            id: gutter

            anchors {
                top: parent.top
                bottom: parent.bottom
                left: parent.left
            }
            objectName: "lineNumbers"
            visible: showsLineNumbers
            width: visible ? metrics.advanceWidth("9") * Math.max(3, String(lineCount).length) + 16 : 0
            document: area.textDocument
            offset: area.topPadding - scroll.contentItem.contentY
            numbers: true
            font: area.font
            color: Kirigami.Theme.disabledTextColor
        }

        FontMetrics {
            id: metrics
            font: area.font
        }

        QQC2.ScrollView {
            id: scroll

            anchors {
                fill: parent
                leftMargin: gutter.width
            }
            background: null

            QQC2.TextArea {
                id: area

                objectName: editor.objectName + "Area"
                Accessible.name: editor.title
                background: null
                font: usesSystemFont ? Kirigami.Theme.fixedWidthFont : codeFont
                placeholderText: editor.placeholderText
                textFormat: TextEdit.PlainText
                // Each change of the width would take more than a tenth of a second for longer text.
                wrapMode: wrapsLines && length < 200000 ? TextEdit.Wrap : TextEdit.NoWrap
                selectByMouse: true
                tabStopDistance: metrics.advanceWidth(" ") * tabWidth
                Keys.onPressed: event => {
                    if (event.matches(StandardKey.Paste)) {
                        editor.pasting();
                    } else if ((event.matches(StandardKey.Undo) && area.canUndo) || (event.matches(StandardKey.Redo) && area.canRedo)) {
                        editor.undoing();
                    }
                    event.accepted = false;
                }
                onTextChanged: editor.edited()

                SyntaxHighlighter {
                    id: highlighter

                    // SyntaxHighlighter crashes when textEdit becomes null.
                    textEdit: area
                    definition: editor.definition
                    theme: editor.theme
                }
            }
        }

        DropArea {
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: drop => {
                if (drop.hasUrls) {
                    drop.accept(Qt.CopyAction);
                    const files = droppedFiles(drop.urls, drop.getDataAsString("application/vnd.portal.filetransfer") || drop.getDataAsString("application/vnd.portal.files"));
                    editor.fileDropped(files[0]);
                }
            }
        }
    }
}
