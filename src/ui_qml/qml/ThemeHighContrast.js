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