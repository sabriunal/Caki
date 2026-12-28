import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

// Every shortcut of Caki. They are set where they are used, so a new one has to be added here, too.
FormCard.FormCardPage {
    id: page

    readonly property var dialog: QQC2.ApplicationWindow.window

    objectName: "shortcutsPage"
    title: i18n("Keyboard Shortcuts")

    component Keys: FormCard.FormTextDelegate {
        id: entry

        required property var keys

        // Not every desktop has keys for each of the standard ones.
        visible: label.text !== ""
        trailing: QQC2.Label {
            id: label

            text: shortcutText(entry.keys)
            color: Kirigami.Theme.disabledTextColor
        }
    }

    FormCard.FormHeader {
        title: i18n("General")
    }
    FormCard.FormCard {
        Keys {
            text: i18n("Settings")
            keys: StandardKey.Preferences
        }
        Keys {
            text: i18n("Keyboard Shortcuts")
            keys: "Ctrl+F1"
        }
        Keys {
            text: i18n("Quit")
            keys: StandardKey.Quit
        }
    }

    FormCard.FormHeader {
        title: i18n("Tools")
    }
    FormCard.FormCard {
        Keys {
            text: i18n("Open or add files")
            keys: StandardKey.Open
        }
        Keys {
            text: i18n("Change the text with the tool")
            keys: "Ctrl+Return"
        }
        Keys {
            text: i18n("Copy the result")
            keys: "Ctrl+Shift+C"
        }
        Keys {
            text: i18n("Save the result")
            keys: StandardKey.Save
        }
        Keys {
            text: i18n("Undo")
            keys: StandardKey.Undo
        }
        Keys {
            text: i18n("Redo")
            keys: StandardKey.Redo
        }
    }
}
