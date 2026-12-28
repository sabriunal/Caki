import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A theme to choose, shown as a small picture of the window.
QQC2.AbstractButton {
    id: card

    /// With `text` and `previews`, as in Backend.colorThemes
    required property var theme

    implicitWidth: Kirigami.Units.gridUnit * 7
    implicitHeight: contentItem.implicitHeight
    text: theme.text
    hoverEnabled: true
    Accessible.role: Accessible.RadioButton
    Accessible.checkable: true
    Accessible.checked: checked

    component Line: Rectangle {
        implicitHeight: 3
        radius: 1.5
    }

    component Preview: Rectangle {
        id: preview

        required property var colors

        color: colors.background

        Rectangle {
            id: side

            width: Math.round(parent.width * 0.3)
            height: parent.height
            color: preview.colors.window

            Column {
                anchors {
                    fill: parent
                    margins: 6
                }
                spacing: 5

                Line {
                    width: parent.width
                    color: preview.colors.accent
                }
                Repeater {
                    model: [0.8, 0.6, 0.7]

                    Line {
                        required property real modelData

                        width: parent.width * modelData
                        color: preview.colors.text
                        opacity: 0.6
                    }
                }
            }
        }
        Column {
            anchors {
                left: side.right
                right: parent.right
                top: parent.top
                margins: 8
            }
            spacing: 6

            Repeater {
                // Indent, length of the key and of the value, as in code
                model: [[0, 0.3, 0.45], [0.12, 0.25, 0.3], [0.12, 0.2, 0.5], [0, 0.35, 0.2]]

                Row {
                    id: code

                    required property var modelData
                    required property int index

                    width: parent.width
                    leftPadding: width * modelData[0]
                    spacing: 4

                    Line {
                        width: code.width * code.modelData[1]
                        color: code.index % 2 ? preview.colors.text : preview.colors.accent
                    }
                    Line {
                        width: code.width * code.modelData[2]
                        color: preview.colors.marks[(code.index + 2) % 3]
                    }
                }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Kirigami.Units.gridUnit * 3.5
            radius: Kirigami.Units.cornerRadius
            color: "transparent"
            border.width: card.checked || card.visualFocus ? 2 : 1
            border.color: card.checked || card.visualFocus || card.hovered
                ? Kirigami.Theme.focusColor
                : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.25)

            Item {
                id: picture

                anchors {
                    fill: parent
                    margins: 3
                }

                // Two halves of the same picture if the theme follows the system
                Repeater {
                    model: card.theme.previews

                    Item {
                        id: part

                        required property var modelData
                        required property int index

                        x: index * width
                        width: picture.width / card.theme.previews.length
                        height: picture.height
                        clip: true

                        Preview {
                            x: -part.x
                            width: picture.width
                            height: picture.height
                            colors: part.modelData
                        }
                    }
                }
            }
            Rectangle {
                anchors {
                    right: parent.right
                    bottom: parent.bottom
                    margins: 6
                }
                visible: card.checked
                width: Kirigami.Units.iconSizes.small + 4
                height: width
                radius: width / 2
                color: Kirigami.Theme.focusColor

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Kirigami.Units.iconSizes.small
                    height: width
                    source: "checkmark"
                    isMask: true
                    color: Kirigami.Theme.backgroundColor
                }
            }
        }
        QQC2.Label {
            Layout.fillWidth: true
            text: card.text
            font.bold: card.checked
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }
}
