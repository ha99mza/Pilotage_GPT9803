import QtQuick

// Palette et dimensions communes, pensées pour un écran tactile 1024 × 600
// en atelier : fond sombre, contrastes forts, couleurs d'état réservées
// au sens (vert = bon, rouge = défaut / danger, orange = attention).
QtObject {
    // Fonds
    readonly property color bg: "#0e1217"
    readonly property color panel: "#171d24"
    readonly property color panelAlt: "#1f2731"
    readonly property color field: "#0b0f13"
    readonly property color border: "#2c3744"
    readonly property color borderStrong: "#3d4b5a"

    // Texte
    readonly property color text: "#eef2f6"
    readonly property color textDim: "#93a1b0"
    readonly property color textFaint: "#5f6d7b"

    // États
    readonly property color accent: "#2f8fd8"
    readonly property color ok: "#22a55a"
    readonly property color warn: "#e3a01b"
    readonly property color bad: "#d93b3b"
    readonly property color neutral: "#55636f"

    // Dimensions
    readonly property int touch: 56          // hauteur minimale d'une cible tactile
    readonly property int radius: 10
    readonly property int gap: 12
    readonly property int labelWidth: 190

    // Typographie
    readonly property int fontTiny: 13
    readonly property int fontSmall: 15
    readonly property int fontNormal: 18
    readonly property int fontLarge: 24
    readonly property int fontHuge: 44

    function verdictColor(v) {
        return v === "PASS" ? ok : v === "FAIL" ? bad : neutral
    }
    function verdictLabel(v) {
        return v === "PASS" ? "PASS" : v === "FAIL" ? "FAIL" : v === "NONE" ? qsTr("SANS VERDICT") : "—"
    }
    function syncColor(s) {
        return s === "SENT" ? ok : s === "ERROR" ? bad : s === "PENDING" ? warn : neutral
    }
    // Couleur de fond légère dérivée d'une couleur d'état.
    function tint(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a === undefined ? 0.16 : a)
    }
}
