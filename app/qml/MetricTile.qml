import QtQuick
import QtQuick.Layouts

// Valeur mesurée en grand, lisible à distance.
Rectangle {
    id: tile
    property string title
    property string value
    property string unit
    property string note
    property color noteColor: theme.textDim
    property bool dimmed: false

    implicitHeight: 96
    radius: theme.radius
    color: theme.panel
    border.color: theme.border

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 0
        Text {
            text: tile.title
            color: theme.textDim
            font.pixelSize: 12
            font.bold: true
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.8
        }
        RowLayout {
            spacing: 6
            Layout.fillWidth: true
            Text {
                text: tile.value
                color: tile.dimmed ? theme.textDim : theme.text
                font.pixelSize: 38
                font.bold: true
                // Réduit la taille plutôt que de déborder de la tuile
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 18
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
            }
            Text {
                visible: tile.unit.length > 0
                text: tile.unit
                color: theme.textDim
                font.pixelSize: theme.fontNormal
                Layout.alignment: Qt.AlignBaseline
            }
        }
        Text {
            text: tile.note
            color: tile.noteColor
            font.pixelSize: 12
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }
}
