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

    // Without the color themes, there is nothing to choose between.
    header: QQC2.TabBar {
        id: tabs

        objectName: "settingsTabs"
        visible: count > 1
        // From the top, when the other tab has its place
        onCurrentIndexChanged: Qt.callLater(() => page.flickable.contentY = page.flickable.originY - page.flickable.topMargin)

        QQC2.TabButton {
            text: i18n("General")
        }
        // The first group is short and stands with the general settings.
        Repeater {
            model: colorThemes.slice(1)

            QQC2.TabButton {
                required property var modelData

                text: modelData.title
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        visible: tabs.currentIndex === 0

        FormCard.FormCard {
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
        model: colorThemes

        ColumnLayout {
            id: group

            required property int index
            required property var modelData

            Layout.fillWidth: true
            Layout.topMargin: index > 0 ? Kirigami.Units.largeSpacing : 0
            spacing: 0
            visible: tabs.currentIndex === index

            FormCard.FormHeader {
                visible: group.index === 0 // The others have it on their tab.
                title: group.modelData.title
            }
            FormCard.FormCard {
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

                            readonly property bool isMode: group.index === 0

                            objectName: (isMode ? "mode-" : "theme-") + modelData.value
                            Layout.fillWidth: true
                            theme: isMode ? {
                                text: modelData.text,
                                previews: modePreviews[modelData.value]
                            } : modelData
                            checked: (isMode ? colorMode : colorTheme) === modelData.value
                            onClicked: {
                                if (isMode) {
                                    colorMode = modelData.value;
                                } else {
                                    colorTheme = modelData.value;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
