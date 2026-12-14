import QtQuick
import QtQuick.Layouts

// Panneau avec titre facultatif ; le contenu est empilé verticalement.
Rectangle {
    id: card
    property string title
    property string subtitle
    property int padding: 14
    default property alias content: body.data
    property alias spacing: body.spacing

    radius: theme.radius
    color: theme.panel
    border.color: theme.border
    implicitHeight: column.implicitHeight + 2 * padding
    implicitWidth: column.implicitWidth + 2 * padding

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: card.padding
        spacing: 10
        RowLayout {
            visible: card.title.length > 0
            Layout.fillWidth: true
            Text {
                text: card.title
                color: theme.textDim
                font.pixelSize: theme.fontTiny
                font.bold: true
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 1
            }
            Item { Layout.fillWidth: true }
            Text {
                visible: card.subtitle.length > 0
                text: card.subtitle
                color: theme.textFaint
                font.pixelSize: theme.fontTiny
            }
        }
        ColumnLayout {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10
        }
    }
}
