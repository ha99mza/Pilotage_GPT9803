import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Contenu vertical qui défile au doigt s'il dépasse la hauteur disponible.
Flickable {
    id: flick
    default property alias content: column.data
    property alias spacing: column.spacing

    clip: true
    contentWidth: width
    contentHeight: column.implicitHeight
    boundsBehavior: Flickable.StopAtBounds
    interactive: contentHeight > height
    ScrollBar.vertical: ScrollBar { policy: flick.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff; width: 8 }

    ColumnLayout {
        id: column
        width: flick.width - (flick.interactive ? 14 : 0)
        spacing: 12
    }
}
