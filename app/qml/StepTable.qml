import QtQuick
import QtQuick.Layouts

// Résultats par étape : étape, verdict, valeurs finales, remarque.
ListView {
    id: list
    property var steps: []
    property string emptyText: qsTr("Aucun résultat")
    model: steps
    clip: true
    spacing: 6
    interactive: contentHeight > height

    function fmt(v, unit, digits) {
        return v === null || v === undefined ? "—" : Number(v).toFixed(digits) + " " + unit
    }

    delegate: Rectangle {
        required property var modelData
        width: list.width
        height: 42
        radius: 8
        color: theme.panelAlt
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 10
            Rectangle {
                Layout.preferredWidth: 64
                Layout.preferredHeight: 26
                radius: 6
                color: theme.verdictColor(modelData.verdict)
                Text {
                    anchors.centerIn: parent
                    text: modelData.verdict === "NONE" ? "—" : modelData.verdict
                    color: "white"
                    font.bold: true
                    font.pixelSize: 13
                }
            }
            Text {
                text: modelData.stepLabel + (modelData.type ? "  ·  " + modelData.type : "")
                color: theme.text
                font.pixelSize: theme.fontSmall
                font.bold: true
                Layout.preferredWidth: 120
            }
            Text {
                text: list.fmt(modelData.voltageV, "V", 0) + "    "
                      + (modelData.resistanceMOhm !== null && modelData.resistanceMOhm !== undefined
                         ? list.fmt(modelData.resistanceMOhm, "MΩ", 1) : list.fmt(modelData.currentMilliA, "mA", 3))
                color: theme.textDim
                font.pixelSize: theme.fontSmall
                Layout.preferredWidth: 150
            }
            Text {
                text: modelData.note
                color: theme.warn
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
    }
    Text {
        anchors.centerIn: parent
        visible: list.count === 0
        text: list.emptyText
        color: theme.textFaint
        font.pixelSize: theme.fontSmall
    }
}
