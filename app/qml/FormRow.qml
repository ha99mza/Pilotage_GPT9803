import QtQuick
import QtQuick.Layouts

// Ligne de formulaire : libellé à largeur fixe + contrôles.
RowLayout {
    id: row
    property string label
    property string hint
    default property alias content: holder.data

    Layout.fillWidth: true
    spacing: theme.gap

    ColumnLayout {
        Layout.preferredWidth: theme.labelWidth
        Layout.maximumWidth: theme.labelWidth
        Layout.alignment: Qt.AlignVCenter
        spacing: 0
        Text {
            text: row.label
            color: theme.text
            font.pixelSize: theme.fontNormal - 1
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Text {
            visible: row.hint.length > 0
            text: row.hint
            color: theme.textFaint
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }
    RowLayout {
        id: holder
        Layout.fillWidth: true
        spacing: 10
    }
}
