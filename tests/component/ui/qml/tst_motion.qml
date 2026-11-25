import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

/*
 * DS-04 / DS-07: the shared motion vocabulary. Pins the named curves (so a Behaviour
 * cannot silently fall back to Linear), the duration gate, and the reduced-motion switch
 * that collapses every duration routed through it.
 */
Item {
    width: 100
    height: 100

    Dvs.Motion {
        id: motion
    }

    TestCase {
        name: "Motion"
        when: windowShown

        function test_defaults_to_full_motion_when_the_platform_is_silent() {
            // The context property is absent in an isolated harness, which the typeof
            // guard maps to "animations on" - the designed default, never reduced.
            compare(motion.systemAnimations, true);
            compare(motion.reduced, false);
            compare(motion.duration(120), 120);
        }

        function test_curves_are_named_intents() {
            compare(motion.settle, Easing.OutCubic);
            compare(motion.emphasis, Easing.InOutCubic);
            compare(motion.overshoot, Easing.OutBack);
        }

        function test_duration_passes_through_by_default() {
            motion.reduced = false;
            compare(motion.duration(120), 120);
            compare(motion.duration(0), 0);
        }

        function test_reduced_motion_collapses_every_duration() {
            motion.reduced = true;
            compare(motion.duration(120), 0);
            compare(motion.duration(260), 0);
            motion.reduced = false;
        }
    }
}