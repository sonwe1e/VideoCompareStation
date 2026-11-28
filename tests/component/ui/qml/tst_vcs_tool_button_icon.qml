import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs
import "../../../../src/ui_qml/qml/VcsTheme.js" as Theme

Rectangle {
    width: 200
    height: 120
    color: Theme.panel

    Dvs.VcsToolButton {
        id: iconButton

        width: 40
        height: 36
        iconExtent: 24
        // The standalone Qt test runner loads the same SVG from disk as the app's qrc alias.
        iconSource: "../../../../assets/icons/play.svg"
    }

    Dvs.VcsToolButton {
        id: textButton

        x: 60
        width: 40
        height: 36
        text: "T"
    }

    TestCase {
        name: "VcsToolButtonIconTint"
        when: windowShown

        function init() {
            iconButton.checked = false;
            iconButton.enabled = true;
            iconButton.prominent = false;
            textButton.checked = false;
            textButton.enabled = true;
            textButton.prominent = false;
        }

        function test_rendered_glyph_data() {
            return [
                { tag: "play", asset: "play", enabled: true, prominent: true, ink: 12, gap: 4 },
                { tag: "pause", asset: "pause", enabled: true, prominent: true, ink: 8, gap: 12 },
                { tag: "disabled previous", asset: "previous", enabled: false, prominent: false, ink: 16, gap: 4 }
            ];
        }

        function test_rendered_glyph(row) {
            iconButton.iconSource = Qt.resolvedUrl("../../../../assets/icons/" + row.asset + ".svg");
            iconButton.enabled = row.enabled;
            iconButton.prominent = row.prominent;
            // Sample both the solid glyph and a hole in the SVG's 24-unit viewBox.
            tryVerify(function () {
                const image = grabImage(iconButton);
                function pixelAt(x) {
                    return image.pixel(Math.floor((iconButton.width / 2 + x - 12) * image.width / iconButton.width), Math.floor(image.height / 2));
                }
                return Qt.colorEqual(pixelAt(row.ink), iconButton.iconTintColor)
                    && !Qt.colorEqual(pixelAt(row.gap), iconButton.iconTintColor);
            }, 1500, "Expected a tinted " + row.asset + " glyph with an unpainted gap");
        }

        // The idle tint is the colour the text fallback paints with, so a toolbar mixing
        // icon and text buttons reads as one system rather than two.
        function test_icon_tint_matches_the_text_colour() {
            compare(iconButton.iconTintColor.toString(), Theme.primaryText);
            compare(iconTintOfTextButton(), Theme.primaryText);
        }

        // Disabled must not fade the icon into the panel (the old 0.32 opacity left a
        // disabled icon near 2.5:1 while its label stayed at 5.4:1); it takes the same
        // disabled colour the text fallback takes.
        function test_disabled_icon_takes_the_disabled_text_colour() {
            iconButton.enabled = false;
            compare(iconButton.iconTintColor.toString(), Theme.disabledText);
            textButton.enabled = false;
            compare(iconTintOfTextButton(), Theme.disabledText);
        }

        // Prominent keeps the inverse colour in both modes, so the one filled action in a
        // group stays legible whether it is drawn as an icon or as a label.
        function test_prominent_icon_takes_the_inverse_text_colour() {
            iconButton.prominent = true;
            compare(iconButton.iconTintColor.toString(), Theme.inverseText);
            textButton.prominent = true;
            compare(iconTintOfTextButton(), Theme.inverseText);
        }

        // The text button's own colour rule, read back through its label, so the two
        // assertions above compare against what a user actually sees.
        function iconTintOfTextButton() {
            for (let index = 0; index < textButton.contentItem.children.length; ++index) {
                const child = textButton.contentItem.children[index];
                if (child.text === "T")
                    return child.color.toString();
            }
            return "";
        }
    }
}
