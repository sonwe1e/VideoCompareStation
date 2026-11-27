import QtQuick
import QtTest
import "../../../../src/ui_qml/qml/VcsTheme.js" as Theme
import "../../../../src/ui_qml/qml/ThemeHighContrast.js" as Hc

/*
 * Guards one defect class only: a semantic colour that is byte-identical or near-identical to a
 * source-identity hue. The timeline rail is 4-11 px wide and the Alpha badge is a 7 px dot, so
 * "looks about the same as source B" is indistinguishable from "this is source B". Reverting any
 * single line in VcsTheme.js must fail exactly one case here - that is the discriminating evidence
 * for the A1 reallocation.
 */
Item {
    id: root

    width: 100
    height: 100

    // Two colours count as separated when their hues differ by at least this much, or when one of
    // them is near-neutral. Hue alone is the wrong test: #e2e8f0 computes to a hue close to the
    // accent blue but has almost no chroma, and it is plainly not a blue.
    readonly property real minimumHueSeparation: 30.0
    readonly property real neutralChroma: 0.15
    readonly property real minimumChromaDifference: 0.30

    function parseColor(text) {
        const hex = String(text).replace("#", "");
        const r = parseInt(hex.substring(0, 2), 16) / 255.0;
        const g = parseInt(hex.substring(2, 4), 16) / 255.0;
        const b = parseInt(hex.substring(4, 6), 16) / 255.0;
        const largest = Math.max(r, g, b);
        const smallest = Math.min(r, g, b);
        const delta = largest - smallest;
        let hue = 0.0;
        if (delta > 0.0) {
            if (largest === r) {
                hue = 60.0 * (((g - b) / delta + 6.0) % 6.0);
            } else if (largest === g) {
                hue = 60.0 * (((b - r) / delta + 2.0) % 6.0);
            } else {
                hue = 60.0 * (((r - g) / delta + 4.0) % 6.0);
            }
        }
        return { "hue": hue, "chroma": largest === 0.0 ? 0.0 : delta / largest };
    }

    function hueDistance(first, second) {
        const raw = Math.abs(first.hue - second.hue) % 360.0;
        return raw > 180.0 ? 360.0 - raw : raw;
    }

    // True when a user could tell the two apart: far apart in hue, or one of them near-neutral.
    function separated(firstText, secondText) {
        const first = parseColor(firstText);
        const second = parseColor(secondText);
        if (first.chroma < neutralChroma || second.chroma < neutralChroma)
            return true;
        if (Math.abs(first.chroma - second.chroma) >= minimumChromaDifference)
            return true;
        return hueDistance(first, second) >= minimumHueSeparation;
    }

    function report(label, firstText, secondText) {
        const first = parseColor(firstText);
        const second = parseColor(secondText);
        return label + ": " + firstText + " vs " + secondText
            + " hue=" + hueDistance(first, second).toFixed(1)
            + " chroma=" + first.chroma.toFixed(2) + "/" + second.chroma.toFixed(2);
    }

    TestCase {
        id: testCase

        name: "VcsTheme"
        when: windowShown

        // DS-03 (owner decision A): the Windows high-contrast theme is followed, not ignored. The
    // mapping is a pure table, so it is asserted directly: the first version of these cases
    // looped over helper functions that did not exist, which made them look green while blind.
    function test_flag_off_keeps_every_key_on_the_product_palette() {
        // The chain, not its halves: with high contrast off, even a mapped key must stay put.
        const keys = Hc.mappedKeys();
        verify(keys.length >= 10);
        for (let index = 0; index < keys.length; ++index) {
            const colour = Hc.resolvedColour(keys[index], false, "#000000", "#ffffff", "#123456");
            compare(String(colour), "#123456", keys[index] + " must keep the product colour when the flag is off");
        }
    }

    function test_flag_on_resolves_mapped_keys_and_keeps_the_rest() {
        compare(String(Hc.resolvedColour("panel", true, "#000000", "#ffffff", "#123456")), "#000000");
        compare(String(Hc.resolvedColour("primaryText", true, "#000000", "#ffffff", "#123456")), "#ffffff");
        compare(String(Hc.resolvedColour("accent", true, "#000000", "#ffffff", "#123456")), "#123456");
    }
    function test_high_contrast_flag_only_accepts_a_real_true() {
        // A missing context property reads as undefined in an isolated harness, and a wrong
        // answer here would repaint the whole product.
        compare(Hc.highContrastFromContext(undefined), false);
        compare(Hc.highContrastFromContext(null), false);
        compare(Hc.highContrastFromContext(false), false);
        compare(Hc.highContrastFromContext("true"), false, "a string is not a boolean");
        compare(Hc.highContrastFromContext(1), false, "a number is not a boolean");
        compare(Hc.highContrastFromContext(true), true);
    }
    function test_high_contrast_backgrounds_follow_the_system_window() {
        const keys = ["canvas", "window", "panel", "panelElevated", "control", "headerBackground",
            "menu", "raisedPanel", "disabledPanel", "raisedPanelHover", "controlHover",
            "controlPressed", "controlChecked"];
        for (let index = 0; index < keys.length; ++index) {
            const colour = Hc.colourFor(keys[index], "#000000", "#ffffff", "#123456");
            compare(String(colour), "#000000", keys[index] + " must follow the system window");
        }
    }

    function test_high_contrast_text_and_borders_follow_the_system_window_text() {
        const keys = ["primaryText", "secondaryText", "mutedText", "border", "focus", "borderHover",
            "controlBorder", "menuBorder", "disabledBorder"];
        for (let index = 0; index < keys.length; ++index) {
            const colour = Hc.colourFor(keys[index], "#000000", "#ffffff", "#123456");
            compare(String(colour), "#ffffff", keys[index] + " must follow the system window text");
        }
    }

    function test_unmapped_keys_keep_their_product_colour() {
        // Accent, success and the source identity hues carry meaning; a two colour contrast
        // palette would erase the distinction this product exists to show.
        const kept = Hc.colourFor("accent", "#000000", "#ffffff", "#123456");
        compare(String(kept), "#123456", "an unmapped key must keep the product colour");
        verify(!Hc.isMapped("accent"));
        verify(Hc.mappedKeys().length >= 22, "the table must map at least twenty-two keys");
    }
    function test_control_colours_are_valid_and_text_stays_readable() {
            const colours = [Theme.control, Theme.controlHover, Theme.controlPressed,
                Theme.controlChecked, Theme.controlBorder, Theme.accentFill,
                Theme.accentHover, Theme.accentPressed, Theme.mutedText];
            for (let i = 0; i < colours.length; ++i)
                verify(/^#([0-9a-f]{6}|[0-9a-f]{8})$/i.test(colours[i]), colours[i]);
            function luminance(hex) {
                const channels = [1, 3, 5].map(function(offset) {
                    const value = parseInt(hex.substring(offset, offset + 2), 16) / 255;
                    return value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
                });
                return channels[0] * 0.2126 + channels[1] * 0.7152 + channels[2] * 0.0722;
            }
            const pairs = [[Theme.inverseText, Theme.accentFill],
                [Theme.inverseText, Theme.accentHover], [Theme.inverseText, Theme.accentPressed],
                [Theme.mutedText, Theme.panel], [Theme.mutedText, Theme.menu],
                [Theme.mutedText, Theme.raisedPanel],
                [Theme.accentText, Theme.menu], [Theme.mutedText, Theme.window],
                // The sample-export GT card publishes its whole label in accentText on
                // accentPanel; an undefined or drifted token fails here instead of
                // silently falling back to an unreadable ground.
                [Theme.accentText, Theme.accentPanel]];
            for (let i = 0; i < pairs.length; ++i) {
                const a = luminance(pairs[i][0]);
                const b = luminance(pairs[i][1]);
                verify((Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05) >= 4.5, pairs[i].join(" on "));
            }
        }

        // On-footage overlay marks (crop overlay, crosshair) pin the literals ImageWorkspace.qml
        // used to inline, so extracting them into tokens stayed a zero-visual-change refactor.
        // Reverting any single line in VcsTheme.js fails exactly one compare here.
        function test_footage_overlay_marks_keep_their_pinned_values() {
            compare(Theme.probeHalo, "#99000000");
            compare(Theme.cropScrim, "#73000000");
            compare(Theme.cropBoxBorder, "#ffffff");
            compare(Theme.cropBoxHalo, "#66000000");
            compare(Theme.cropHandle, "#ffffff");
            compare(Theme.cropHandleHalo, "#80000000");
            compare(Theme.cropGridLine, "#40ffffff");
        }

        // The accent badge ground the sample-export GT card renders on, mirroring the
        // successPanel/successBorder pair. Pinned so the card cannot drift back to an
        // undefined token (which QML silently replaces with a white default fill).
        function test_accent_badge_grounds_keep_their_pinned_values() {
            compare(Theme.accentPanel, "#0f2c4a");
            compare(Theme.accentBorder, "#2a5f9e");
        }

        // UX-16: inactive controls are exempt from WCAG 1.4.3, and that exemption is only
        // honest while nothing a user must read is published in this colour. The floor here is
        // the legibility one the token's comment promises (>= 3.5:1 on the darkest menu
        // surface, >= 4.5:1 on the window), plus the separation that keeps a disabled row from
        // looking like the explanation text next to it - menu explanations moved to
        // `mutedText` precisely so this colour never has to carry them.
        function test_disabled_text_is_legible_but_stays_visibly_inactive() {
            function luminance(hex) {
                const channels = [1, 3, 5].map(function(offset) {
                    const value = parseInt(hex.substring(offset, offset + 2), 16) / 255;
                    return value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
                });
                return channels[0] * 0.2126 + channels[1] * 0.7152 + channels[2] * 0.0722;
            }
            function contrast(first, second) {
                const a = luminance(first);
                const b = luminance(second);
                return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
            }
            verify(contrast(Theme.disabledText, Theme.menu) >= 3.5,
                "disabledText on menu: " + contrast(Theme.disabledText, Theme.menu).toFixed(2));
            verify(contrast(Theme.disabledText, Theme.window) >= 4.5,
                "disabledText on window: " + contrast(Theme.disabledText, Theme.window).toFixed(2));
            // The darkest surface disabledText is published on is the disabled panel of the
            // toolbar combo; the DS-09 convergence measured 4.39:1 there, so the floor is
            // pinned on that surface too instead of only on menu/window.
            verify(contrast(Theme.disabledText, Theme.disabledPanel) >= 4.5,
                "disabledText on disabledPanel: "
                + contrast(Theme.disabledText, Theme.disabledPanel).toFixed(2));
            verify(contrast(Theme.mutedText, Theme.menu)
                    > contrast(Theme.disabledText, Theme.menu) + 1.0,
                "mutedText must stay clearly brighter than disabledText on the same surface");
        }

        function test_timeline_markers_avoid_every_source_identity_hue() {
            const kinds = ["duplicate", "extra", "anchor", "other"];
            for (let i = 0; i < kinds.length; ++i) {
                const marker = Theme.timelineMarkerColor(kinds[i]);
                for (let slot = 0; slot < 3; ++slot) {
                    const source = Theme.sourceColor(slot);
                    verify(root.separated(marker, source),
                        root.report("marker " + kinds[i] + " vs source slot " + slot, marker, source));
                }
            }
        }

        function test_information_is_not_a_source_identity_colour() {
            for (let slot = 0; slot < 3; ++slot) {
                const source = Theme.sourceColor(slot);
                verify(root.separated(Theme.information, source),
                    root.report("information vs source slot " + slot, Theme.information, source));
            }
        }

        function test_timeline_markers_are_mutually_distinguishable() {
            const kinds = ["duplicate", "extra", "anchor", "other"];
            for (let i = 0; i < kinds.length; ++i) {
                for (let j = i + 1; j < kinds.length; ++j) {
                    const first = Theme.timelineMarkerColor(kinds[i]);
                    const second = Theme.timelineMarkerColor(kinds[j]);
                    verify(root.separated(first, second),
                        root.report(kinds[i] + " vs " + kinds[j], first, second));
                }
            }
        }

        function test_missing_marker_keeps_the_reserved_failure_red() {
            compare(Theme.timelineMarkerColor("missing"), Theme.error);
        }

        // U02 design-system tokens. Each case pins a value the key controls actually consume
        // (see MainQmlContractTests.DesignTokensGovernKeyControlMetrics); changing a token
        // without re-checking those controls must fail here first.

        function test_typography_tokens_form_the_planned_ladder() {
            compare(Theme.fontMicro, 10);
            compare(Theme.fontSecondary, 12);
            compare(Theme.fontBody, 14);
            compare(Theme.fontGroupTitle, 16);
            compare(Theme.fontMono, 13);
            verify(Theme.fontMicro < Theme.fontSecondary);
            verify(Theme.fontSecondary < Theme.fontBody);
            verify(Theme.fontBody < Theme.fontGroupTitle);
        }

        // UX-17 convergence waves 1-2 (2026-10-22): the corpus's remaining font magnitudes
        // became named tokens so check-qml-token-literals.ps1 could drop its 15/17/20/24/28
        // ceilings and end with an empty font baseline. Each value equals the literal its
        // sites already rendered, so the migration is zero-visual-change by construction;
        // these compares (and the ladder order below) discriminate against any future
        // "rounding" of the ladder.
        function test_ux17_convergence_tokens_pin_their_original_literals() {
            compare(Theme.fontCompact, 13);
            compare(Theme.fontSubheading, 15);
            compare(Theme.fontStageTitle, 17);
            compare(Theme.fontOverlayTitle, 20);
            compare(Theme.fontDropOverlayTitle, 24);
            compare(Theme.fontLargeTitle, 28);
            verify(Theme.fontSecondary < Theme.fontCompact,
                "fontCompact sits between fontSecondary and fontBody");
            verify(Theme.fontCompact < Theme.fontBody);
            verify(Theme.fontBody < Theme.fontSubheading,
                "fontSubheading sits between fontBody and fontGroupTitle");
            verify(Theme.fontSubheading < Theme.fontGroupTitle);
            verify(Theme.fontGroupTitle < Theme.fontStageTitle);
            verify(Theme.fontStageTitle < Theme.fontOverlayTitle);
            verify(Theme.fontOverlayTitle < Theme.fontDropOverlayTitle);
            verify(Theme.fontDropOverlayTitle < Theme.fontLargeTitle);
        }

        function test_line_height_tokens_stay_compact() {
            compare(Theme.lineHeightCompact, 1.25);
            compare(Theme.lineHeightBody, 1.35);
            verify(Theme.lineHeightCompact < Theme.lineHeightBody);
        }

        // EX-06: the spacing ladder runs from the inside of a control outwards. One case pins
        // all four steps, so a component that reaches for "12" or "16" without the token (or a
        // token edited to a value off the 4 px grid) fails here before it reaches a screenshot.
        function test_spacing_tokens_form_the_planned_ladder() {
            compare(Theme.spaceMicro, 4);
            compare(Theme.spaceMain, 8);
            compare(Theme.spaceGroup, 12);
            compare(Theme.spaceSection, 16);
            verify(Theme.spaceMicro < Theme.spaceMain,
                "micro must stay inside main");
            verify(Theme.spaceMain < Theme.spaceGroup,
                "main (inside a control) must stay below group (between groups)");
            verify(Theme.spaceGroup < Theme.spaceSection,
                "group (between groups) must stay below section (card padding)");
        }

        function test_hit_area_and_play_button_tokens() {
            compare(Theme.hitAreaMinimum, 32);
            compare(Theme.playButtonHeight, 40);
            compare(Theme.playButtonHeightLarge, 44);
            verify(Theme.hitAreaMinimum >= 32);
            verify(Theme.playButtonHeight >= 40 && Theme.playButtonHeight <= 44);
            verify(Theme.playButtonHeightLarge >= 40 && Theme.playButtonHeightLarge <= 44);
        }

        function test_chrome_row_height_tokens() {
            compare(Theme.barRowHeight, 40);
            compare(Theme.barRowHeightMin, 36);
            compare(Theme.barRowHeightMax, 40);
            verify(Theme.barRowHeightMin <= Theme.barRowHeight);
            verify(Theme.barRowHeight <= Theme.barRowHeightMax);
            compare(Theme.controlStripMinHeight, 64);
            compare(Theme.controlStripMaxHeight, 80);
            verify(Theme.controlStripMinHeight < Theme.controlStripMaxHeight);
        }

        function test_panel_width_tokens_match_the_planned_bands() {
            compare(Theme.fileSidebarWidthDefault, 232);
            compare(Theme.fileSidebarWidthMin, 200);
            compare(Theme.fileSidebarWidthMax, 288);
            verify(Theme.fileSidebarWidthMin <= Theme.fileSidebarWidthDefault);
            verify(Theme.fileSidebarWidthDefault <= Theme.fileSidebarWidthMax);
            compare(Theme.inspectorWidthDefault, 288);
            compare(Theme.inspectorWidthMin, 260);
            compare(Theme.inspectorWidthMax, 320);
            verify(Theme.inspectorWidthMin <= Theme.inspectorWidthDefault);
            verify(Theme.inspectorWidthDefault <= Theme.inspectorWidthMax);
        }

        function test_resizable_region_tokens_stay_in_their_bands() {
            compare(Theme.localStripShareMin, 0.28);
            compare(Theme.localStripShareMax, 0.40);
            verify(Theme.localStripShareMin < Theme.localStripShareMax);
            compare(Theme.nearbyFramesHeightMin, 144);
            compare(Theme.nearbyFramesHeightMax, 184);
            verify(Theme.nearbyFramesHeightMin < Theme.nearbyFramesHeightMax);
        }

        function test_canvas_guard_token() {
            compare(Theme.canvasMinimumWidth, 600);
        }

        // Phase-4 tokens. fontCaption collects the 11 px dense-metadata size 78 call sites
        // already used; radiusMicro/radiusSubtle collect the 4/6 px corners; the two family
        // tokens are single names because QML's font value type exposes one `family` string
        // only - see the tradeoff case below.
        function test_caption_radius_and_family_tokens() {
            compare(Theme.fontCaption, 11);
            verify(Theme.fontMicro < Theme.fontCaption);
            verify(Theme.fontCaption < Theme.fontSecondary);
            compare(Theme.radiusMicro, 4);
            compare(Theme.radiusSubtle, 6);
            verify(Theme.radiusMicro < Theme.radiusSubtle);
            verify(Theme.radiusSubtle < Theme.radiusSmall);
            compare(Theme.fontFamilyUi, "Segoe UI Variable Text");
            compare(Theme.fontFamilyMono, "Cascadia Mono");
            // E: tabular-numeral feature token for numeric mixed text in the UI font. The
            // object shape (and only tnum) is the contract - the rendered effect depends on
            // the font carrying the feature, which this theme never promises.
            verify(Theme.fontFeaturesNumeric !== undefined);
            compare(Theme.fontFeaturesNumeric.tnum, 1);
            const featureProbe = Qt.createQmlObject(
                "import QtQuick\nText { font.features: { \"tnum\": 1 } }", root,
                "themeFontFeaturesProbe");
            verify(featureProbe.font.features !== undefined)
                << "this Qt build must accept font.features assignments";
            featureProbe.destroy();
        }

        // Font-stack tradeoff, recorded as data and comments rather than a version probe:
        // Qt 6.11's QML `font` value type has `family` (string) and no `families` list (the
        // shipped plugins.qmltypes list QQuickFontValueType's properties without it, and the
        // Qt documentation agrees), so a CSS-style fallback stack cannot be expressed in
        // QML and the tokens above are single family names. Missing glyphs are covered by
        // Qt's own font-merging fallback (contextFontMerging exists since 6.8); which
        // substitute font that picks is Qt's decision, not a promise of this theme. The
        // runtime Qt version is not asserted here - the qmltestrunner log header carries
        // it. What IS asserted is that each token binds to a real font group assignment.
        function test_font_family_tokens_bind_to_a_real_font() {
            const probe = Qt.createQmlObject(
                "import QtQuick\nText { font.family: \"Cascadia Mono\" }", root,
                "themeFontFamilyProbe");
            compare(probe.font.family, Theme.fontFamilyMono);
            const uiProbe = Qt.createQmlObject(
                "import QtQuick\nText { font.family: \"Segoe UI Variable Text\" }", root,
                "themeFontFamilyUiProbe");
            compare(uiProbe.font.family, Theme.fontFamilyUi);
            probe.destroy();
            uiProbe.destroy();
        }

    function test_contrast_ratio_of_black_on_white_is_the_maximum() {
        const ratio = Hc.contrastRatio("#000000", "#ffffff");
        verify(Math.abs(ratio - 21) < 0.01, "black on white must be 21:1, got " + ratio);
        verify(Math.abs(Hc.contrastRatio("#ffffff", "#000000") - ratio) < 0.0001, "the ratio must not depend on argument order");
    }

    function test_contrast_ratio_ignores_the_alpha_byte() {
        verify(Math.abs(Hc.contrastRatio("#ffffffff", "#ff000000") - 21) < 0.01, "alpha must not change the ratio");
        // The eight digit form is #aarrggbb, so red is #ffff0000 - the form I first wrote, #ff000000, is black.
        verify(Math.abs(Hc.contrastRatio("#ff0000", "#0000ff") - Hc.contrastRatio("#ffff0000", "#ff0000ff")) < 0.0001, "the six and eight digit forms must agree");
    }

    function test_a_legible_product_colour_survives_high_contrast() {
        compare(Hc.readableAgainst("#ffffff", "#000000", "#00ff00"), "#ffffff", "a legible colour must be returned untouched");
    }

    function test_an_illegible_product_colour_falls_back_to_the_system_text() {
        compare(Hc.readableAgainst("#ffffff", "#ffffff", "#000000"), "#000000", "white on white must fall back rather than disappear");
        compare(Hc.readableAgainst("#123456", "#101010", "#eeeeee"), "#eeeeee", "a dark hue on a dark surface must fall back");
    }

    // The owner chose option A: follow the system palette for surfaces and text. The semantic
    // colours are the exception the decision names, so they are guarded here rather than left to
    // memory - a later batch that mapped accentPanel would flatten the source identity colour the
    // product exists to show, and nothing else in the suite would notice.
    function test_semantic_colours_stay_out_of_the_contrast_table() {
        const keys = ["inverseText", "disabledText",
            "accent", "accentText", "accentFill", "accentHover", "accentPressed", "accentPanel", "accentBorder",
            "error", "errorPanel", "errorBorder", "errorText",
            "warning", "warningPanel", "warningBorder", "warningText",
            "success", "successFill", "successBorder", "successPanel",
            "sourceA", "sourceABackground", "sourceABorder",
            "sourceB", "sourceBBackground", "sourceBBorder",
            "sourceC", "sourceCBackground", "sourceCBorder", "sourceInk"];
        for (let index = 0; index < keys.length; ++index) {
            // A typo here would make the guard vacuous: the key must be a real palette entry.
            verify(typeof Theme[keys[index]] === "string", keys[index] + " must exist in the palette");
            verify(!Hc.isMapped(keys[index]), keys[index] + " must keep its product colour");
        }
    }

    // DS-03 keeps the accent hues on the product palette, but a full width accent fill still has
    // to be distinguishable from the window behind it, or the button reads as background.
    function test_an_accent_fill_stays_distinguishable_from_the_window() {
        // Each row is a real high contrast pair: the system supplies a window and a text colour
        // that are readable together, and the fallback must be that same text colour, because a
        // fixed fallback would be unreadable on half of these windows and the test would lie.
        const pairs = [["#ffffff", "#000000"], ["#000000", "#ffffff"],
                       ["#1a1a1a", "#ffffff"], ["#f0f0f0", "#000000"]];
        const accents = [Theme.accent, Theme.accentFill, Theme.accentHover, Theme.accentPressed];
        for (let w = 0; w < pairs.length; ++w) {
            for (let a = 0; a < accents.length; ++a) {
                const chosen = Hc.visibleAgainst(accents[a], pairs[w][0], pairs[w][1]);
                verify(Hc.contrastRatio(chosen, pairs[w][0]) >= 3.0,
                       accents[a] + " on " + pairs[w][0] + " must reach 3:1, got "
                       + Hc.contrastRatio(chosen, pairs[w][0]));
            }
        }
    }

    function test_an_illisible_accent_falls_back_to_the_system_text() {
        compare(Hc.visibleAgainst("#ffffff", "#fefefe", "#000000"), "#000000",
                "an accent indistinguishable from the window must fall back");
        compare(Hc.visibleAgainst("#0a84ff", "#000000", "#ffffff"), "#0a84ff",
                "an accent that already reads on the window must be kept");
    }

    // The product exists to show two sources side by side, so the identity hues must be tellable
    // apart, and the ink on each tinted chip must stay readable. Both are user visible facts,
    // not stylistic preferences.
    // The product exists to show two sources side by side, so the identity hues must be tellable
    // apart. Luminance contrast is the wrong ruler here - the three hues are deliberately similar
    // in brightness (measured: A against B reads 1.19:1) and differ by hue instead - so this
    // compares hue angles, the property a reader actually uses to tell an orange dot from a blue one.
    function test_source_identity_hues_are_tellable_apart() {
        // Hex to hue in degrees; alpha is dropped because the identity hues are opaque.
        function hueOf(hex) {
            const text = String(hex).replace("#", "");
            const digits = text.length === 8 ? text.substring(2) : text;
            const red = parseInt(digits.substring(0, 2), 16) / 255;
            const green = parseInt(digits.substring(2, 4), 16) / 255;
            const blue = parseInt(digits.substring(4, 6), 16) / 255;
            const high = Math.max(red, green, blue);
            const low = Math.min(red, green, blue);
            const delta = high - low;
            if (delta === 0)
                return 0;
            let hue = 0;
            if (high === red)
                hue = 60 * (((green - blue) / delta) % 6);
            else if (high === green)
                hue = 60 * ((blue - red) / delta + 2);
            else
                hue = 60 * ((red - green) / delta + 4);
            return hue < 0 ? hue + 360 : hue;
        }
        function hueGap(first, second) {
            const raw = Math.abs(hueOf(first) - hueOf(second));
            return raw > 180 ? 360 - raw : raw;
        }
        const hues = [["sourceA", Theme.sourceA], ["sourceB", Theme.sourceB], ["sourceC", Theme.sourceC]];
        for (let i = 0; i < hues.length; ++i) {
            for (let j = i + 1; j < hues.length; ++j) {
                const gap = hueGap(hues[i][1], hues[j][1]);
                verify(gap >= 30, hues[i][0] + " and " + hues[j][0] + " are " + gap.toFixed(1)
                       + " degrees apart in hue; a small badge needs at least 30");
            }
        }
    }
    }
}
