pragma ComponentBehavior: Bound

import QtQuick
import "."

// Deterministic checkerboard behind transparent regions (cell scaled to the viewport),
// so partial alpha reads as a blend against known colors instead of the dark void. Both
// tones are true neutral grays at the previous lightness levels; the old #22262e/#383e4a
// pair leaned blue and could tint color judgment.
Canvas {
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d");
        if (!ctx)
            return;
        const cell = Math.max(8, Math.min(16, Math.round(Math.max(width, height) / 56)));
        ctx.fillStyle = Theme.checkerboardDark;
        ctx.fillRect(0, 0, width, height);
        ctx.fillStyle = Theme.checkerboardLight;
        for (let y = 0; y < height; y += cell) {
            const offset = (y / cell) % 2 === 0 ? 0 : cell;
            for (let x = offset; x < width; x += cell * 2)
                ctx.fillRect(x, y, cell, cell);
        }
    }
}
