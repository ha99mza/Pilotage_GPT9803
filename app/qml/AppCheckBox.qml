import QtQuick
import QtQuick.Controls

// Case à cocher tactile (grande zone de toucher, texte sur plusieurs lignes).
CheckBox {
    id: box
    focusPolicy: Qt.NoFocus
    font.pixelSize: theme.fontSmall
    implicitHeight: Math.max(theme.touch, label.implicitHeight + 12)
    spacing: 14

    indicator: Rectangle {
        x: box.leftPadding
        anchors.verticalCenter: parent.verticalCenter
        width: 30; height: 30
        radius: 7
        color: box.checked ? theme.accent : theme.field
        border.color: box.checked ? theme.accent : theme.borderStrong
        border.width: 2
        Canvas {
            anchors.fill: parent
            visible: box.checked
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.strokeStyle = "white"
                ctx.lineWidth = 3.5
                ctx.lineCap = "round"
                ctx.beginPath()
                ctx.moveTo(7, 15); ctx.lineTo(13, 21); ctx.lineTo(23, 9)
                ctx.stroke()
            }
        }
    }
    contentItem: Text {
        id: label
        text: box.text
        font: box.font
        color: box.enabled ? theme.text : theme.textFaint
        leftPadding: box.indicator.width + box.spacing
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
    }
}
