import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Gpt9803.Backend

// Écran Test : à gauche ce que fait l'opérateur, à droite ce que mesure le testeur.
Item {
    id: page
    property bool pageActive: true
    property string rejectMessage: ""

    function fmtElapsed(ms) {
        const s = Math.floor(ms / 1000)
        const m = Math.floor(s / 60)
        return (m < 10 ? "0" : "") + m + ":" + ((s % 60) < 10 ? "0" : "") + (s % 60)
    }
    function hasValue(v) { return v !== undefined && v !== null }

    // Le champ ID garde le focus pour recevoir le lecteur de codes-barres.
    function focusId() {
        if (pageActive && !TestCtl.objectIdLocked) idField.forceActiveFocus()
    }
    onPageActiveChanged: focusId()
    Component.onCompleted: focusId()

    Connections {
        target: TestCtl
        function onTestFinished() {
            idField.forceActiveFocus()
            idField.selectAll()   // le prochain scan remplace l'ID précédent
        }
        function onStartRejected(reason) { page.rejectMessage = reason }
        function onPhaseChanged() { if (TestCtl.active) page.rejectMessage = "" }
    }

    // État du bandeau d'information de gauche
    readonly property color bannerColor: TestCtl.testerStateUnknown ? theme.bad
                                         : TestCtl.phase === "HOLD" || TestCtl.stopRequested ? theme.warn
                                         : TestCtl.active ? theme.accent
                                         : page.rejectMessage.length ? theme.bad
                                         : TestCtl.canStart ? theme.ok : theme.neutral

    function guidance() {
        if (TestCtl.testerStateUnknown)
            return qsTr("Utiliser le bouton STOP physique du testeur. Ne pas toucher l'objet tant que l'état n'est pas confirmé.")
        switch (TestCtl.phase) {
        case "STARTING": case "VERIFYING": return qsTr("Démarrage en cours, attendre la confirmation du testeur.")
        case "RUNNING": return qsTr("Haute tension active. Ne pas toucher l'objet. ARRÊTER interrompt l'essai.")
        case "HOLD": return qsTr("Le testeur attend : appuyer sur TEST du GPT-9803 pour passer à l'étape suivante, ou ARRÊTER.")
        case "STOP_REQUESTED": return qsTr("Attendre la confirmation de l'arrêt par le testeur.")
        case "FINALIZING": return qsTr("Lecture des résultats sur le testeur…")
        }
        if (TestCtl.canStart) return qsTr("Vérifier le raccordement de l'objet, puis appuyer sur DÉMARRER.")
        return ""
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 14

        // ===================================================== Commande
        ColumnLayout {
            Layout.preferredWidth: 360
            Layout.minimumWidth: 360
            Layout.maximumWidth: 360
            Layout.fillHeight: true
            spacing: 12

            Card {
                title: qsTr("Objet à tester")
                subtitle: qsTr("Programme ") + TestCtl.programSummary
                Layout.fillWidth: true

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppTextField {
                        id: idField
                        objectName: "objectIdField"
                        Layout.fillWidth: true
                        implicitHeight: 64
                        font.pixelSize: text.length ? 26 : 17
                        font.bold: TestCtl.objectIdReady || TestCtl.objectIdLocked
                        readOnly: TestCtl.objectIdLocked
                        valid: TestCtl.objectIdReady
                        invalid: !TestCtl.objectIdReady && !TestCtl.objectIdLocked
                                 && TestCtl.objectIdMessage.length > 0 && TestCtl.phase !== "FINISHED"
                        placeholderText: qsTr("Scanner ou saisir l'ID")
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhPreferLatin
                        // Toute frappe annule la validation précédente.
                        onTextEdited: { TestCtl.editObjectId(text); page.rejectMessage = "" }
                        // Fin de scan (Entrée) : validation seulement, jamais de démarrage.
                        onAccepted: { if (TestCtl.submitObjectId(text)) selectAll() }
                        Keys.onTabPressed: (event) => { accepted(); event.accepted = true }
                        onActiveFocusChanged: if (!activeFocus) focusTimer.restart()
                    }
                    TouchButton {
                        text: qsTr("Valider")
                        enabled: !TestCtl.objectIdLocked && idField.text.length > 0
                        outlined: true
                        implicitHeight: 64
                        Layout.preferredWidth: 98
                        onClicked: {
                            if (TestCtl.submitObjectId(idField.text)) idField.selectAll()
                            idField.forceActiveFocus()
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        width: 10; height: 10; radius: 5
                        color: TestCtl.objectIdLocked ? theme.accent : TestCtl.objectIdReady ? theme.ok : theme.textFaint
                    }
                    Text {
                        text: TestCtl.objectIdMessage.length ? TestCtl.objectIdMessage
                                                             : qsTr("Le scan se termine par Entrée : l'ID est validé, l'essai ne démarre pas.")
                        color: TestCtl.objectIdReady ? theme.ok
                               : TestCtl.objectIdLocked ? theme.textDim
                               : TestCtl.objectIdMessage.length && TestCtl.phase !== "FINISHED" ? theme.bad : theme.textDim
                        font.pixelSize: theme.fontTiny
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
            Timer {
                id: focusTimer
                interval: 400
                onTriggered: if (page.pageActive && !Qt.inputMethod.visible) page.focusId()
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                TouchButton {
                    text: qsTr("DÉMARRER")
                    tint: theme.ok
                    fontSize: theme.fontLarge
                    enabled: TestCtl.canStart
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    onClicked: { page.rejectMessage = ""; TestCtl.startFromOperator() }
                }
                TouchButton {
                    text: TestCtl.stopRequested ? qsTr("ARRÊT\nDEMANDÉ") : qsTr("ARRÊTER")
                    tint: theme.bad
                    fontSize: theme.fontLarge
                    enabled: TestCtl.canStop
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92
                    onClicked: TestCtl.requestStop()
                }
            }

            // Bandeau : ce qui se passe et ce que l'opérateur doit faire
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: theme.radius
                color: theme.tint(page.bannerColor, 0.16)
                border.color: page.bannerColor
                border.width: 2
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8
                    Text {
                        text: TestCtl.phaseText
                        color: theme.text
                        font.pixelSize: theme.fontNormal + 1
                        font.bold: true
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: text.length > 0
                        text: page.rejectMessage.length ? page.rejectMessage
                              : TestCtl.testerStateUnknown && TestCtl.stopRequested ? qsTr("Arrêt demandé : il sera envoyé dès le retour de la liaison.")
                              : !TestCtl.active && !TestCtl.canStart ? TestCtl.startBlockReason : ""
                        color: page.rejectMessage.length ? theme.bad : theme.textDim
                        font.pixelSize: theme.fontSmall
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    // Consigne opérateur selon la phase
                    Text {
                        visible: text.length > 0
                        text: page.guidance()
                        color: theme.text
                        opacity: 0.85
                        font.pixelSize: theme.fontSmall
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                    }
                    Item { Layout.fillHeight: true }
                    Text {
                        text: qsTr("Programme : ") + TestCtl.programSummary
                        color: theme.textDim
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    TouchButton {
                        visible: TestCtl.canCloseUnknown
                        text: qsTr("STOP physique fait : clore l'essai")
                        tint: theme.text
                        outlined: true
                        fontSize: theme.fontSmall
                        Layout.fillWidth: true
                        onClicked: closeDialog.open()
                    }
                    Text {
                        text: qsTr("Liaison : ") + (TestCtl.commText.length ? TestCtl.commText : Tester.statusText)
                        color: theme.textFaint
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
            }
        }

        // ===================================================== Résultat et mesures
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            // Résultat
            Rectangle {
                id: hero
                readonly property bool finished: TestCtl.verdict.length > 0 && !TestCtl.active
                readonly property color stateColor: finished ? theme.verdictColor(TestCtl.verdict)
                                                    : TestCtl.active ? theme.accent : theme.neutral
                Layout.fillWidth: true
                Layout.preferredHeight: 100
                radius: theme.radius
                color: finished ? stateColor : theme.tint(stateColor, 0.14)
                border.color: stateColor
                border.width: finished ? 0 : 1
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 16
                    spacing: 18
                    Text {
                        text: hero.finished ? theme.verdictLabel(TestCtl.verdict)
                              : TestCtl.active ? qsTr("EN COURS") : qsTr("PRÊT")
                        color: hero.finished ? "white" : TestCtl.active ? theme.text : theme.textDim
                        font.pixelSize: hero.finished && TestCtl.verdict === "NONE" ? 30 : theme.fontHuge
                        font.bold: true
                        Layout.preferredWidth: 210
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 22
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Text {
                            text: hero.finished ? TestCtl.execStatusText
                                  : TestCtl.active ? qsTr("Objet ") + TestCtl.objectId
                                  : qsTr("Aucun essai en cours")
                            color: hero.finished ? "white" : theme.text
                            font.pixelSize: theme.fontNormal
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: hero.finished
                            text: qsTr("Objet %1 · envoi cloud : %2").arg(TestCtl.objectId.length ? TestCtl.objectId : "—").arg(TestCtl.syncText)
                            color: "white"
                            opacity: 0.9
                            font.pixelSize: theme.fontTiny
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: text.length > 0
                            text: hero.finished ? TestCtl.resultNote : ""
                            color: "white"
                            opacity: 0.85
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // Mesures en direct
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                MetricTile {
                    title: qsTr("Temps écoulé")
                    value: page.fmtElapsed(TestCtl.elapsedMs)
                    note: TestCtl.missingSamples > 0 ? qsTr("%1 relevé(s) manquant(s)").arg(TestCtl.missingSamples) : ""
                    noteColor: theme.warn
                    Layout.fillWidth: true
                    Layout.preferredWidth: 150
                }
                MetricTile {
                    readonly property bool stale: TestCtl.active && TestCtl.lastVoltageAgeMs > 1500
                    title: qsTr("Tension")
                    value: page.hasValue(TestCtl.lastVoltage) ? Number(TestCtl.lastVoltage).toFixed(0) : "—"
                    unit: "V"
                    dimmed: stale
                    note: TestCtl.lastVoltageKind + (stale ? qsTr(" · il y a %1 s").arg(Math.round(TestCtl.lastVoltageAgeMs / 1000)) : "")
                    noteColor: stale ? theme.warn : theme.textDim
                    Layout.fillWidth: true
                    Layout.preferredWidth: 180
                }
                MetricTile {
                    title: qsTr("Étape")
                    value: page.hasValue(TestCtl.currentStep) ? String(TestCtl.currentStep)
                           : TestCtl.programSummary.indexOf("MANU") === 0 ? "MANU" : "—"
                    note: TestCtl.phase === "HOLD" ? qsTr("HOLD") : ""
                    noteColor: theme.warn
                    Layout.fillWidth: true
                    Layout.preferredWidth: 150
                }
            }

            Card {
                title: qsTr("Résultats par étape")
                padding: 10
                Layout.fillWidth: true
                Layout.preferredHeight: 128
                StepTable {
                    steps: TestCtl.stepResults
                    emptyText: TestCtl.active ? qsTr("Résultats lus à la fin de l'essai") : qsTr("Aucun résultat")
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }

            Card {
                title: qsTr("Tension mesurée")
                subtitle: qsTr("rouge : relevé manquant")
                padding: 10
                Layout.fillWidth: true
                Layout.fillHeight: true
                VoltageChart {
                    points: TestCtl.livePoints
                    emptyText: qsTr("La courbe s'affiche pendant l'essai")
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }
        }
    }

    Dialog {
        id: closeDialog
        modal: true
        anchors.centerIn: parent
        width: 580
        title: qsTr("Clore l'essai ?")
        background: Rectangle { color: theme.panel; radius: theme.radius; border.color: theme.bad; border.width: 2 }
        header: Text {
            text: closeDialog.title
            color: theme.text
            font.pixelSize: theme.fontLarge
            font.bold: true
            padding: 20
        }
        contentItem: Text {
            wrapMode: Text.WordWrap
            color: theme.text
            font.pixelSize: theme.fontNormal
            text: qsTr("Confirmer que le bouton STOP du GPT-9803 a été actionné et que le testeur est à l'arrêt.\n\n"
                       + "L'essai sera enregistré comme interrompu, sans verdict.")
        }
        footer: RowLayout {
            spacing: 12
            Item { Layout.fillWidth: true }
            TouchButton { text: qsTr("Annuler"); outlined: true; tint: theme.textDim; onClicked: closeDialog.reject() }
            TouchButton { text: qsTr("Clore l'essai"); tint: theme.bad; onClicked: closeDialog.accept() }
            Item { Layout.preferredWidth: 8 }
        }
        onAccepted: TestCtl.closeUnknownTest()
    }
}
