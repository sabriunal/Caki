import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// NuGet packages, which become the sources of a Flatpak manifest
ColumnLayout {
    id: view

    required property var tool

    readonly property int actionHint: showActionText ? Kirigami.DisplayHint.NoPreference : Kirigami.DisplayHint.IconOnly

    function addPackages(): void {
        // The version may just have been typed.
        if ((!version.text.trim() || tool.setVersion(version.text)) && tool.addPackages(packages.text)) {
            packages.clear();
        }
    }

    spacing: 0

    FileDialog {
        id: saveDialog
        title: i18n("Save File")
        fileMode: FileDialog.SaveFile
        onAccepted: view.tool.save(selectedFile)
    }

    QQC2.Label {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        text: view.tool.description
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing

        QQC2.Label {
            text: i18n("Version") + ":"
        }
        QQC2.TextField {
            id: version

            objectName: "version"
            Layout.preferredWidth: Kirigami.Units.gridUnit * 7
            Accessible.name: i18n("Version")
            placeholderText: "8.0.26"
            text: view.tool.version
            onEditingFinished: {
                if (text.trim()) {
                    view.tool.setVersion(text);
                }
            }
        }
        QQC2.Label {
            Layout.leftMargin: Kirigami.Units.largeSpacing
            text: i18n("Packages") + ":"
        }
        QQC2.TextField {
            id: packages

            objectName: "packages"
            Layout.fillWidth: true
            Accessible.name: i18n("Packages")
            placeholderText: "Microsoft.NETCore.App.Ref"
            onAccepted: view.addPackages()
        }
        QQC2.Button {
            objectName: "addPackages"
            text: i18n("Add")
            icon.name: "list-add"
            enabled: packages.text.trim().length > 0
            onClicked: view.addPackages()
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
                text: i18n("Copy JSON")
                tooltip: i18n("Copy the sources for the manifest")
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
                text: i18n("Save JSON…")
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
        emptyText: i18n("Enter the names of packages")
        emptyExplanation: i18n("Several names can be pasted at once. For another version write Name/1.2.3.")
    }
}
