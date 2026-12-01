pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the capsule that is the way back out of presentation mode. The
// shell mounts it at the window's top centre and owns the chrome state; the capsule owns its look,
// must actually paint a capsule around its text, and reports the tap instead of toggling anything.
Item {
    id: root

    width: 960
    height: 640

    Dvs.ChromeRestorePill {
        id: pill

        // Fixed origin, not anchors: an anchored capsule moves whenever the case changes state and
        // a synthetic click would then race the relayout.
        x: 200
        y: 40
        active: false
        primaryTextColor: "white"
    }

    TestCase {
        name: "ChromeRestorePill"
        when: windowShown

        function init() {
            pill.active = false;
            waitForRendering(pill);
        }

        function test_visibility_follows_the_chrome_state() {
            verify(!pill.visible, "the capsule must hide while the chrome is up");
            pill.active = true;
            waitForRendering(pill);
            verify(pill.visible, "the capsule must appear once the chrome is hidden");
        }

        // The background has to cover the text row. The 0-px regression this guards against left
        // the glass and border painting nothing while the text floated loose.
        function test_capsule_wraps_its_content() {
            pill.active = true;
            waitForRendering(pill);
            const text = findChild(pill, "chromeRestorePillText");

            verify(text !== null, "the capsule lost its label");
            verify(pill.width >= text.implicitWidth,
                "the capsule is narrower than its label: " + pill.width + " < " + text.implicitWidth);
            verify(pill.height > text.implicitHeight,
                "the capsule is no taller than its label: " + pill.height);
            verify(text.mapToItem(pill, 0, 0).x >= 0
                && text.mapToItem(pill, text.width, 0).x <= pill.width + 0.5,
                "the label sits outside the capsule");
        }

        // The wording is the affordance: it has to name H, the binding that got the user here.
        function test_label_names_the_restore_binding() {
            pill.active = true;
            waitForRendering(pill);
            const text = findChild(pill, "chromeRestorePillText");

            verify(text !== null);
            verify(text.text.indexOf("按 H") !== -1,
                "the capsule must name the H binding: " + text.text);
            compare(text.text.indexOf("Tab"), -1, "the capsule must not advertise a retired binding");
        }

        // A screen-reader user has no pointer and no chrome: the capsule must announce what it is
        // and say what it will do, from the same sentence the visible label uses.
        function test_capsule_announces_itself() {
            pill.active = true;
            waitForRendering(pill);
            compare(pill.Accessible.role, Accessible.Button);
            verify(pill.Accessible.name.length > 0, "the capsule announces nothing");
            compare(pill.Accessible.name, pill.labelText);
            verify(pill.Accessible.description.length > 0, "the capsule says nothing about its effect");
            const text = findChild(pill, "chromeRestorePillText");

            verify(text !== null);
            compare(text.text, pill.labelText, "the spoken and visible labels drifted apart");
        }

        // A tap is the mouse half of the H shortcut: the capsule reports it, the shell decides.
        function test_tap_requests_the_restore() {
            const spy = createTemporaryObject(spyComponent, root);

            pill.active = true;
            waitForRendering(pill);
            // Wait for the label-driven width before aiming: a click at the centre of a stale,
            // zero-width capsule lands nowhere and made this case fail once per DPI matrix.
            tryVerify(() => pill.width > 100 && pill.height > 20, 2000, "the capsule must lay out before the tap");
            mouseClick(pill);
            tryVerify(() => spy.count === 1, 3000, "a tap on the capsule must request the restore");
            compare(pill.active, true, "the capsule must not toggle the chrome state itself");
        }
    }

    Component {
        id: spyComponent

        SignalSpy {
            signalName: "restoreRequested"
            target: pill
        }
    }
}
