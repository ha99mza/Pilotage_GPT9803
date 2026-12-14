import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

// Réglages → Testeur : profils USB et RS-232 mémorisés séparément.
ScrollPage {
    id: root
    property string mode: Tester.activeMode
    property string port: ""
    property int baud: 9600

    function load(m) {
        const p = Tester.storedProfile(m)
        root.mode = m
        root.port = p.port
        root.baud = p.baud
        portField.editText = p.port
        baudBox.currentIndex = Math.max(0, Tester.rs232BaudRates.indexOf(p.baud))
    }
    Component.onCompleted: load(Tester.activeMode)

    // Changement bloqué pendant un essai ou en état inconnu
    Rectangle {
        visible: !Tester.canChangeProfile
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        radius: theme.radius
        color: theme.tint(theme.warn, 0.18)
        border.color: theme.warn
        Text {
            anchors.centerIn: parent
            text: Tester.lockReason
            color: theme.text; font.pixelSize: theme.fontSmall; font.bold: true
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        Card {
            title: qsTr("Profil de connexion")
            subtitle: qsTr("Actif : %1 · %2").arg(Tester.activeMode === "RS232" ? "RS-232" : "USB").arg(Tester.activePort)
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop

            FormRow {
                label: qsTr("Liaison")
                SegmentedControl {
                    options: [{ value: "USB", label: "USB" }, { value: "RS232", label: "RS-232" }]
                    value: root.mode
                    segmentWidth: 130
                    enabled: Tester.canChangeProfile
                    onActivated: (v) => root.load(v)
                }
            }
            FormRow {
                label: qsTr("Port")
                hint: qsTr("/dev/serial/by-id/… recommandé")
                ComboBox {
                    id: portField
                    editable: true
                    Layout.fillWidth: true
                    implicitHeight: theme.touch
                    font.pixelSize: theme.fontSmall
                    model: Tester.ports.map(p => p.path)
                    onEditTextChanged: root.port = editText
                    onActivated: root.port = currentText
                    background: Rectangle {
                        radius: theme.radius
                        color: theme.field
                        border.color: portField.activeFocus ? theme.accent : theme.borderStrong
                        border.width: portField.activeFocus ? 2 : 1
                    }
                    delegate: ItemDelegate {
                        required property int index
                        width: portField.width
                        height: 56
                        background: Rectangle { color: parent.highlighted || parent.down ? theme.panelAlt : theme.panel }
                        contentItem: Column {
                            spacing: 2
                            Text {
                                text: Tester.ports[index].path + (Tester.ports[index].stable ? qsTr("   ★ stable") : "")
                                color: theme.text; font.pixelSize: 15
                            }
                            Text { text: Tester.ports[index].description; color: theme.textDim; font.pixelSize: 12 }
                        }
                        onClicked: { portField.currentIndex = index; root.port = Tester.ports[index].path; portField.popup.close() }
                    }
                }
                TouchButton {
                    iconKind: "refresh"
                    text: ""
                    outlined: true
                    Layout.preferredWidth: theme.touch + 6
                    implicitWidth: theme.touch + 6
                    onClicked: Tester.refreshPorts()
                }
            }
            FormRow {
                label: qsTr("Débit")
                hint: qsTr("8 bits · sans parité · 1 stop · sans contrôle de flux")
                Text {
                    visible: root.mode === "USB"
                    text: qsTr("%1 bauds — fixe en USB direct").arg(Tester.usbBaudRate)
                    color: theme.text; font.pixelSize: theme.fontNormal
                }
                ComboBox {
                    id: baudBox
                    visible: root.mode === "RS232"
                    model: Tester.rs232BaudRates
                    Layout.preferredWidth: 200
                    implicitHeight: theme.touch
                    font.pixelSize: theme.fontNormal
                    onActivated: root.baud = Tester.rs232BaudRates[currentIndex]
                    background: Rectangle { radius: theme.radius; color: theme.field; border.color: theme.borderStrong }
                }
                Item { Layout.fillWidth: true }
            }
            // Rappel du réglage côté testeur
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: reminder.implicitHeight + 18
                radius: 8
                color: theme.tint(theme.accent, 0.12)
                border.color: theme.tint(theme.accent, 0.5)
                Text {
                    id: reminder
                    anchors.fill: parent
                    anchors.margins: 9
                    wrapMode: Text.WordWrap
                    color: theme.text
                    font.pixelSize: 14
                    textFormat: Text.StyledText
                    text: root.mode === "USB"
                          ? qsTr("Sur le GPT-9803 : <b>UTILITY → INTER → USB</b>. Câble USB sur le port arrière du testeur.")
                          : qsTr("Sur le GPT-9803 : <b>UTILITY → INTER → RS232</b>, au même débit. Choisir aussi RS-232 pour un "
                                 + "adaptateur USB–RS-232 branché sur la prise RS-232 du testeur.")
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                TouchButton {
                    text: qsTr("Tester la connexion")
                    outlined: true
                    enabled: Tester.canChangeProfile && !Tester.busy && root.port.length > 0
                    Layout.fillWidth: true
                    onClicked: Tester.testConnection(root.mode, root.port, root.baud)
                }
                TouchButton {
                    text: qsTr("Enregistrer et utiliser")
                    tint: theme.ok
                    enabled: Tester.canChangeProfile && !Tester.busy && root.port.length > 0
                    Layout.fillWidth: true
                    onClicked: Tester.applyProfile(root.mode, root.port, root.baud)
                }
            }
        }

        // Identité du testeur
        Card {
            title: qsTr("Testeur")
            Layout.preferredWidth: 250
            Layout.fillHeight: true
            RowLayout {
                spacing: 10
                Rectangle {
                    width: 14; height: 14; radius: 7
                    color: Tester.identified ? theme.ok : Tester.busy ? theme.warn : theme.bad
                }
                Text {
                    text: Tester.identified ? qsTr("Identifié") : Tester.busy ? qsTr("Connexion…") : qsTr("Non identifié")
                    color: theme.text; font.pixelSize: theme.fontNormal; font.bold: true
                }
            }
            Repeater {
                model: [
                    [qsTr("Modèle"), Tester.model],
                    [qsTr("N° de série"), Tester.serial],
                    [qsTr("Firmware"), Tester.firmware]
                ]
                delegate: ColumnLayout {
                    required property var modelData
                    spacing: 0
                    Layout.fillWidth: true
                    Text { text: modelData[0]; color: theme.textFaint; font.pixelSize: 12 }
                    Text { text: modelData[1].length ? modelData[1] : "—"; color: theme.text; font.pixelSize: theme.fontSmall; font.bold: true }
                }
            }
            Text {
                text: Tester.message.length ? Tester.message : (Tester.identified ? "" : Tester.statusText)
                color: Tester.identified ? theme.textDim : theme.warn
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Item { Layout.fillHeight: true }
        }
    }
}
