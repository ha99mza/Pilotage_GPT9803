import QtQuick
import QtQuick.Layouts

// Choix exclusif entre quelques options : [{ value: "USB", label: "USB" }, ...]
Rectangle {
    id: seg
    property var options: []
    property string value
    property int segmentWidth: 140
    signal activated(string value)

    implicitHeight: theme.touch
    implicitWidth: row.implicitWidth + 8
    radius: theme.radius
    color: theme.field
    border.color: theme.borderStrong
    opacity: enabled ? 1 : 0.45

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 4
        spacing: 4
        Repeater {
            model: seg.options
            delegate: Rectangle {
                required property var modelData
                readonly property bool selected: seg.value === modelData.value
                Layout.fillHeight: true
                Layout.preferredWidth: seg.segmentWidth
                radius: theme.radius - 3
                color: selected ? theme.accent : mouse.pressed ? theme.panelAlt : "transparent"
                Text {
                    anchors.centerIn: parent
                    width: parent.width - 12
                    horizontalAlignment: Text.AlignHCenter
                    text: modelData.label
                    color: selected ? "white" : theme.textDim
                    font.pixelSize: theme.fontSmall + 1
                    font.bold: selected
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    onClicked: {
                        seg.value = modelData.value
                        seg.activated(modelData.value)
                    }
                }
            }
        }
    }
}
