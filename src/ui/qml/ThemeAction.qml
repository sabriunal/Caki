import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// The first entry of a menu: round buttons to follow the system, or to be light or dark. The menu
// stays open, so that one can see what changes. Light and dark are the themes of the settings that
// were chosen last.
Kirigami.Action {
    id: action

    visible: colorThemes.length > 0

    displayComponent: Item {
        id: item

        readonly property real buttonSize: Kirigami.Units.gridUnit * 2.25

        implicitWidth: 3 * buttonSize + 4 * Kirigami.Units.gridUnit
        implicitHeight: row.implicitHeight + 2 * Kirigami.Units.largeSpacing

        Row {
            id: row

            anchors.centerIn: parent
            // A menu can be too narrow for the whole space.
            spacing: Math.min(Kirigami.Units.gridUnit, (item.width - 3 * item.buttonSize) / 4)

            Repeater {
                model: colorThemes.length > 0 ? colorThemes[0].themes : []

                delegate: QQC2.AbstractButton {
                    id: button

                    // As in Backend.colorThemes
                    required property var modelData

                    objectName: "quick-" + modelData.value
                    implicitWidth: item.buttonSize
                    implicitHeight: implicitWidth
                    text: modelData.text
                    hoverEnabled: true
                    checked: colorMode === modelData.value
                    onClicked: colorMode = modelData.value
                    Accessible.role: Accessible.RadioButton
                    Accessible.checkable: true
                    Accessible.checked: checked

                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                    contentItem: Item {
                        Canvas {
                            readonly property var colors: modePreviews[button.modelData.value].map(preview => preview.background)

                            anchors.fill: parent
                            onColorsChanged: requestPaint()
                            onPaint: {
                                const context = getContext("2d");
                                const middle = width / 2;
                                context.reset();
                                context.fillStyle = colors[0];
                                context.beginPath();
                                context.arc(middle, middle, middle - 1, 0, 2 * Math.PI);
                                context.fill();
                                if (colors.length > 1) { // the lower right half
                                    context.fillStyle = colors[1];
                                    context.beginPath();
                                    context.arc(middle, middle, middle - 1, -Math.PI / 4, Math.PI * 3 / 4);
                                    context.fill();
                                }
                            }
                        }
                        Rectangle {
                            readonly property bool stands: button.checked || button.visualFocus || button.hovered

                            anchors.fill: parent
                            radius: width / 2
                            color: "transparent"
                            border.width: button.checked || button.visualFocus ? 2 : 1
                            border.color: stands ? Kirigami.Theme.highlightColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.3)
                        }
                        Rectangle {
                            visible: button.checked
                            anchors {
                                right: parent.right
                                bottom: parent.bottom
                            }
                            width: Kirigami.Units.iconSizes.small
                            height: width
                            radius: width / 2
                            color: Kirigami.Theme.highlightColor

                            Kirigami.Icon {
                                anchors.fill: parent
                                anchors.margins: 2
                                source: "checkmark"
                                isMask: true
                                color: Kirigami.Theme.highlightedTextColor
                            }
                        }
                    }
                }
            }
        }
    }
}
