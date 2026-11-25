// Shared motion vocabulary (DS-04 / DS-07). One home for the easing curves this product
// animates on and one switch that collapses every duration routed through it when the user
// asks for reduced motion. Instantiate it once per file (`Motion { id: motion }`) and read
// `motion.settle` / `motion.duration(Theme.animationFast)` from Behaviors.
//
// The curves are named by intent rather than by Qt type: `settle` is what anything that
// comes to rest uses (OutCubic - the deceleration macOS UI moves on, and the curve the
// eight deliberate `Easing.OutCubic` sites already picked), `emphasis` is what a state
// change that must be noticed uses (InOutCubic), `overshoot` is what a playful arrival
// uses (OutBack). VcsTheme.js's animationEasing / animationEasingSpring strings were dead
// tokens because a Behavior needs an Easing.Type, not a string; these ints are the same
// curves with the enum resolved once by the QML compiler.
//
// The timeline tracks deliberately keep Easing.OutQuad (a faster, flatter settle for
// frame-accurate scrubbing); that exception is documented at those sites.

import QtQml

QtObject {
    id: root

    // DS-07: when the platform or a future preference asks for reduced motion, every
    // duration routed through duration() collapses to 0 and the curve stops mattering.
    // The switch is the mechanism; wiring it to the Windows animation setting (or a
    // reduce-motion preference) is the remaining half of DS-07 and is tracked in the
    // backlog - nothing animates until that source exists, and one property is all it
    // takes to connect it.
    property bool reduced: false

    readonly property int settle: Easing.OutCubic
    readonly property int emphasis: Easing.InOutCubic
    readonly property int overshoot: Easing.OutBack

    function duration(base) {
        return root.reduced ? 0 : base;
    }
}
