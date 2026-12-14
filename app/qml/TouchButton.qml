import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Bouton tactile. Ne prend jamais le focus clavier : la touche Entrée d'un
// lecteur de codes-barres ne peut donc pas déclencher un démarrage.
//  - tint     : couleur de l'action (bleu par défaut)
//  - flat     : bouton secondaire (contour seulement)
//  - iconKind : icône facultative (voir Icon.qml)
Button {
    id: control
    property color tint: theme.accent
    property bool outlined: false
    property int fontSize: theme.fontNormal
    property string iconKind
    property string subtext

    focusPolicy: Qt.NoFocus
    implicitHeight: theme.touch
    implicitWidth: Math.max(110, content.implicitWidth + 32)

    contentItem: Item {
        implicitWidth: content.implicitWidth
        implicitHeight: content.implicitHeight
        RowLayout {
            id: content
            anchors.centerIn: parent
            spacing: 10
            Icon {
                visible: control.iconKind.length > 0
                kind: control.iconKind
                color: label.color
                Layout.preferredWidth: control.fontSize + 6
                Layout.preferredHeight: control.fontSize + 6
            }
            ColumnLayout {
                spacing: 0
                Text {
                    id: label
                    text: control.text
                    color: !control.enabled ? theme.textFaint
                           : control.outlined ? control.tint : "white"
                    font.pixelSize: control.fontSize
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    Layout.alignment: Qt.AlignHCenter
                }
                Text {
                    visible: control.subtext.length > 0
                    text: control.subtext
                    color: label.color
                    opacity: 0.8
                    font.pixelSize: theme.fontTiny
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }
    }
    background: Rectangle {
        radius: theme.radius
        color: !control.enabled ? theme.panelAlt
               : control.outlined ? (control.down ? theme.tint(control.tint, 0.25) : "transparent")
               : control.down ? Qt.darker(control.tint, 1.35) : control.tint
        border.width: control.outlined || !control.enabled ? 2 : 0
        border.color: control.enabled ? control.tint : theme.border
    }
}
