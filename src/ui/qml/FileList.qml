import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Files or packages with their hashes, for the tools with a list
Rectangle {
    id: root

    required property var tool
    required property string emptyText
    required property string emptyExplanation

    readonly property alias count: list.count

    function showCopied(): void {
        applicationWindow().showPassiveNotification(i18n("Copied"), "short");
    }

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor

    QQC2.ScrollView {
        anchors.fill: parent
        QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

        ListView {
            id: list

            objectName: "files"
            model: root.tool.files
            clip: true
            Accessible.name: i18n("Files")

            delegate: ColumnLayout {
                id: file

                required property int index
                required property string name
                required property bool remote
                required property string detail
                required property double progress
                required property string state
                required property string hash

                width: ListView.view.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.largeSpacing

                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        source: file.state === "error" ? "data-error" : file.remote ? "internet-services" : "text-x-generic"
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.Label {
                            Layout.fillWidth: true
                            text: file.name
                            textFormat: Text.PlainText
                            font.bold: true
                            elide: Text.ElideMiddle
                        }
                        Kirigami.SelectableLabel {
                            objectName: "hash"
                            Layout.fillWidth: true
                            visible: file.hash && file.state !== "error"
                            text: file.hash
                            textFormat: Text.PlainText
                            wrapMode: Text.WrapAnywhere
                            font: usesSystemFont ? Kirigami.Theme.fixedWidthFont : codeFont
                            Accessible.name: i18n("Hash")
                        }
                        QQC2.ProgressBar {
                            Layout.fillWidth: true
                            visible: file.state === "running"
                            indeterminate: file.progress < 0
                            value: Math.max(file.progress, 0)
                        }
                        QQC2.Label {
                            objectName: "detail"
                            Layout.fillWidth: true
                            visible: text
                            text: file.detail
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                            font: Kirigami.Theme.smallFont
                            color: file.state === "error" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                        }
                    }

                    QQC2.ToolButton {
                        objectName: "copyHash"
                        Layout.alignment: Qt.AlignTop
                        visible: file.state === "ok"
                        icon.name: "edit-copy"
                        display: QQC2.AbstractButton.IconOnly
                        text: i18n("Copy")
                        onClicked: {
                            root.tool.copy(file.index);
                            root.showCopied();
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: text
                    }
                    QQC2.ToolButton {
                        objectName: "removeFile"
                        Layout.alignment: Qt.AlignTop
                        icon.name: file.state === "running" ? "dialog-cancel" : "edit-delete-remove"
                        display: QQC2.AbstractButton.IconOnly
                        text: file.state === "running" ? i18n("Cancel") : i18n("Remove")
                        onClicked: root.tool.remove(file.index)
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: text
                    }
                }
                Kirigami.Separator {
                    Layout.fillWidth: true
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: root.count === 0
        icon.name: root.tool.icon
        text: root.emptyText
        explanation: root.emptyExplanation
    }
}
