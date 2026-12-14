import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

ApplicationWindow {
    id: window
    width: 1024
    height: 600
    minimumWidth: 1024
    minimumHeight: 600
    visible: true
    visibility: appFullScreen ? Window.FullScreen : Window.Windowed
    title: qsTr("Pilotage GPT-9803")
    color: theme.bg

    Theme { id: theme }

    // Palette sombre appliquée à tous les contrôles standard (listes déroulantes,
    // boîtes de dialogue, champs) pour éviter les zones blanches.
    palette.window: theme.panel
    palette.windowText: theme.text
    palette.base: theme.field
    palette.alternateBase: theme.panelAlt
    palette.text: theme.text
    palette.button: theme.panelAlt
    palette.buttonText: theme.text
    palette.highlight: theme.accent
    palette.highlightedText: "white"
    palette.placeholderText: theme.textFaint
    palette.mid: theme.borderStrong
    palette.dark: theme.border
    palette.light: theme.panelAlt
    palette.toolTipBase: theme.panelAlt
    palette.toolTipText: theme.text

    property int currentPage: 0

    header: Rectangle {
        height: 60
        color: theme.panel
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.border }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 10
            spacing: 8
            ColumnLayout {
                spacing: -2
                Layout.preferredWidth: 196
                Text {
                    text: "GPT-9803"
                    color: theme.text
                    font.pixelSize: 22
                    font.bold: true
                }
                Text {
                    text: appSimulated ? qsTr("MODE SIMULATION") : qsTr("Pilotage du testeur")
                    color: appSimulated ? theme.warn : theme.textDim
                    font.pixelSize: 11
                    font.bold: appSimulated
                    font.letterSpacing: 0.8
                }
            }
            Item { Layout.fillWidth: true }
            // Trois états affichés séparément.
            StatusPill {
                title: qsTr("Testeur")
                detail: TestCtl.testerStateUnknown ? qsTr("État inconnu")
                        : Tester.identified ? Tester.model + " · " + (Tester.activeMode === "RS232" ? "RS-232" : "USB")
                        : Tester.busy ? qsTr("Connexion…") : qsTr("Non identifié")
                stateColor: TestCtl.testerStateUnknown || Tester.linkLost ? theme.bad
                            : Tester.identified ? theme.ok : theme.warn
                Layout.preferredWidth: 236
            }
            StatusPill {
                title: qsTr("Wi-Fi")
                detail: Wifi.connected ? Wifi.activeSsid + " · " + Wifi.activeSignal + " %"
                        : Wifi.available ? qsTr("Non connecté") : qsTr("Non géré sur ce poste")
                stateColor: Wifi.connected ? theme.ok : Wifi.available ? theme.warn : theme.neutral
                Layout.preferredWidth: 236
            }
            StatusPill {
                title: qsTr("Cloud")
                detail: Sync.stateText
                stateColor: !Settings.cloudEnabled ? theme.neutral
                            : Sync.state === "ERROR" ? theme.bad
                            : Sync.state === "PENDING" || Sync.state === "SENDING" ? theme.warn : theme.ok
                Layout.preferredWidth: 236
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Navigation tactile
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 104
            color: theme.panel
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: theme.border }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                anchors.topMargin: 10
                spacing: 8
                Repeater {
                    model: [
                        { label: qsTr("Test"), icon: "test" },
                        { label: qsTr("Historique"), icon: "history" },
                        { label: qsTr("Réglages"), icon: "settings" }
                    ]
                    delegate: Rectangle {
                        required property int index
                        required property var modelData
                        readonly property bool selected: window.currentPage === index
                        Layout.fillWidth: true
                        Layout.preferredHeight: 88
                        radius: theme.radius
                        color: selected ? theme.tint(theme.accent, 0.22) : navMouse.pressed ? theme.panelAlt : "transparent"
                        border.color: selected ? theme.accent : "transparent"
                        Rectangle {
                            visible: parent.selected
                            width: 4; radius: 2
                            height: parent.height - 24
                            anchors.left: parent.left
                            anchors.leftMargin: -6
                            anchors.verticalCenter: parent.verticalCenter
                            color: theme.accent
                        }
                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 6
                            Icon {
                                kind: modelData.icon
                                color: parent.parent.selected ? theme.text : theme.textDim
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 30
                            }
                            Text {
                                text: modelData.label
                                color: parent.parent.selected ? theme.text : theme.textDim
                                font.pixelSize: theme.fontSmall
                                font.bold: parent.parent.selected
                                Layout.alignment: Qt.AlignHCenter
                            }
                        }
                        MouseArea { id: navMouse; anchors.fill: parent; onClicked: window.currentPage = index }
                    }
                }
                Item { Layout.fillHeight: true }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: storageText.implicitHeight + 14
                    radius: 8
                    color: Storage.writable ? "transparent" : theme.tint(theme.bad, 0.25)
                    border.color: Storage.writable ? theme.border : theme.bad
                    Text {
                        id: storageText
                        anchors.centerIn: parent
                        width: parent.width - 8
                        text: Storage.writable ? qsTr("Stockage\nlocal OK") : qsTr("Stockage\nindisponible")
                        color: Storage.writable ? theme.textFaint : theme.bad
                        font.pixelSize: 12
                        font.bold: !Storage.writable
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: window.currentPage
            TestPage { id: testPage; pageActive: window.currentPage === 0 }
            HistoryPage { objectName: "historyPage"; pageActive: window.currentPage === 1 }
            SettingsPage { objectName: "settingsPage" }
        }
    }
}
