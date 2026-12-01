pragma Singleton

// Every colour, size and font is delegated to VcsTheme.js so the whole product keeps one source
// of truth. The indirection exists so a system high-contrast theme can later override the
// colour keys here, without editing the two thousand call sites.
//
// Deliberately untyped (var): R1 of DS-03 must change no pixels, and a wrong `int`/`real`
// annotation would silently round a value. The colour keys gain their `color` type when they
// gain their high-contrast branch.

import QtQml
import QtQuick

import "VcsTheme.js" as Base
import "ThemeHighContrast.js" as Hc

QtObject {
    // DS-03 (owner decision A): when Windows is in a high-contrast theme the colours below come
    // from the system instead of the product palette. This singleton deliberately reads no
    // context property: it has no context of its own, so the access is both unqualified for the
    // linter and unavailable in a harness. The window owns the platform values and hands them
    // over once (Main.qml, Component.onCompleted).
    property bool highContrast: false
    property string systemWindow: Base.canvas
    property string systemWindowText: Base.primaryText

    // One entry point for platform state, so the flag and the two colours cannot arrive in
    // different shapes. An empty string or a missing flag leaves the product palette in place;
    // the strict boolean decision stays in ThemeHighContrast.js where the suite can drive it.
    function applySystemAppearance(enabled, windowHex, windowTextHex) {
        highContrast = Hc.highContrastFromContext(enabled);
        if (typeof windowHex === "string" && windowHex.length > 0)
            systemWindow = windowHex;
        if (typeof windowTextHex === "string" && windowTextHex.length > 0)
            systemWindowText = windowTextHex;
    }

    readonly property color canvas: highContrast ? Hc.resolvedColour("canvas", highContrast, systemWindow, systemWindowText, Base.canvas) : Base.canvas
    readonly property color window: highContrast ? Hc.resolvedColour("window", highContrast, systemWindow, systemWindowText, Base.window) : Base.window
    readonly property color headerBackground: highContrast ? Hc.resolvedColour("headerBackground", highContrast, systemWindow, systemWindowText, Base.headerBackground) : Base.headerBackground
    readonly property color panel: highContrast ? Hc.resolvedColour("panel", highContrast, systemWindow, systemWindowText, Base.panel) : Base.panel
    readonly property color panelElevated: highContrast ? Hc.resolvedColour("panelElevated", highContrast, systemWindow, systemWindowText, Base.panelElevated) : Base.panelElevated
    readonly property color menu: highContrast ? Hc.resolvedColour("menu", highContrast, systemWindow, systemWindowText, Base.menu) : Base.menu
    readonly property color raisedPanel: highContrast ? Hc.resolvedColour("raisedPanel", highContrast, systemWindow, systemWindowText, Base.raisedPanel) : Base.raisedPanel
    readonly property color disabledPanel: highContrast ? Hc.resolvedColour("disabledPanel", highContrast, systemWindow, systemWindowText, Base.disabledPanel) : Base.disabledPanel
    readonly property color raisedPanelHover: highContrast ? Hc.resolvedColour("raisedPanelHover", highContrast, systemWindow, systemWindowText, Base.raisedPanelHover) : Base.raisedPanelHover
    readonly property color control: highContrast ? Hc.resolvedColour("control", highContrast, systemWindow, systemWindowText, Base.control) : Base.control
    readonly property color controlHover: highContrast ? Hc.resolvedColour("controlHover", highContrast, systemWindow, systemWindowText, Base.controlHover) : Base.controlHover
    readonly property color controlPressed: highContrast ? Hc.resolvedColour("controlPressed", highContrast, systemWindow, systemWindowText, Base.controlPressed) : Base.controlPressed
    readonly property color controlChecked: highContrast ? Hc.resolvedColour("controlChecked", highContrast, systemWindow, systemWindowText, Base.controlChecked) : Base.controlChecked
    readonly property color primaryText: highContrast ? Hc.resolvedColour("primaryText", highContrast, systemWindow, systemWindowText, Base.primaryText) : Base.primaryText
    readonly property color secondaryText: highContrast ? Hc.resolvedColour("secondaryText", highContrast, systemWindow, systemWindowText, Base.secondaryText) : Base.secondaryText
    readonly property color mutedText: highContrast ? Hc.resolvedColour("mutedText", highContrast, systemWindow, systemWindowText, Base.mutedText) : Base.mutedText
    readonly property color disabledText: highContrast ? Hc.readableAgainst(Base.disabledText, panel, systemWindowText) : Base.disabledText
    readonly property color inverseText: highContrast ? Hc.readableAgainst(Base.inverseText, accentFill, systemWindowText) : Base.inverseText
    readonly property color accent: highContrast ? Hc.visibleAgainst(Base.accent, systemWindow, systemWindowText) : Base.accent
    readonly property var accentText: Base.accentText
    readonly property color accentFill: highContrast ? Hc.visibleAgainst(Base.accentFill, systemWindow, systemWindowText) : Base.accentFill
    readonly property color accentHover: highContrast ? Hc.visibleAgainst(Base.accentHover, systemWindow, systemWindowText) : Base.accentHover
    readonly property color accentPressed: highContrast ? Hc.visibleAgainst(Base.accentPressed, systemWindow, systemWindowText) : Base.accentPressed
    readonly property var accentPanel: Base.accentPanel
    readonly property color accentBorder: highContrast ? Hc.visibleAgainst(Base.accentBorder, systemWindow, systemWindowText) : Base.accentBorder
    readonly property color focus: highContrast ? Hc.resolvedColour("focus", highContrast, systemWindow, systemWindowText, Base.focus) : Base.focus
    readonly property color border: highContrast ? Hc.resolvedColour("border", highContrast, systemWindow, systemWindowText, Base.border) : Base.border
    readonly property color borderHover: highContrast ? Hc.resolvedColour("borderHover", highContrast, systemWindow, systemWindowText, Base.borderHover) : Base.borderHover
    readonly property color controlBorder: highContrast ? Hc.resolvedColour("controlBorder", highContrast, systemWindow, systemWindowText, Base.controlBorder) : Base.controlBorder
    readonly property color menuBorder: highContrast ? Hc.resolvedColour("menuBorder", highContrast, systemWindow, systemWindowText, Base.menuBorder) : Base.menuBorder
    readonly property color disabledBorder: highContrast ? Hc.resolvedColour("disabledBorder", highContrast, systemWindow, systemWindowText, Base.disabledBorder) : Base.disabledBorder
    readonly property var error: Base.error
    readonly property var errorPanel: Base.errorPanel
    readonly property var errorBorder: Base.errorBorder
    readonly property var errorText: Base.errorText
    readonly property var warning: Base.warning
    readonly property var warningPanel: Base.warningPanel
    readonly property var warningBorder: Base.warningBorder
    readonly property var warningText: Base.warningText
    readonly property var success: Base.success
    readonly property var successFill: Base.successFill
    readonly property var successBorder: Base.successBorder
    readonly property var successPanel: Base.successPanel
    readonly property var information: Base.information
    readonly property var modalScrim: Base.modalScrim
    readonly property var oscPanel: Base.oscPanel
    readonly property var thumbnailPanel: Base.thumbnailPanel
    readonly property var thumbnailWell: Base.thumbnailWell
    readonly property var stageLabel: Base.stageLabel
    readonly property var stageLabelBorder: Base.stageLabelBorder
    readonly property var oscGlass: Base.oscGlass
    readonly property var oscBorder: Base.oscBorder
    readonly property var oscGlassHover: Base.oscGlassHover
    readonly property var dropScrim: Base.dropScrim
    readonly property var stageWell: Base.stageWell
    readonly property var stageDivider: Base.stageDivider
    readonly property var lineHalo: Base.lineHalo
    readonly property var selectionFill: Base.selectionFill
    readonly property var cropFill: Base.cropFill
    readonly property var cropBorder: Base.cropBorder
    readonly property var cropScrim: Base.cropScrim
    readonly property var cropBoxBorder: Base.cropBoxBorder
    readonly property var cropBoxHalo: Base.cropBoxHalo
    readonly property var cropHandle: Base.cropHandle
    readonly property var cropHandleHalo: Base.cropHandleHalo
    readonly property var cropGridLine: Base.cropGridLine
    readonly property var probe: Base.probe
    readonly property var probeLine: Base.probeLine
    readonly property var probeLineMuted: Base.probeLineMuted
    readonly property var probePip: Base.probePip
    readonly property var probeHalo: Base.probeHalo
    readonly property var brushCursorRing: Base.brushCursorRing
    readonly property var brushCursorRingHalo: Base.brushCursorRingHalo
    readonly property var timelineRail: Base.timelineRail
    readonly property var rangeBand: Base.rangeBand
    readonly property var markerDuplicate: Base.markerDuplicate
    readonly property var markerExtra: Base.markerExtra
    readonly property var markerAnchor: Base.markerAnchor
    readonly property var markerOther: Base.markerOther
    readonly property var keycap: Base.keycap
    readonly property var keycapBorder: Base.keycapBorder
    // Micro scale (below radiusMicro): small chrome whose radius tracks its own height.
    readonly property var radiusHairline: Base.radiusHairline
    readonly property var radiusNano: Base.radiusNano
    readonly property var radiusTag: Base.radiusTag
    readonly property var radiusCardSmall: Base.radiusCardSmall
    readonly property var radiusOverlay: Base.radiusOverlay
    readonly property var radiusMicro: Base.radiusMicro
    readonly property var radiusSubtle: Base.radiusSubtle
    readonly property var radiusSmall: Base.radiusSmall
    readonly property var radiusMedium: Base.radiusMedium
    readonly property var radiusLarge: Base.radiusLarge
    readonly property var radiusCard: Base.radiusCard
    readonly property var radiusPill: Base.radiusPill
    readonly property var animationFast: Base.animationFast
    readonly property var animationBase: Base.animationBase
    readonly property var animationSlow: Base.animationSlow
    readonly property var oscHideTimeout: Base.oscHideTimeout
    readonly property var immersiveHideTimeout: Base.immersiveHideTimeout
    readonly property var fontBody: Base.fontBody
    readonly property var fontSecondary: Base.fontSecondary
    readonly property var fontGroupTitle: Base.fontGroupTitle
    readonly property var fontMicro: Base.fontMicro
    readonly property var fontMono: Base.fontMono
    readonly property var fontCaption: Base.fontCaption
    readonly property var fontCompact: Base.fontCompact
    readonly property var fontSubheading: Base.fontSubheading
    readonly property var fontStageTitle: Base.fontStageTitle
    readonly property var fontOverlayTitle: Base.fontOverlayTitle
    readonly property var fontDropOverlayTitle: Base.fontDropOverlayTitle
    readonly property var fontLargeTitle: Base.fontLargeTitle
    readonly property var fontFamilyUi: Base.fontFamilyUi
    readonly property var fontFamilyMono: Base.fontFamilyMono
    readonly property var fontFeaturesNumeric: Base.fontFeaturesNumeric
    readonly property var lineHeightBody: Base.lineHeightBody
    readonly property var lineHeightCompact: Base.lineHeightCompact
    readonly property var toolTipDelay: Base.toolTipDelay
    readonly property var spaceNone: Base.spaceNone
    readonly property var spaceMicro: Base.spaceMicro
    readonly property var spaceMain: Base.spaceMain
    readonly property var spaceGroup: Base.spaceGroup
    readonly property var spaceSection: Base.spaceSection
    readonly property var hitAreaMinimum: Base.hitAreaMinimum
    readonly property var playButtonHeight: Base.playButtonHeight
    readonly property var playButtonHeightLarge: Base.playButtonHeightLarge
    readonly property var barRowHeight: Base.barRowHeight
    readonly property var barRowHeightMin: Base.barRowHeightMin
    readonly property var barRowHeightMax: Base.barRowHeightMax
    readonly property var controlStripMinHeight: Base.controlStripMinHeight
    readonly property var controlStripMaxHeight: Base.controlStripMaxHeight
    readonly property var fileSidebarWidthDefault: Base.fileSidebarWidthDefault
    readonly property var fileSidebarWidthMin: Base.fileSidebarWidthMin
    readonly property var fileSidebarWidthMax: Base.fileSidebarWidthMax
    readonly property var inspectorWidthDefault: Base.inspectorWidthDefault
    readonly property var inspectorWidthMin: Base.inspectorWidthMin
    readonly property var inspectorWidthMax: Base.inspectorWidthMax
    readonly property var localStripShareMin: Base.localStripShareMin
    readonly property var localStripShareMax: Base.localStripShareMax
    readonly property var nearbyFramesHeightMin: Base.nearbyFramesHeightMin
    readonly property var nearbyFramesHeightMax: Base.nearbyFramesHeightMax
    readonly property var canvasMinimumWidth: Base.canvasMinimumWidth
    readonly property var fluentHover: Base.fluentHover
    readonly property var fluentPressed: Base.fluentPressed
    readonly property var subtleBorder: Base.subtleBorder
    readonly property var sourceA: Base.sourceA
    readonly property var sourceABackground: Base.sourceABackground
    readonly property var sourceABorder: Base.sourceABorder
    readonly property var sourceB: Base.sourceB
    readonly property var sourceBBackground: Base.sourceBBackground
    readonly property var sourceBBorder: Base.sourceBBorder
    readonly property var sourceC: Base.sourceC
    readonly property var sourceCBackground: Base.sourceCBackground
    readonly property var sourceCBorder: Base.sourceCBorder
    readonly property var sourceInk: Base.sourceInk
    readonly property var annotationInk: Base.annotationInk
    readonly property var checkerboardDark: Base.checkerboardDark
    readonly property var checkerboardLight: Base.checkerboardLight
    readonly property var pixelGridLine: Base.pixelGridLine
    readonly property var menuOpenVeil: Base.menuOpenVeil
    readonly property var scrollbarHandle: Base.scrollbarHandle
    readonly property var scrollbarHandleHover: Base.scrollbarHandleHover
    readonly property var scrollbarHandlePressed: Base.scrollbarHandlePressed

    function sourceColor(slot) {
        return Base.sourceColor(slot);
    }
    function sourceBackground(slot) {
        return Base.sourceBackground(slot);
    }
    function sourceBorder(slot) {
        return Base.sourceBorder(slot);
    }
    function timelineMarkerColor(kind) {
        return Base.timelineMarkerColor(kind);
    }
    function timelineMarkerLabel(kind) {
        return Base.timelineMarkerLabel(kind);
    }
    function slotForLabel(label) {
        return Base.slotForLabel(label);
    }
}
