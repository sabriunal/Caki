import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components

// Builds controls automatically from the options of a tool.
Flow {
    id: bar

    required property var tool
    readonly property var shown: tool.options.filter(o => !tool.hiddenOptions.includes(o.key))

    spacing: Kirigami.Units.largeSpacing

    Repeater {
        model: bar.shown

        Loader {
            id: loader

            required property var modelData

            sourceComponent: ({ bool: boolOption, choice: choiceOption, format: formatOption, file: fileOption })[modelData.type]

            Component {
                id: boolOption

                QQC2.CheckBox {
                    objectName: "option-" + loader.modelData.key
                    text: loader.modelData.label
                    checked: bar.tool.optionValues[loader.modelData.key]
                    onToggled: bar.tool.setOption(loader.modelData.key, checked)
                }
            }

            Component {
                id: choiceOption

                RowLayout {
                    spacing: Kirigami.Units.smallSpacing

                    QQC2.Label {
                        text: loader.modelData.label + ":"
                    }
                    QQC2.ComboBox {
                        objectName: "option-" + loader.modelData.key
                        Accessible.name: loader.modelData.label
                        model: loader.modelData.choices
                        textRole: "text"
                        valueRole: "value"
                        onActivated: bar.tool.setOption(loader.modelData.key, currentValue)
                        Component.onCompleted: currentIndex = indexOfValue(bar.tool.optionValues[loader.modelData.key])
                    }
                }
            }

            Component {
                id: formatOption

                Components.SegmentedButton {
                    id: buttons

                    objectName: "option-" + loader.modelData.key
                    Accessible.name: loader.modelData.label
                    Component.onCompleted: actions = loader.modelData.choices.map(choice => formatAction.createObject(buttons, {
                        text: choice.text,
                        value: choice.value
                    }))

                    Component {
                        id: formatAction

                        Kirigami.Action {
                            id: action

                            property string value
                            readonly property bool current: bar.tool.optionValues[loader.modelData.key] === value

                            checkable: true
                            checked: current
                            onTriggered: {
                                bar.tool.setOption(loader.modelData.key, value);
                                // Clicking broke the binding.
                                checked = Qt.binding(() => action.current);
                            }
                        }
                    }
                }
            }

            Component {
                id: fileOption

                RowLayout {
                    id: fileRow

                    readonly property string path: bar.tool.optionValues[loader.modelData.key]

                    spacing: Kirigami.Units.smallSpacing

                    QQC2.Label {
                        text: loader.modelData.label + ":"
                    }
                    QQC2.Button {
                        icon.name: "document-open"
                        text: fileRow.path ? fileRow.path.split("/").pop() : i18n("Choose…")
                        onClicked: dialog.open()
                        QQC2.ToolTip.visible: hovered && fileRow.path
                        QQC2.ToolTip.text: fileRow.path
                    }
                    QQC2.ToolButton {
                        visible: fileRow.path
                        icon.name: "edit-clear"
                        display: QQC2.AbstractButton.IconOnly
                        text: i18n("Remove")
                        onClicked: bar.tool.setOption(loader.modelData.key, "")
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: text
                    }
                    FileDialog {
                        id: dialog
                        title: loader.modelData.label
                        nameFilters: [loader.modelData.filter]
                        onAccepted: bar.tool.setOption(loader.modelData.key, selectedFile)
                    }
                }
            }
        }
    }
}
