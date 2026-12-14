import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

// Réglages → Wi-Fi (NetworkManager). Les identifiants sont stockés par NetworkManager.
Item {
    id: root
    property bool active: false
    property string selectedSsid: ""
    property string message: ""
    property bool messageOk: true
    onActiveChanged: if (active && Wifi.available && Wifi.networks.length === 0) Wifi.scan()

    Connections {
        target: Wifi
        function onConnectFinished(ok, message) {
            root.message = message
            root.messageOk = ok
            if (ok) passField.text = ""
        }
    }

    // Poste sans NetworkManager (Windows, poste de développement)
    Rectangle {
        anchors.fill: parent
        visible: !Wifi.available
        radius: theme.radius
        color: theme.panel
        border.color: theme.border
        ColumnLayout {
            anchors.centerIn: parent
            width: 460
            spacing: 10
            Icon { kind: "wifi"; color: theme.textFaint; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 52; Layout.preferredHeight: 52 }
            Text {
                text: qsTr("Wi-Fi non géré sur ce poste")
                color: theme.text; font.pixelSize: theme.fontLarge; font.bold: true
                Layout.alignment: Qt.AlignHCenter
            }
            Text {
                text: qsTr("La configuration Wi-Fi passe par NetworkManager (nmcli), présent sur le poste Linux de production.")
                color: theme.textDim; font.pixelSize: theme.fontSmall
                wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 12
        visible: Wifi.available

        Card {
            title: qsTr("Réseaux disponibles")
            subtitle: Wifi.statusText
            Layout.preferredWidth: 420
            Layout.fillHeight: true
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: Wifi.networks
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool selected: root.selectedSsid === modelData.ssid
                    width: list.width
                    height: 56
                    radius: 8
                    color: selected ? theme.tint(theme.accent, 0.18) : theme.panelAlt
                    border.color: modelData.inUse ? theme.ok : selected ? theme.accent : "transparent"
                    border.width: 2
                    MouseArea { anchors.fill: parent; onClicked: root.selectedSsid = modelData.ssid }
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10
                        Icon {
                            kind: "wifi"
                            color: modelData.signal >= 60 ? theme.ok : modelData.signal >= 35 ? theme.warn : theme.bad
                            Layout.preferredWidth: 26; Layout.preferredHeight: 26
                        }
                        ColumnLayout {
                            spacing: 0
                            Layout.fillWidth: true
                            Text { text: modelData.ssid; color: theme.text; font.pixelSize: theme.fontNormal; font.bold: modelData.inUse; elide: Text.ElideRight; Layout.fillWidth: true }
                            Text {
                                text: (modelData.inUse ? qsTr("Connecté · ") : "") + (modelData.security.length ? modelData.security : qsTr("Ouvert"))
                                color: modelData.inUse ? theme.ok : theme.textDim; font.pixelSize: 12
                            }
                        }
                        Text { text: modelData.signal + " %"; color: theme.textDim; font.pixelSize: theme.fontSmall }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    text: Wifi.busy ? qsTr("Recherche…") : qsTr("Aucun réseau trouvé.")
                    color: theme.textFaint
                    font.pixelSize: theme.fontSmall
                }
            }
            TouchButton {
                text: Wifi.busy ? qsTr("Recherche…") : qsTr("Rechercher")
                iconKind: "refresh"
                outlined: true
                enabled: !Wifi.busy
                Layout.fillWidth: true
                onClicked: Wifi.scan()
            }
        }

        Card {
            title: qsTr("Connexion")
            Layout.fillWidth: true
            Layout.fillHeight: true
            Text { text: qsTr("Réseau sélectionné"); color: theme.textFaint; font.pixelSize: 12 }
            Text {
                text: root.selectedSsid.length ? root.selectedSsid : qsTr("Choisir un réseau dans la liste")
                color: root.selectedSsid.length ? theme.text : theme.textDim
                font.pixelSize: root.selectedSsid.length ? theme.fontLarge : theme.fontSmall
                font.bold: root.selectedSsid.length > 0
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text { text: qsTr("Mot de passe"); color: theme.textFaint; font.pixelSize: 12; Layout.topMargin: 6 }
            AppTextField {
                id: passField
                echoMode: TextInput.Password
                placeholderText: qsTr("vide si réseau ouvert ou déjà enregistré")
                Layout.fillWidth: true
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhHiddenText
            }
            TouchButton {
                text: qsTr("Se connecter")
                tint: theme.ok
                enabled: !Wifi.busy && root.selectedSsid.length > 0
                Layout.fillWidth: true
                onClicked: {
                    root.messageOk = true
                    root.message = qsTr("Connexion à %1…").arg(root.selectedSsid)
                    Wifi.connectTo(root.selectedSsid, passField.text)
                }
            }
            Text {
                visible: text.length > 0
                text: root.message.length ? root.message : Wifi.lastError
                color: root.message.length && root.messageOk ? theme.textDim : theme.bad
                font.pixelSize: theme.fontSmall
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Item { Layout.fillHeight: true }
            Text {
                text: qsTr("Le mot de passe est transmis à NetworkManager, qui le conserve. L'application ne le stocke pas.")
                color: theme.textFaint; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true
            }
        }
    }
}
