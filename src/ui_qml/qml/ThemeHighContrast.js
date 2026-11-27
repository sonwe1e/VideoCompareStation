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

var kBackgroundKeys = ["canvas", "window", "panel", "panelElevated", "control"];
var kTextKeys = ["primaryText", "secondaryText", "mutedText", "border", "focus"];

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
