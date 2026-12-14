import QtQuick
import QtQuick.Controls

// Champ de saisie sombre, hauteur tactile.
TextField {
    id: field
    property bool valid: false      // cadre vert (ex. ID validé)
    property bool invalid: false    // cadre rouge

    implicitHeight: theme.touch
    font.pixelSize: theme.fontNormal
    color: theme.text
    placeholderTextColor: theme.textFaint
    selectionColor: theme.accent
    selectedTextColor: "white"
    leftPadding: 14
    rightPadding: 14
    opacity: enabled ? 1 : 0.45

    background: Rectangle {
        radius: theme.radius
        color: field.readOnly ? theme.panelAlt : theme.field
        border.width: field.activeFocus || field.valid || field.invalid ? 2 : 1
        border.color: field.invalid ? theme.bad
                      : field.valid ? theme.ok
                      : field.activeFocus ? theme.accent : theme.borderStrong
    }
}
