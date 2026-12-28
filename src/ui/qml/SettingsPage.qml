import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
    id: page

    readonly property var dialog: QQC2.ApplicationWindow.window

    objectName: "settingsPage"
    title: i18n("Settings")

    // It takes room at the right; without the same at the left, the settings would not be below the
    // tabs.
    readonly property real scrollBarWidth: width - flickable.width

    // Without the color themes, there is nothing to choose between.
    header: Item {
        visible: tabs.count > 1
        implicitHeight: tabs.implicitHeight

        QQC2.TabBar {
            id: tabs

            // Above the settings, which stay in the middle of a wide window
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(Kirigami.Units.gridUnit * 30, parent.width)

            objectName: "settingsTabs"
            // From the top, when the other tab has its place
            onCurrentIndexChanged: Qt.callLater(() => page.flickable.contentY = page.flickable.originY - page.flickable.topMargin)

            QQC2.TabButton {
                width: tabs.width / tabs.count
                text: i18n("General")
            }
            // The first group is only in the menu; see ThemeAction.
            Repeater {
                model: colorThemes.slice(1)

                QQC2.TabButton {
                    width: tabs.width / tabs.count
                    required property var modelData

                    text: modelData.title
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: page.scrollBarWidth
        spacing: 0
        visible: tabs.currentIndex === 0

        FormCard.FormCard {
            maximumWidth: tabs.width
            Layout.topMargin: Kirigami.Units.largeSpacing

            FormCard.FormComboBoxDelegate {
                objectName: "languageSetting"
                text: i18n("Language")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: languages
                Component.onCompleted: currentIndex = Math.max(0, indexOfValue(language))
                onActivated: language = currentValue
            }
            FormCard.FormButtonDelegate {
                objectName: "restartButton"
                visible: languageNeedsRestart
                text: i18n("Restart Now")
                description: i18n("The language changes when Caki starts again. Text that is not saved is lost.")
                icon.name: "system-reboot"
                onClicked: restart()
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "actionTextSetting"
                text: i18n("Show text beside the icons")
                description: i18n("For the buttons of the toolbars")
                checked: showActionText
                onToggled: showActionText = checked
            }
        }
    }

    Repeater {
        model: colorThemes.slice(1)

        ColumnLayout {
            id: group

            required property int index
            required property var modelData

            Layout.fillWidth: true
            Layout.leftMargin: page.scrollBarWidth
            spacing: 0
            visible: tabs.currentIndex === index + 1

            FormCard.FormCard {
                maximumWidth: tabs.width
                Layout.topMargin: Kirigami.Units.largeSpacing

                GridLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    columns: Math.max(1, Math.floor(width / (Kirigami.Units.gridUnit * 8)))
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.largeSpacing
                    uniformCellWidths: true

                    Repeater {
                        model: group.modelData.themes

                        ThemeCard {
                            required property var modelData

                            objectName: "theme-" + modelData.value
                            Layout.fillWidth: true
                            theme: modelData
                            checked: colorTheme === modelData.value
                            onClicked: colorTheme = modelData.value
                        }
                    }
                }
            }
        }
    }
}
