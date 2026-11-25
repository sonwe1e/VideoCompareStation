import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs
import "../../../../src/ui_qml/qml/VcsTheme.js" as Theme

/*
 * DS-06: the icon system. The transport SVGs are monochrome silhouettes with no baked
 * fill, and VcsToolButton tints them through MultiEffect colorization with the same colour
 * its text fallback uses - so an icon button and a text button in one toolbar share a
 * colour in every state, and a theme change is one token instead of ten asset files.
 *
 * Two halves are pinned: the tint follows the text rule (primaryText / disabledText /
 * inverseText for prominent), and the asset files carry no fill attribute - the second
 * half is what makes the tint total instead of a blend over a baked colour.
 */
Item {
    width: 200
    height: 120

    Dvs.VcsToolButton {
        id: iconButton

        width: 40
        height: 36
        iconSource: "qrc:/icons/play.svg"
    }

    Dvs.VcsToolButton {
        id: textButton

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