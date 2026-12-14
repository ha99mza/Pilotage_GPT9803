import QtQuick

// Courbe des tensions mesurées. Un point sans tension mesurée (v = null)
// interrompt le tracé ; les relevés manquants sont marqués en rouge sous l'axe.
Item {
    id: chart
    property var points: []
    property string emptyText: qsTr("Aucun relevé")

    onPointsChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    function niceMax(v) {
        if (v <= 0) return 100
        const p = Math.pow(10, Math.floor(Math.log(v) / Math.LN10))
        const n = v / p
        const m = n <= 1 ? 1 : n <= 2 ? 2 : n <= 5 ? 5 : 10
        return m * p
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const W = width, H = height
            const left = 58, right = 10, top = 10, bottom = 30
            const pw = W - left - right, ph = H - top - bottom
            ctx.fillStyle = theme.panel
            ctx.fillRect(0, 0, W, H)
            const pts = chart.points || []
            let maxT = 1000, maxV = 0
            for (let i = 0; i < pts.length; ++i) {
                maxT = Math.max(maxT, pts[i].t)
                if (pts[i].v !== null && pts[i].v !== undefined) maxV = Math.max(maxV, pts[i].v)
            }
            maxV = chart.niceMax(maxV * 1.05)
            const tx = t => left + pw * t / maxT
            const vy = v => top + ph * (1 - v / maxV)

            // Grille et graduations
            ctx.strokeStyle = theme.border
            ctx.fillStyle = theme.textFaint
            ctx.font = "12px sans-serif"
            ctx.lineWidth = 1
            for (let g = 0; g <= 4; ++g) {
                const y = top + ph * g / 4
                ctx.beginPath(); ctx.moveTo(left, y); ctx.lineTo(left + pw, y); ctx.stroke()
                const val = maxV * (1 - g / 4)
                ctx.fillText(val >= 1000 ? (val / 1000).toFixed(2) + " kV" : val.toFixed(0) + " V", 4, y + 4)
            }
            const stepS = Math.max(1, Math.ceil(maxT / 1000 / 8))
            for (let s = 0; s * 1000 <= maxT; s += stepS) {
                const x = tx(s * 1000)
                ctx.fillText(s + " s", x - 8, H - 8)
            }

            if (pts.length === 0) {
                ctx.fillStyle = theme.textDim
                ctx.font = "15px sans-serif"
                ctx.textAlign = "center"
                ctx.fillText(chart.emptyText, left + pw / 2, top + ph / 2)
                return
            }

            // Tracé interrompu à chaque point sans tension mesurée
            ctx.strokeStyle = theme.accent
            ctx.lineWidth = 2.5
            let drawing = false
            ctx.beginPath()
            for (let i = 0; i < pts.length; ++i) {
                const p = pts[i]
                if (p.v === null || p.v === undefined) {
                    drawing = false
                    continue
                }
                const x = tx(p.t), y = vy(p.v)
                if (!drawing) { ctx.moveTo(x, y); drawing = true } else { ctx.lineTo(x, y) }
            }
            ctx.stroke()

            // Points isolés visibles
            ctx.fillStyle = theme.accent
            for (let i = 0; i < pts.length; ++i) {
                const p = pts[i]
                if (p.v === null || p.v === undefined) continue
                ctx.beginPath(); ctx.arc(tx(p.t), vy(p.v), 2.5, 0, 2 * Math.PI); ctx.fill()
            }

            // Relevés manquants
            ctx.fillStyle = theme.bad
            for (let i = 0; i < pts.length; ++i) {
                const q = pts[i].quality
                if (q === "TIMEOUT" || q === "SKIPPED" || q === "DISCONNECTED" || q === "INVALID" || q === "STALE")
                    ctx.fillRect(tx(pts[i].t) - 1.5, top + ph + 2, 3, 8)
            }
        }
    }
}
