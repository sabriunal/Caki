import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.sabriunal.civit

Kirigami.Page {
    id: page

    required property Kirigami.Action settingsAction
    required property Kirigami.Action shortcutsAction
    required property Kirigami.Action aboutAction

    readonly property var tool: tools[currentIndex]
    readonly property var view: stack.children[currentIndex]?.item ?? null

    objectName: "toolPage"
    title: tool.name
    padding: 0

    actions: Kirigami.Action {
        objectName: "menuButton"
        text: i18n("Menu")
        icon.name: "application-menu"
        displayHint: Kirigami.DisplayHint.KeepVisible | Kirigami.DisplayHint.HideChildIndicator | (showActionText ? 0 : Kirigami.DisplayHint.IconOnly)
        children: [themeAction, themeSeparator, page.settingsAction, page.shortcutsAction, page.aboutAction]
    }
    ThemeAction {
        id: themeAction

        themes: colorThemes
    }
    Kirigami.Action {
        id: themeSeparator

        separator: true
        visible: themeAction.visible
    }

    onToolChanged: errorMessage.visible = false

    Connections {
        target: page.tool
        function onFileError(message: string): void {
            errorMessage.text = message;
            errorMessage.visible = message.length > 0;
        }
    }

    header: Kirigami.InlineMessage {
        id: errorMessage
        objectName: "errorMessage"
        position: Kirigami.InlineMessage.Position.Header
        type: Kirigami.MessageType.Error
        showCloseButton: true
    }

    // Every tool keeps its own input; views are created on first use.
    StackLayout {
        id: stack

        anchors.fill: parent
        currentIndex: page.tool ? tools.indexOf(page.tool) : 0

        Repeater {
            model: tools

            Loader {
                required property var modelData
                required property int index
                readonly property bool current: index === stack.currentIndex

                active: false
                onCurrentChanged: active = active || current
                Component.onCompleted: active = active || current
                onActiveChanged: {
                    if (active) {
                        setSource(modelData.view, { tool: modelData });
                    }
                }
            }
        }
    }
}
