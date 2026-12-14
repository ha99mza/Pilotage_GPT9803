import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    property int tab: 0

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 12

        SegmentedControl {
            options: [
                { value: "0", label: qsTr("Testeur") },
                { value: "1", label: qsTr("Programme") },
                { value: "2", label: qsTr("Cloud") },
                { value: "3", label: qsTr("Wi-Fi") }
            ]
            value: String(page.tab)
            segmentWidth: Math.floor((page.width - 28 - 8) / 4)
            onActivated: (v) => page.tab = Number(v)
        }
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: page.tab
            TesterSettings {}
            ProgramSettings {}
            CloudSettings {}
            WifiSettings { active: page.tab === 3 }
        }
    }
}
