import QtQuick
import QtQuick.Layouts

// Indicateur d'état compact : pastille colorée, titre et détail.
Rectangle {
    id: pill
    property string title
    property string detail
    property color stateColor: theme.neutral

    implicitHeight: 44
    radius: theme.radius
    color: theme.tint(pill.stateColor, 0.12)
    border.color: theme.tint(pill.stateColor, 0.55)

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 10
        Rectangle {
            width: 12; height: 12; radius: 6
            color: pill.stateColor
        }
        ColumnLayout {
            spacing: 0
            Layout.fillWidth: true
            Text {
                text: pill.title
                color: theme.textDim
                font.pixelSize: 11
                font.bold: true
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 0.8
            }
            Text {
                text: pill.detail
                color: theme.text
                font.pixelSize: 14
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
    }
}
