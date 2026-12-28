import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

ColumnLayout {
    id: view

    required property var tool

    spacing: 0

    // Pages of the other tools are hidden, so their shortcuts are off.
    readonly property int actionHint: showActionText ? Kirigami.DisplayHint.NoPreference : Kirigami.DisplayHint.IconOnly

    readonly property list<Kirigami.Action> exportActions: [
        Kirigami.Action {
            text: i18n("Save…")
            displayHint: view.actionHint
            icon.name: "document-save-as"
            shortcut: standardKeys(StandardKey.Save)
            enabled: view.visible && view.tool.ready
            onTriggered: {
                saveDialog.selectedFile = view.tool.suggestedFile();
                saveDialog.open();
            }
        },
        Kirigami.Action {
            text: i18n("Copy")
            icon.name: "edit-copy"
            shortcut: "Ctrl+Shift+C"
            displayHint: view.actionHint
            enabled: view.visible && view.tool.ready
            onTriggered: {
                view.tool.copy();
                applicationWindow().showPassiveNotification(i18n("Copied"), "short");
            }
        }
    ]

    readonly property list<Kirigami.Action> inputActions: [
        Kirigami.Action {
            text: view.tool.action
            displayHint: view.actionHint
            icon.name: view.tool.icon
            shortcut: "Ctrl+Return"
            tooltip: i18n("Change the text here (Ctrl+Enter)")
            visible: view.tool.hasOutput
            enabled: view.visible && view.tool.canApply
            onTriggered: view.tool.apply()
        },
        Kirigami.Action {
            text: i18n("Open…")
            displayHint: view.actionHint
            icon.name: "document-open"
            shortcut: standardKeys(StandardKey.Open)
            enabled: view.visible
            onTriggered: openDialog.open()
        },
        Kirigami.Action {
            text: i18n("Paste")
            tooltip: i18n("Replace the text with the clipboard")
            icon.name: "edit-paste"
            displayHint: view.actionHint
            onTriggered: view.tool.paste()
        },
        Kirigami.Action {
            text: i18n("Clear")
            icon.name: "edit-clear-all"
            displayHint: view.actionHint
            onTriggered: view.tool.clear()
        }
    ]

    FileDialog {
        id: openDialog
        title: i18n("Open File")
        onAccepted: view.tool.load(selectedFile)
    }
    FileDialog {
        id: saveDialog
        title: i18n("Save File")
        fileMode: FileDialog.SaveFile
        onAccepted: view.tool.save(selectedFile)
    }

    Connections {
        target: view.tool
        function onTextAboutToChange(isHeavy: bool): void {
            input.prepareFor(isHeavy);
        }
        function onChangeStarted(): void {
            input.beginChange();
        }
        function onChangeFinished(isHeavy: bool): void {
            input.endChange(isHeavy);
        }
        function onTextReplaced(): void {
            input.goToStart();
        }
    }

    QQC2.Label {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        text: view.tool.description
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }

    OptionsBar {
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        visible: shown.length > 0
        tool: view.tool
    }

    Kirigami.Separator {
        Layout.fillWidth: true
    }

    CodeEditor {
        id: input

        objectName: "input"
        Layout.fillWidth: true
        Layout.fillHeight: true

        title: i18n("Text")
        actions: view.tool.hasOutput ? [...view.inputActions, ...view.exportActions] : view.inputActions
        placeholderText: i18n("Paste text or drop a file here…")
        language: view.tool.editorLanguage
        diagnostics: view.tool.diagnostics
        onEdited: view.tool.inputEdited()
        onRewriteNeeded: view.tool.rewrite()
        onPasting: {
            if (view.tool.clipboardIsHeavy()) {
                input.prepareFor(true);
            }
        }
        onUndoing: {
            if (view.tool.historyIsHeavy()) {
                input.prepareFor(true);
            }
        }
        onFileDropped: url => view.tool.load(url)
        Component.onCompleted: view.tool.attach(textDocument)
    }

    Kirigami.Separator {
        Layout.fillWidth: true
        visible: messages.visible
    }

    QQC2.ScrollView {
        id: messages

        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(messageList.contentHeight, Kirigami.Units.gridUnit * 8)
        visible: messageList.count > 0

        ListView {
            id: messageList

            objectName: "messages"
            model: view.tool.diagnostics
            clip: true

            delegate: QQC2.ItemDelegate {
                id: message

                required property var modelData

                width: ListView.view.width
                text: modelData.text
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing

                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: ({
                            ok: "data-success",
                            warning: "data-warning",
                            error: "data-error"
                        })[message.modelData.severity] ?? ""
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: message.text
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                }
                hoverEnabled: modelData.line > 0
                onClicked: {
                    if (modelData.line > 0) {
                        input.goTo(view.tool.positionOf(modelData.line, modelData.column));
                    }
                }
            }
        }
    }
}
