import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A list of files and downloads with their checksums
ColumnLayout {
    id: view

    required property var tool

    readonly property int actionHint: showActionText ? Kirigami.DisplayHint.NoPreference : Kirigami.DisplayHint.IconOnly

    function addAddress(): void {
        if (tool.addAddresses(address.text)) {
            address.clear();
        }
    }

    spacing: 0

    FileDialog {
        id: openDialog
        title: i18n("Add Files")
        fileMode: FileDialog.OpenFiles
        onAccepted: view.tool.addFiles(selectedFiles)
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
        tool: view.tool
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing

        QQC2.Label {
            text: i18n("URL") + ":"
        }
        QQC2.TextField {
            id: address

            objectName: "address"
            Layout.fillWidth: true
            Accessible.name: i18n("URL")
            placeholderText: "https://"
            inputMethodHints: Qt.ImhUrlCharactersOnly
            onAccepted: view.addAddress()
        }
        QQC2.Button {
            objectName: "addAddress"
            text: i18n("Download and Compute")
            icon.name: "download"
            enabled: address.text.trim().length > 0
            onClicked: view.addAddress()
        }
    }

    Kirigami.Separator {
        Layout.fillWidth: true
    }

    Kirigami.ActionToolBar {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        alignment: Qt.AlignLeft
        actions: [
            Kirigami.Action {
                text: i18n("Add Files…")
                displayHint: view.actionHint
                icon.name: "document-open"
                shortcut: standardKeys(StandardKey.Open)
                enabled: view.visible
                onTriggered: openDialog.open()
            },
            Kirigami.Action {
                text: i18n("Copy All")
                tooltip: i18n("Copy the list as sha256sum writes it")
                displayHint: view.actionHint
                icon.name: "edit-copy"
                shortcut: "Ctrl+Shift+C"
                enabled: view.visible && view.tool.ready
                onTriggered: {
                    view.tool.copyAll();
                    list.showCopied();
                }
            },
            Kirigami.Action {
                text: i18n("Clear")
                displayHint: view.actionHint
                icon.name: "edit-clear-all"
                enabled: list.count > 0
                onTriggered: view.tool.clear()
            }
        ]
    }

    FileList {
        id: list

        Layout.fillWidth: true
        Layout.fillHeight: true
        tool: view.tool
        emptyText: i18n("Add files or drop them here")
        emptyExplanation: i18n("Or enter the URL of a file above.")

        DropArea {
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: drop => {
                view.tool.addFiles(droppedFiles(drop.urls, drop.getDataAsString("application/vnd.portal.filetransfer") || drop.getDataAsString("application/vnd.portal.files")));
                drop.accept(Qt.CopyAction);
            }
        }
    }
}
