import QtQuick

// Petites icônes vectorielles (aucune police ni image requise).
// kind : "test", "history", "settings", "refresh", "search", "wifi"
Canvas {
    id: icon
    property string kind
    property color color: theme.text
    implicitWidth: 28
    implicitHeight: 28
    onColorChanged: requestPaint()
    onKindChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const w = width, h = height, s = Math.min(w, h)
        ctx.strokeStyle = icon.color
        ctx.fillStyle = icon.color
        ctx.lineWidth = Math.max(2, s / 12)
        ctx.lineCap = "round"
        ctx.lineJoin = "round"
        const cx = w / 2, cy = h / 2
        switch (icon.kind) {
        case "test": {           // éclair dans un cercle
            ctx.beginPath(); ctx.arc(cx, cy, s * 0.44, 0, 2 * Math.PI); ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(cx + s * 0.06, cy - s * 0.30); ctx.lineTo(cx - s * 0.14, cy + s * 0.04)
            ctx.lineTo(cx + s * 0.02, cy + s * 0.04); ctx.lineTo(cx - s * 0.06, cy + s * 0.30)
            ctx.lineTo(cx + s * 0.16, cy - s * 0.06); ctx.lineTo(cx, cy - s * 0.06); ctx.closePath()
            ctx.fill()
            break
        }
        case "history": {        // horloge
            ctx.beginPath(); ctx.arc(cx, cy, s * 0.42, 0, 2 * Math.PI); ctx.stroke()
            ctx.beginPath(); ctx.moveTo(cx, cy - s * 0.24); ctx.lineTo(cx, cy); ctx.lineTo(cx + s * 0.18, cy + s * 0.1); ctx.stroke()
            break
        }
        case "settings": {       // engrenage
            const teeth = 8
            ctx.beginPath()
            for (let i = 0; i < teeth * 2; ++i) {
                const a = i * Math.PI / teeth
                const r = (i % 2 === 0) ? s * 0.46 : s * 0.34
                ctx.lineTo(cx + r * Math.cos(a), cy + r * Math.sin(a))
            }
            ctx.closePath(); ctx.fill()
            ctx.globalCompositeOperation = "destination-out"
            ctx.beginPath(); ctx.arc(cx, cy, s * 0.15, 0, 2 * Math.PI); ctx.fill()
            break
        }
        case "refresh": {
            ctx.beginPath(); ctx.arc(cx, cy, s * 0.34, -Math.PI * 0.2, Math.PI * 1.45); ctx.stroke()
            const ax = cx + s * 0.34 * Math.cos(-Math.PI * 0.2), ay = cy + s * 0.34 * Math.sin(-Math.PI * 0.2)
            ctx.beginPath(); ctx.moveTo(ax - s * 0.16, ay - s * 0.02); ctx.lineTo(ax + s * 0.02, ay + s * 0.04)
            ctx.lineTo(ax + s * 0.06, ay - s * 0.16); ctx.stroke()
            break
        }
        case "search": {
            ctx.beginPath(); ctx.arc(cx - s * 0.08, cy - s * 0.08, s * 0.26, 0, 2 * Math.PI); ctx.stroke()
            ctx.beginPath(); ctx.moveTo(cx + s * 0.12, cy + s * 0.12); ctx.lineTo(cx + s * 0.36, cy + s * 0.36); ctx.stroke()
            break
        }
        case "wifi": {
            for (let i = 1; i <= 3; ++i) {
                ctx.beginPath(); ctx.arc(cx, cy + s * 0.3, s * 0.14 * i, -Math.PI * 0.78, -Math.PI * 0.22); ctx.stroke()
            }
            ctx.beginPath(); ctx.arc(cx, cy + s * 0.3, s * 0.05, 0, 2 * Math.PI); ctx.fill()
            break
        }
        }
    }
}
