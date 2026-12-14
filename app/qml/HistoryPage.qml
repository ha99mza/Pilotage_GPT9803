import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

// Historique : recherche par objet à gauche, détail de l'essai à droite.
Item {
    id: page
    property bool pageActive: false
    property string selectedId: ""
    property var detail: ({})

    function refreshDetail() {
        detail = selectedId.length ? History.detail(selectedId) : ({})
    }
    onSelectedIdChanged: refreshDetail()
    onPageActiveChanged: if (pageActive) { History.search(searchField.text); refreshDetail() }
    Connections {
        target: History
        function onModelReset() { page.refreshDetail() }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 14

        // ===================================================== Liste
        ColumnLayout {
            Layout.preferredWidth: 340
            Layout.minimumWidth: 340
            Layout.maximumWidth: 340
            Layout.fillHeight: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                AppTextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: qsTr("ID de l'objet")
                    inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    onAccepted: History.search(text)
                }
                TouchButton {
                    iconKind: "search"
                    text: ""
                    implicitWidth: theme.touch + 8
                    Layout.preferredWidth: theme.touch + 8
                    onClicked: History.search(searchField.text)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: History.filter.length ? qsTr("%1 essai(s) pour « %2 »").arg(History.count).arg(History.filter)
                                                : qsTr("%1 essai(s) récents").arg(History.count)
                    color: theme.textDim
                    font.pixelSize: theme.fontTiny
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                Text {
                    visible: History.filter.length > 0
                    text: qsTr("Tout afficher")
                    color: theme.accent
                    font.pixelSize: theme.fontTiny
                    font.underline: true
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -10
                        onClicked: { searchField.text = ""; History.search("") }
                    }
                }
            }
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                model: History
                delegate: Rectangle {
                    required property string testId
                    required property string objectId
                    required property string startedAt
                    required property string verdict
                    required property string statusText
                    required property string syncState
                    required property string syncText
                    required property string program
                    readonly property bool selected: page.selectedId === testId
                    width: list.width
                    height: 76
                    radius: theme.radius
                    color: selected ? theme.tint(theme.accent, 0.18) : theme.panel
                    border.color: selected ? theme.accent : theme.border
                    border.width: selected ? 2 : 1
                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.selectedId = testId
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 56
                            Layout.fillHeight: true
                            radius: 8
                            color: theme.verdictColor(verdict)
                            Text {
                                anchors.centerIn: parent
                                text: verdict === "NONE" ? "—" : verdict
                                color: "white"; font.bold: true; font.pixelSize: 14
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: objectId
                                color: theme.text
                                font.pixelSize: theme.fontNormal
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text { text: startedAt + "  ·  " + program; color: theme.textDim; font.pixelSize: 12 }
                            RowLayout {
                                spacing: 6
                                Text { text: statusText; color: theme.textFaint; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                                Rectangle {
                                    Layout.preferredHeight: 18
                                    Layout.preferredWidth: syncLabel.implicitWidth + 12
                                    radius: 9
                                    color: theme.tint(theme.syncColor(syncState), 0.25)
                                    Text {
                                        id: syncLabel
                                        anchors.centerIn: parent
                                        text: syncText
                                        color: theme.syncColor(syncState) === theme.neutral ? theme.textDim : theme.syncColor(syncState)
                                        font.pixelSize: 11
                                        font.bold: true
                                    }
                                }
                            }
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    visible: list.count === 0
                    text: History.filter.length ? qsTr("Aucun essai pour cet objet.") : qsTr("Aucun essai enregistré.")
                    color: theme.textFaint
                    font.pixelSize: theme.fontSmall
                    wrapMode: Text.WordWrap
                }
            }
        }

        // ===================================================== Détail
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Rectangle {
                anchors.fill: parent
                visible: !page.detail.testId
                radius: theme.radius
                color: theme.panel
                border.color: theme.border
                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 10
                    Icon {
                        kind: "history"
                        color: theme.textFaint
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                    }
                    Text {
                        text: qsTr("Sélectionner un essai dans la liste")
                        color: theme.textDim
                        font.pixelSize: theme.fontNormal
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
            }

            ColumnLayout {
                visible: !!page.detail.testId
                anchors.fill: parent
                spacing: 12

                // En-tête du détail
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    radius: theme.radius
                    color: theme.panel
                    border.color: theme.border
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 14
                        Rectangle {
                            Layout.preferredWidth: 120
                            Layout.fillHeight: true
                            radius: 8
                            color: theme.verdictColor(page.detail.verdict)
                            Text {
                                anchors.centerIn: parent
                                width: parent.width - 8
                                horizontalAlignment: Text.AlignHCenter
                                text: theme.verdictLabel(page.detail.verdict)
                                color: "white"; font.bold: true
                                font.pixelSize: page.detail.verdict === "NONE" ? 14 : 28
                                wrapMode: Text.WordWrap
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: page.detail.objectId || ""
                                color: theme.text; font.pixelSize: theme.fontLarge; font.bold: true
                                elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Text {
                                text: (page.detail.statusText || "") + "  ·  " + (page.detail.mode || "") + " "
                                      + (page.detail.programId || "") + "  ·  " + (page.detail.connection === "RS232" ? "RS-232" : (page.detail.connection || ""))
                                color: theme.textDim; font.pixelSize: 13
                                elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Text {
                                text: (page.detail.startedAt || "") + "  →  " + (page.detail.finishedAt || "…")
                                color: theme.textFaint; font.pixelSize: 12
                            }
                        }
                        ColumnLayout {
                            spacing: 6
                            Layout.alignment: Qt.AlignVCenter
                            Rectangle {
                                Layout.alignment: Qt.AlignRight
                                Layout.preferredHeight: 26
                                Layout.preferredWidth: cloudLabel.implicitWidth + 20
                                radius: 13
                                color: theme.tint(theme.syncColor(page.detail.syncState), 0.25)
                                border.color: theme.syncColor(page.detail.syncState)
                                Text {
                                    id: cloudLabel
                                    anchors.centerIn: parent
                                    text: qsTr("Cloud : ") + (page.detail.syncText || "")
                                    color: theme.text
                                    font.pixelSize: 12
                                    font.bold: true
                                }
                            }
                            TouchButton {
                                visible: page.detail.syncState === "ERROR" || page.detail.syncState === "PENDING"
                                text: qsTr("Renvoyer")
                                iconKind: "refresh"
                                outlined: true
                                implicitHeight: 40
                                fontSize: 14
                                Layout.alignment: Qt.AlignRight
                                onClicked: Sync.retry(page.selectedId)
                            }
                        }
                    }
                }

                Rectangle {
                    readonly property string message: (page.detail.note || "")
                                                      + ((page.detail.syncError || "").length
                                                         ? ((page.detail.note || "").length ? "\n" : "") + qsTr("Dernière erreur d'envoi : ") + page.detail.syncError : "")
                    visible: message.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: noteText.implicitHeight + 16
                    radius: 8
                    color: theme.tint(theme.warn, 0.12)
                    border.color: theme.tint(theme.warn, 0.6)
                    Text {
                        id: noteText
                        anchors.fill: parent
                        anchors.margins: 8
                        text: parent.message
                        color: theme.text
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                }

                Card {
                    title: qsTr("Résultats par étape")
                    padding: 10
                    Layout.fillWidth: true
                    Layout.preferredHeight: 128
                    StepTable {
                        steps: page.detail.steps || []
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
                Card {
                    title: qsTr("Tension mesurée")
                    subtitle: qsTr("testId ") + (page.detail.testId || "").substring(0, 8) + "…"
                    padding: 10
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    VoltageChart {
                        points: page.detail.points || []
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }
        }
    }
}
