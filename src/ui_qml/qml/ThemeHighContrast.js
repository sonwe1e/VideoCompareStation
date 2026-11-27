.pragma library

// DS-03 (owner decision A): the product follows the Windows high-contrast theme instead of
// ignoring it. The mapping lives here, in one pure table, for two reasons: Theme.qml stays a
// delegate (it cannot be imported by the QML test runner, because the singleton is reached
// through the resource module), and "which key takes which system colour" becomes an
// assertable fact rather than a binding buried in a component.
//
// Only the keys that carry text or separate surfaces are mapped. Accent, success, warning and
// the source-identity hues stay on the product palette on purpose: they encode meaning, and
// replacing them with the two-colour contrast palette would erase the distinction the product
// exists to show. A later batch extends this table, not Theme.qml.

// Batch 2 adds the remaining surfaces and dividers. Text colours that carry state rather than
// contrast - accent, success, warning, error, the source identity hues, inverse text and the
// disabled tones - stay on the product palette: they encode meaning, or they are deliberately
// dimmer, and flattening them into a two colour system would remove that.
var kBackgroundKeys = ["canvas", "window", "panel", "panelElevated", "control", "headerBackground",
    "menu", "raisedPanel", "disabledPanel", "raisedPanelHover", "controlHover", "controlPressed",
    "controlChecked"];
var kTextKeys = ["primaryText", "secondaryText", "mutedText", "border", "focus", "borderHover",
    "controlBorder", "menuBorder", "disabledBorder"];

function isMapped(key) {
    return kBackgroundKeys.indexOf(key) >= 0 || kTextKeys.indexOf(key) >= 0;
}

function mappedKeys() {
    return kBackgroundKeys.concat(kTextKeys);
}

// The system palette supplies two colours that are guaranteed to be readable together. A key
// that is not in the table keeps the product colour: `base` is the caller's own value, so an
// unmapped key cannot silently become black.
function colourFor(key, systemWindow, systemWindowText, base) {
    if (kBackgroundKeys.indexOf(key) >= 0)
        return systemWindow;
    if (kTextKeys.indexOf(key) >= 0)
        return systemWindowText;
    return base;
}
// The platform publishes SPI_GETHIGHCONTRAST as a plain bool. Anything that is not a real
// boolean means "the platform said nothing usable", and the product palette stays: a missing
// context property reads as undefined, and a stringified value must not be truthy. Failing
// safe matters more than being permissive here, because the wrong answer changes every colour
// on screen.
function highContrastFromContext(value) {
    return value === true;
}
// The one call Theme.qml makes for each mapped key. It lives here so the whole chain - flag,
// mapping, fallback - is covered by the suite rather than only its two halves: a binding that
// forgot the flag would keep every colour on the system palette even with high contrast off.
function resolvedColour(key, highContrast, systemWindow, systemWindowText, base) {
    if (highContrast !== true)
        return base;
    return colourFor(key, systemWindow, systemWindowText, base);
}
// A third of the palette exists to carry meaning: accent, success, warning, error and the source
// identity hues. Mapping them onto the two system colours would erase the distinction the product
// is for, so they keep the product colour. Two of them also sit on a mapped surface, though, and
// a product colour chosen for a dark window can vanish on a light one. `readableAgainst` is the
// answer for those: keep the meaning when the pair is legible, fall back to the system text
// colour when it is not. 4.5 is the WCAG AA body text threshold.
var kMinimumContrastRatio = 4.5;

function channelLuminance(value) {
    const channel = value / 255;
    return channel <= 0.03928 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4);
}

// Accepts "#rrggbb" and "#aarrggbb"; the alpha byte is ignored because a blended colour is a
// property of what it is drawn over, which this table cannot know.
function relativeLuminance(hex) {
    let text = String(hex).replace("#", "");
    if (text.length === 8)
        text = text.substring(2);
    if (text.length !== 6)
        return 0;
    const red = parseInt(text.substring(0, 2), 16);
    const green = parseInt(text.substring(2, 4), 16);
    const blue = parseInt(text.substring(4, 6), 16);
    if (isNaN(red) || isNaN(green) || isNaN(blue))
        return 0;
    return 0.2126 * channelLuminance(red) + 0.7152 * channelLuminance(green) + 0.0722 * channelLuminance(blue);
}

function contrastRatio(first, second) {
    const a = relativeLuminance(first);
    const b = relativeLuminance(second);
    const brighter = Math.max(a, b);
    const darker = Math.min(a, b);
    return (brighter + 0.05) / (darker + 0.05);
}

// `base` is the product colour, `surface` the mapped one it is drawn on. A colour that already
// clears the threshold is returned untouched, so the common case costs nothing and the meaning
// survives; otherwise the system text colour is guaranteed to read on the system window.
function readableAgainst(base, surface, systemWindowText) {
    if (contrastRatio(base, surface) >= kMinimumContrastRatio)
        return base;
    return systemWindowText;
}
// A large accent fill is neither text nor a surface: it carries meaning, so it keeps the product
// hue, but it must still be distinguishable from whatever window colour sits behind it. WCAG's
// non-text contrast threshold is 3:1, and below that a button reads as part of the background.
var kMinimumSurfaceContrastRatio = 3.0;

function visibleAgainst(base, surface, fallback) {
    if (contrastRatio(base, surface) >= kMinimumSurfaceContrastRatio)
        return base;
    return fallback;
}