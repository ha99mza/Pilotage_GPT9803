import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

// Réglages → Programme : le programme est sélectionné sur le testeur en V1 ;
// l'application en connaît la référence et les étapes attendues.
ScrollPage {
    id: root
    property string mode: Settings.programMode
    property string liveQuery: Settings.autoLiveQuery

    Card {
        title: qsTr("Programme sélectionné sur le GPT-9803")
        subtitle: qsTr("Source : configuration opérateur")
        Layout.fillWidth: true

        FormRow {
            label: qsTr("Mode")
            SegmentedControl {
                options: [{ value: "MANU", label: "MANU" }, { value: "AUTO", label: "AUTO" }]
                value: root.mode
                segmentWidth: 130
                onActivated: (v) => root.mode = v
            }
            Item { Layout.fillWidth: true }
        }
        FormRow {
            label: qsTr("Référence du programme")
            AppTextField {
                id: programField
                text: Settings.programId
                placeholderText: qsTr("ex. 003")
                Layout.preferredWidth: 180
                inputMethodHints: Qt.ImhNoPredictiveText
            }
            Item { Layout.fillWidth: true }
        }
        FormRow {
            label: qsTr("Étapes attendues")
            hint: root.mode === "AUTO" ? qsTr("numéros séparés par des virgules") : qsTr("sans objet en MANU")
            enabled: root.mode === "AUTO"
            AppTextField {
                id: stepsField
                text: Settings.expectedSteps
                placeholderText: qsTr("ex. 1,2")
                Layout.preferredWidth: 180
                inputMethodHints: Qt.ImhPreferNumbers
            }
            Item { Layout.fillWidth: true }
        }
        FormRow {
            label: qsTr("Relevé en AUTO")
            hint: qsTr("à choisir après validation sur banc")
            enabled: root.mode === "AUTO"
            SegmentedControl {
                options: [{ value: "STEP_SCAN", label: qsTr("MEAS<n>? étape suivie") }, { value: "MEAS", label: "MEAS?" }]
                value: root.liveQuery
                segmentWidth: 200
                onActivated: (v) => root.liveQuery = v
            }
            Item { Layout.fillWidth: true }
        }
    }

    Card {
        title: qsTr("Interprétation des mesures (validation sur banc)")
        Layout.fillWidth: true
        AppCheckBox {
            id: measuredBox
            checked: Settings.voltageFieldIsMeasured
            text: qsTr("La tension renvoyée pendant l'essai est une mesure (sinon : consigne)")
            Layout.fillWidth: true
        }
        AppCheckBox {
            id: identicalBox
            checked: Settings.acceptIdenticalResults
            text: qsTr("Le testeur efface ses résultats au démarrage : accepter un résultat identique à l'essai précédent")
            Layout.fillWidth: true
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 14
        TouchButton {
            text: qsTr("Enregistrer")
            tint: theme.ok
            enabled: !TestCtl.active
            Layout.preferredWidth: 220
            onClicked: {
                const ok = Settings.saveProgram(root.mode, programField.text, stepsField.text, root.liveQuery,
                                                measuredBox.checked, identicalBox.checked)
                saved.ok = ok
                saved.text = ok ? qsTr("Enregistré : ") + TestCtl.programSummary : Settings.lastError
            }
        }
        Text {
            id: saved
            property bool ok: true
            color: ok ? theme.ok : theme.bad
            font.pixelSize: theme.fontSmall
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: TestCtl.active ? qsTr("Modification impossible pendant un essai.") : ""
        }
    }
    Text {
        text: qsTr("Le programme (numéro et étapes) se sélectionne sur le GPT-9803 lui-même. "
                   + "Si le programme comporte un HOLD, le passage à l'étape suivante se fait sur le testeur.")
        color: theme.textFaint
        font.pixelSize: 13
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }
}
