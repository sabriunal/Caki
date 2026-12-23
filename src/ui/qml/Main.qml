import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.config as KConfig
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kirigamiaddons.formcard as FormCard

Kirigami.ApplicationWindow {
    id: root

    title: i18n("Caki")
    width: Kirigami.Units.gridUnit * 60
    height: Kirigami.Units.gridUnit * 38
    minimumWidth: Kirigami.Units.gridUnit * 18
    minimumHeight: Kirigami.Units.gridUnit * 20

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.NoNavigationButtons

    KConfig.WindowStateSaver {
        configGroupName: "MainWindow"
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        context: Qt.ApplicationShortcut
        onActivated: Qt.quit()
    }

    globalDrawer: Kirigami.OverlayDrawer {
        id: sidebar

        edge: Qt.application.layoutDirection === Qt.RightToLeft ? Qt.RightEdge : Qt.LeftEdge
        modal: !root.wideScreen
        onModalChanged: drawerOpen = !modal
        drawerOpen: root.wideScreen
        handleVisible: modal
        width: Kirigami.Units.gridUnit * 13

        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0

        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false

        contentItem: ColumnLayout {
            spacing: 0

            Kirigami.AbstractApplicationHeader {
                Layout.fillWidth: true
                Kirigami.Heading {
                    anchors.fill: parent
                    leftPadding: Kirigami.Units.largeSpacing
                    verticalAlignment: Text.AlignVCenter
                    text: i18n("Caki")
                }
            }

            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    id: toolList

                    objectName: "toolList"
                    model: tools
                    currentIndex: root.contextIndex
                    clip: true
                    Accessible.name: i18n("Tools")

                    delegate: ColumnLayout {
                        id: row

                        required property var modelData
                        required property int index
                        readonly property bool startsCategory: index === 0
                            || tools[index - 1].category !== modelData.category

                        width: ListView.view.width
                        spacing: 0

                        Kirigami.ListSectionHeader {
                            Layout.fillWidth: true
                            visible: row.startsCategory
                            text: row.modelData.category
                        }
                        Delegates.RoundedItemDelegate {
                            Layout.fillWidth: true
                            text: row.modelData.name
                            icon.name: row.modelData.icon
                            highlighted: row.index === root.contextIndex
                            onClicked: {
                                currentIndex = row.index;
                                if (sidebar.modal) {
                                    sidebar.close();
                                }
                            }
                        }
                    }
                }
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }
            Delegates.RoundedItemDelegate {
                objectName: "settingsButton"
                Layout.fillWidth: true
                text: i18n("Settings")
                icon.name: "settings-configure"
                onClicked: root.openDialog(settingsPage, 36)
            }
            Delegates.RoundedItemDelegate {
                objectName: "aboutButton"
                Layout.fillWidth: true
                text: i18n("About Caki")
                icon.name: "help-about"
                onClicked: root.openDialog(aboutPage, 32)
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Preferences]
        onActivated: root.openDialog(settingsPage, 36)
    }

    function openDialog(component: Component, height: int): void {
        if (sidebar.modal) {
            sidebar.close();
        }
        // Kirigami would create the page outside of any window and Qt warns
        // about that, so it gets a finished page.
        const page = component.createObject(root.pageStack);
        root.pageStack.pushDialogLayer(page, {}, {
            width: Kirigami.Units.gridUnit * 30,
            height: Kirigami.Units.gridUnit * height
        });
        page.dialog.closing.connect(() => page.destroy(1000));
    }

    // Inside the delegates `currentIndex` would mean the one of the ListView.
    readonly property int contextIndex: currentIndex

    Component {
        id: aboutPage

        FormCard.AboutPage {
            readonly property var dialog: QQC2.ApplicationWindow.window

            objectName: "aboutPage"
            aboutData: root.about
        }
    }
    readonly property var about: aboutData

    Component {
        id: settingsPage

        SettingsPage {}
    }

    pageStack.initialPage: ToolPage {}
}
