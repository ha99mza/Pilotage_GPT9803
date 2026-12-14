import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

// Réglages → Cloud. Le secret n'est jamais réaffiché.
ScrollPage {
    id: root
    property string authType: Settings.cloudAuthType

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        Card {
            title: qsTr("Service cloud")
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop

            AppCheckBox {
                id: enabledBox
                checked: Settings.cloudEnabled
                text: qsTr("Envoyer les essais au cloud")
                font.pixelSize: theme.fontNormal
            }
            FormRow {
                label: qsTr("URL")
                hint: qsTr("HTTPS obligatoire")
                AppTextField {
                    id: urlField
                    text: Settings.cloudUrl
                    placeholderText: "https://api.exemple.fr/v1/tests"
                    Layout.fillWidth: true
                    font.pixelSize: theme.fontSmall
                    inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
                }
            }
            FormRow {
                label: qsTr("Authentification")
                SegmentedControl {
                    options: [{ value: "NONE", label: qsTr("Aucune") }, { value: "BEARER", label: "Bearer" },
                              { value: "HEADER", label: qsTr("En-tête") }]
                    value: root.authType
                    segmentWidth: 100
                    onActivated: (v) => root.authType = v
                }
                Item { Layout.fillWidth: true }
            }
            FormRow {
                visible: root.authType === "HEADER"
                label: qsTr("Nom de l'en-tête")
                AppTextField {
                    id: headerField
                    text: Settings.cloudAuthHeaderName
                    Layout.preferredWidth: 220
                    font.pixelSize: theme.fontSmall
                }
                Item { Layout.fillWidth: true }
            }
            FormRow {
                visible: root.authType !== "NONE"
                label: qsTr("Jeton / clé")
                hint: Settings.cloudHasSecret ? qsTr("configuré (jamais réaffiché)") : qsTr("non configuré")
                AppTextField {
                    id: secretField
                    echoMode: TextInput.Password
                    placeholderText: Settings.cloudHasSecret ? qsTr("•••••• inchangé si vide") : qsTr("saisir le secret")
                    Layout.fillWidth: true
                    font.pixelSize: theme.fontSmall
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhHiddenText
                }
                TouchButton {
                    text: qsTr("Effacer")
                    outlined: true
                    tint: theme.bad
                    enabled: Settings.cloudHasSecret
                    Layout.preferredWidth: 110
                    onClicked: Settings.saveCloud(enabledBox.checked, urlField.text, root.authType, headerField.text, "", true)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                TouchButton {
                    text: qsTr("Enregistrer")
                    tint: theme.ok
                    Layout.preferredWidth: 200
                    onClicked: {
                        const ok = Settings.saveCloud(enabledBox.checked, urlField.text, root.authType, headerField.text,
                                                      secretField.text, false)
                        secretField.text = ""
                        msg.ok = ok
                        msg.text = ok ? qsTr("Configuration enregistrée.") : Settings.lastError
                    }
                }
                Text {
                    id: msg
                    property bool ok: true
                    color: ok ? theme.ok : theme.bad
                    font.pixelSize: theme.fontSmall
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }
        }

        Card {
            title: qsTr("File d'envoi")
            Layout.preferredWidth: 250
            Layout.fillHeight: true
            Text {
                text: Sync.stateText
                color: theme.text
                font.pixelSize: theme.fontNormal
                font.bold: true
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            RowLayout {
                spacing: 10
                Repeater {
                    model: [[qsTr("En attente"), Sync.pendingCount, theme.warn], [qsTr("En erreur"), Sync.errorCount, theme.bad]]
                    delegate: Rectangle {
                        required property var modelData
                        Layout.preferredWidth: 104
                        Layout.preferredHeight: 70
                        radius: 8
                        color: theme.panelAlt
                        Column {
                            anchors.centerIn: parent
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: modelData[1]
                                color: modelData[1] > 0 ? modelData[2] : theme.text
                                font.pixelSize: 28; font.bold: true
                            }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData[0]; color: theme.textDim; font.pixelSize: 12 }
                        }
                    }
                }
            }
            Text {
                visible: Sync.lastError.length > 0
                text: qsTr("Dernière erreur : ") + Sync.lastError
                color: theme.warn
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Item { Layout.fillHeight: true }
            TouchButton {
                text: qsTr("Réessayer")
                iconKind: "refresh"
                outlined: true
                enabled: Sync.pendingCount + Sync.errorCount > 0
                Layout.fillWidth: true
                onClicked: Sync.retryAll()
            }
        }
    }
    Text {
        text: qsTr("Chaque essai est envoyé en JSON (HTTPS POST) avec son testId comme clé d'idempotence. "
                   + "Les essais restent enregistrés localement tant que le serveur n'a pas confirmé leur réception.")
        color: theme.textFaint
        font.pixelSize: 13
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }
}
