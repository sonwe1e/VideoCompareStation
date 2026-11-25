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

    // DS-07: the platform's animation setting (SPI_GETCLIENTAREAANIMATION, the "Show
    // animations in windows" checkbox), published by DesktopApplication as a plain bool.
    // The typeof guard is the repo's convention for a context property isolated harnesses
    // do not set: absent means "the platform said nothing", which is animations-on.
    readonly property bool systemAnimations: (typeof systemMotionEnabled !== "undefined") ? Boolean(systemMotionEnabled) : true

    // When the platform or a harness asks for reduced motion, every duration routed
    // through duration() collapses to 0 and the curve stops mattering. A harness that
    // assigns this property directly still wins: the assignment replaces the binding.
    property bool reduced: !systemAnimations

    readonly property int settle: Easing.OutCubic
    readonly property int emphasis: Easing.InOutCubic
    readonly property int overshoot: Easing.OutBack

    function duration(base) {
        return root.reduced ? 0 : base;
    }
}
