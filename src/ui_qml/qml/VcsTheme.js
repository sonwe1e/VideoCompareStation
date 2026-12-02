.pragma library

// Static semantic tokens for CompareStation's Apple-flavoured dark theme. Keep state colours
// here so controls rendered by different Qt Quick Controls styles cannot silently drift apart.
//
// The palette follows macOS dark-mode conventions: neutral charcoal surfaces (no blue cast),
// translucent white hairlines instead of solid outlines, one system-blue accent, and text
// colours taken from the system hierarchy (primary / secondary / tertiary / quaternary).

// Surfaces, darkest to lightest. The review stage sits below the chrome so footage keeps the
// strongest contrast; every raised layer is one step lighter than the layer it sits on.
// Pure neutral charcoal, no blue or purple cast. The 2026-10-24 workspace redesign pinned the
// chrome roles to explicit swatches: #111111 canvas surround, #202020 window chrome, #252525
// tool panels - a one-step ladder so structure reads through lightness, not outlines.
var canvas = "#111111"
var window = "#202020"
// The DWM caption colour in DesktopApplication.cpp mirrors this value; change both together.
var headerBackground = "#202020"
var panel = "#252525"
var panelElevated = "#2c2c2e"
var menu = "#333333"
var raisedPanel = "#3a3a3c"
var disabledPanel = "#2a2a2c"
// Opaque row highlight for popup lists (combo boxes). The translucent control veils are for
// flat chrome sitting on known surfaces; a list row floats over the popup and must keep one
// solid fill so its label keeps its measured contrast.
var raisedPanelHover = "#48484a"

// Neutral control states. Resting fills are translucent white so the same control reads
// correctly on the window, a panel or a floating surface; hover and press only deepen the
// veil, and a checked control keeps a quiet opaque accent-tinted ground (never just a
// border) - the redesign's active mode ground, deliberately not the fill of a primary
// action so a selected mode cannot read as a submit button.
var control = "#1affffff"
var controlHover = "#29ffffff"
var controlPressed = "#3dffffff"
var controlChecked = "#293748"

var primaryText = "#ececec"
var secondaryText = "#d0d0d4"
var mutedText = "#b0b0b0"
// Inactive controls are exempt from WCAG 1.4.3, and the exemption is only honest while
// nothing a user must read is published in this colour. The old value (#6c6c70) measured
// 2.37:1 on `menu`, which made a greyed row unreadable rather than merely inactive - and the
// comparison menu used to publish its whole "why" through disabled rows. Raised to Apple's
// dark systemGray (#8e8e93: ~3.7:1 on `menu`, ~5.1:1 on `window`) so the state still reads
// as unavailable while the label remains legible. Explanations live in `mutedText`, never
// here; tst_vcs_theme pins both the floor and the separation from `mutedText`.
// DS-09 converged the toolbar combo onto this token and its disabled surface
// (`disabledPanel`, the darkest surface the colour is published on) measured 4.39:1 - just
// under the 4.5 gate. Lifted one step to #94949a (menu 4.19, window 5.40, disabledPanel
// 4.75) so every published surface clears the floor; the separation from `mutedText`
// stays 1.6, so "disabled" still reads as dimmer than "explanatory".
var disabledText = "#94949a"
var inverseText = "#ffffff"

// accent is for borders, indicators and focus; filled buttons use accentFill so white labels
// keep an AA contrast ratio, and accentText is the readable accent for text on dark panels.
// accentText is the redesign's active-information tone (#8bb9ff): softer than the focus ring,
// reserved for the current mode and selection so "active" stays distinct from "normal".
var accent = "#0a84ff"
var accentText = "#8bb9ff"
var accentFill = "#0964d4"
var accentHover = "#0b6bdc"
var accentPressed = "#0054b8"
// Badge ground and border for accent-coloured text (the sample-export GT frame card),
// mirroring the successPanel/successBorder pair: a dark accent-tinted ground keeps
// accentText at AA without a filled accent chip, and the border stays a quiet highlight
// that cannot be mistaken for the keyboard focus ring.
var accentPanel = "#0f2c4a"
var accentBorder = "#2a5f9e"
// Keyboard focus contract (one rule per kind of item, so rings cannot drift apart again -
// backlog U12). Control subclasses (buttons, combos, spin boxes) drive the ring from
// `visualFocus`: the 2 px `focus` ring shows for keyboard navigation only and a mouse click
// leaves no mark; ReviewActionButton and VcsToolButton pin this in tst_review_action_button.
// A custom Item that is not a Control has no `visualFocus` at all - binding it is silently
// never true, and qmllint does not flag the missing property on a self-referencing id (U10).
// Prefer turning such an item into a suitable Control so the rule above applies. A genuinely
// custom focus mechanism is not prescribed here: whatever drives it must be proven by real
// tests (Tab and Shift+Tab arrival from a neighbour, mouse-click entry, focus loss and
// return), and a bare `activeFocus` ring is not that mechanism - a mouse forceActiveFocus
// lights it too.
// Editable Controls with an internal editor (e.g. an editable SpinBox) forward focus to the
// contentItem; the Control itself then never reports activeFocus/visualFocus while the editor
// holds it (verified against Qt 6.11 QQuickAbstractSpinBox::handleFocusInEvent - Control is
// not a FocusScope). Such a ring must derive from `contentItem.activeFocus` plus the Control's
// `focusReason` naming a keyboard reason; ReviewOffsetSpinBox's keyboardFocusRing is the
// pattern and tst_review_offset_spin_box pins it.
var focus = "#64d2ff"

// Hairline separators and control outlines. Everything is a white veil so the line adapts to
// the surface underneath; only floating popups carry a slightly stronger edge.
var border = "#14ffffff"
var borderHover = "#2effffff"
var controlBorder = "#1affffff"
var menuBorder = "#22ffffff"
var disabledBorder = "#0fffffff"

// Red is reserved for real failures (a decode error, a failed save). Limits and unavailable
// states such as a missing frame or an inexact pairing use the warning family instead.
var error = "#ff453a"
var errorPanel = "#3b1719"
var errorBorder = "#ff453a"
var errorText = "#ff8f87"
var warning = "#ffd60a"
var warningPanel = "#332a10"
var warningBorder = "#b89b0e"
var warningText = "#ffe066"
var success = "#30d158"
var successFill = "#248a3d"
var successBorder = "#30d158"
// Badge ground for success-coloured text; successFill is too light for it to reach AA.
var successPanel = "#123f22"
// Neutral "this is extra information", not a state: the Alpha channel-view dot and the timeline
// zoom readout. It used to be #38bdf8, byte-identical to sourceA, so an image-workspace badge
// read as "source A". Green is the one saturated hue band still clear of all three sources.
// It shares a family with `success`, which is deliberate and constrained: the two never render
// in the same component (success grounds toasts, information dots a channel badge), and
// `ui.vcs_theme` pins the separation from every source identity colour.
var information = "#22c55e"

// These alpha-bearing colours are intentional semantic overlays, not popup backgrounds.
var modalScrim = "#a6000000"
var oscPanel = "#ed1f1f21"
var thumbnailPanel = "#f229292c"
var thumbnailWell = "#111111"

// Translucent overlays drawn on top of footage: they must stay legible over bright pixels.
var stageLabel = "#c71c1c1e"
var stageLabelBorder = "#2bffffff"
var oscGlass = "#eb1f1f21"
var oscBorder = "#2bffffff"
var oscGlassHover = "#f2262629"
// Drag-and-drop scrim. Heavier than modalScrim so the drop hint stays legible over bright
// footage; nothing behind it needs to be read while a file is being dragged.
var dropScrim = "#e00a0a0c"

// The stage itself: the well behind footage and the marks drawn on the picture. Their
// translucency lives in the colour, never in `opacity`, so child items cannot fade with them.
// The well matches the canvas surround (#111111): one quiet ground outside the material, with
// video-black still owned by the displayed frames, not by chrome.
var stageWell = "#111111"
// The pane outline around each source in a comparison. It used to be #bfd8e2f2 (75 % alpha),
// which measured luma 173-187 against the #111111 ground - the single brightest structural line
// in the window, brighter than any chrome text, and it traced the *picture* rather than a
// control. The picture has to own that contrast, so the outline is now a 30 % hairline (luma
// ~80): each pane still reads as bounded, and because the two panels each draw their own 1 px
// edge the seam between them stays the strongest line on the canvas. The still-image viewport
// already frames its picture at Theme.border (luma ~54), so the two workspaces now frame the
// canvas with one kind of line.
var stageDivider = "#4dd8e2f2"
var lineHalo = "#4d000000"
var selectionFill = "#220a84ff"
var cropFill = "#2214b8a6"
var cropBorder = "#5eead4"
// Marks drawn on top of user footage. Each token pins a literal the image crop overlay used to
// inline, so the marks can be retuned in one place without editing the workspace file. The halo
// tokens are the dark outline drawn behind a light mark (the same z:-1 backing pattern as
// lineHalo) so the mark stays readable over bright pixels.
var cropScrim = "#73000000"
var cropBoxBorder = "#ffffff"
var cropBoxHalo = "#66000000"
var cropHandle = "#ffffff"
var cropHandleHalo = "#80000000"
var cropGridLine = "#40ffffff"
// Pixel probe. Yellow stays clear of the accent-blue selection, the teal crop and every
// source hue; the pointer's own panel gets a faint white line so it never hides the cursor.
var probe = "#facc15"
var probeLine = "#d9facc15"
var probeLineMuted = "#55ffffff"
var probePip = "#ccffffff"
// Dark backing behind the crosshair hairlines: the z:-1 halo that keeps a 1 px line readable
// over bright pixels, shared by the hover and synced crosshairs.
var probeHalo = "#99000000"
// IMG-10 brush cursor. The ring the pointer carries while a drawing tool is armed: a
// dark halo under a white outline, the same pairing the crosshair hairlines use, so it
// reads over both a black and a white patch without a third colour joining the canvas.
var brushCursorRing = "#e6ffffff"
var brushCursorRingHalo = "#b3000000"

var timelineRail = "#2e2e31"
// In/out band: accentText at 30 % alpha, so the brackets drawn on top of it stay fully opaque.
var rangeBand = "#4d5aabff"
// Alignment markers. A missing frame is a real gap and uses error; the other kinds only need
// to be told apart from each other.
//
// These four deliberately sit outside the A/B/C source-identity hues (cyan, orange, purple).
// The extra-frame marker is pink to keep it clear of source C. The rail is 4-11 px wide, so a marker that
// merely *resembles* a source chip reads as "this is source B" instead of "this frame repeated":
// duplicate and information used to be byte-identical to sourceB and sourceA, and extra was
// too close to sourceC. Anchor and other are near-neutral, which separates them from every
// saturated hue by chroma rather than by hue. `ui.vcs_theme` asserts the separation.
var markerDuplicate = "#a3e635"
var markerExtra = "#f4a4ca"
var markerAnchor = "#e2e8f0"
var markerOther = "#a8a29e"
var keycap = "#2a2a2c"
var keycapBorder = "#454548"

// Shape and interaction tokens. Larger, more uniform radii follow Apple's continuous-corner
// language: small controls round at 8, cards float at 18. The micro and subtle steps collect
// the 4 and 6 px corners that chips, badges and inline wells already used.
// The micro scale below radiusMicro is what small chrome actually uses: radius tracks the element's
// height (a 6 px marker takes 2-3, a 24 px row takes 5, a stage overlay takes 7). Declaring it here
// keeps those values from being re-invented per file, and the names state the class, not the number.
var radiusHairline = 1
var radiusNano = 2
var radiusTag = 3
var radiusCardSmall = 5
var radiusOverlay = 7
var radiusMicro = 4
var radiusSubtle = 6
var radiusSmall = 8
var radiusMedium = 10
var radiusLarge = 12
var radiusCard = 18
var radiusPill = 999

// Animation tokens. macOS UI moves on ~160-220 ms OutCubic springs, not linear 80 ms fades.
var animationFast = 120
var animationBase = 180
var animationSlow = 260
// The easing curves live in Motion.qml as named ints the Easing enum can take; the two
// string tokens that used to sit here (animationEasing / animationEasingSpring) were dead
// because a Behavior needs an Easing.Type, not a string. Durations stay here, curves there.

// Behavioural hide timeouts, not animation durations: how long the transport OSC and the
// immersive HUD stay up after the last pointer activity before they fade. VP-04 moved these
// two literals next to the animation tokens so a feel adjustment has one home. The hover
// gate (pointerInsidePanel) still outranks both - a bar under the cursor never fades.
var oscHideTimeout = 1200
var immersiveHideTimeout = 2500

// Typography tokens (Qt logical pixels, never source pixels). Body copy is 14; 12 is the
// secondary size for muted captions, status readouts and diagnostics; 16 leads groups.
// fontMono sizes the compact monospaced numeric readouts (timecode, frame counters).
// fontMicro is decorative only - it must never carry a key action or a must-read conclusion;
// anything that states a result or invites a click uses fontSecondary or larger.
// fontCaption (11) collects the dense metadata size that 78 call sites already used - it is
// the smallest size that may carry a readable, but non-critical, label.
var fontBody = 14
var fontSecondary = 12
var fontGroupTitle = 16
var fontMicro = 10
var fontMono = 13
var fontCaption = 11
// UX-17 convergence waves 1-2 (2026-10-22). The six sizes below pin exact values that
// already rendered at these numbers in the corpus, so binding a site to its token
// changes nothing visually; tst_vcs_theme pins the values. Roles, each shared by the
// sites that converged onto it:
//   fontCompact (13)     dense primary text one step above secondary - file-list rows,
//                        text inputs, emphasized row values, card subheadings. It equals
//                        fontMono in this tuning by coincidence; they are separate
//                        decisions, so retuning one must never drag the other.
//   fontSubheading (15)  the DemiBold header row inside a dialog pane (clip export, file
//                        association, sample training); modal titles lead with
//                        fontGroupTitle, one step above.
//   fontStageTitle (17)  centered headings on the stage itself - the difference-
//                        unavailable overlay and the image empty state.
//   fontOverlayTitle (20) the title of the modal shortcut-help overlay.
//   fontDropOverlayTitle (24) the headline of the drag-and-drop scrim - the
//                        release-to-open instruction shown over the whole window.
//   fontLargeTitle (28)  the empty-review hero headline - the largest type in the product.
var fontCompact = 13
var fontSubheading = 15
var fontStageTitle = 17
var fontOverlayTitle = 20
var fontDropOverlayTitle = 24
var fontLargeTitle = 28

// Font families. QML's `font` value type exposes a single `family` string only (Qt 6.11 has
// no `font.families`; tst_vcs_theme records the probe), so a CSS-style fallback stack cannot
// be expressed. Characters the named family lacks are covered by Qt's own font-merging
// fallback (contextFontMerging exists since 6.8); which substitute font Qt picks is not
// promised here. Binding either token forces the family - text that should keep the platform
// default simply leaves font.family unset.
//
// fontFamilyUi is the one token QML never binds: a single-family binding is exactly what the
// token exists to avoid. Its consumer is the application font in DesktopApplication.cpp,
// which can carry the fallback list ("Segoe UI Variable Text" -> "Segoe UI" ->
// "Microsoft YaHei UI"). Change this name and that list together; every Text that does not
// name a family inherits the result.
var fontFamilyUi = "Segoe UI Variable Text"
var fontFamilyMono = "Cascadia Mono"

// Tabular numerals for numeric mixed text that ticks in place (zoom badges, metric readouts)
// while staying in the UI font with its Chinese fallback. The monospaced readouts keep
// Cascadia Mono - coordinates and tables need real column alignment, not just even digits.
// font.features ships since Qt 6.6; the rendered effect depends on the font actually
// carrying the feature, which is why binding sites must not promise a platform guarantee.
var fontFeaturesNumeric = { "tnum": 1 }

// Line heights for wrapped body and compact readout text.
var lineHeightBody = 1.35
var lineHeightCompact = 1.25

// Tooltip hover delay (ms). One home for the value that six sites carried as a literal
// (DS-10); the hover itself still decides whether a tooltip is offered at all.
var toolTipDelay = 500

// Spacing ladder, from the inside of a control outwards:
//   none    (0)  deliberately flush elements - segmented rows whose neighbours touch
//   micro   (4)  gap between the icons or key labels of one group
//   main    (8)  horizontal breathing room inside a control
//   group   (12) between groups - a 1 px divider may take this slot instead
//   section (16) block/card padding and the space between a card and its neighbours
// Deliberate, component-specific paddings outside this ladder stay literals in their
// components; every step above is a multiple of the micro step so nothing drifts to 5 or 7.
var spaceNone = 0
var spaceMicro = 4
var spaceMain = 8
var spaceGroup = 12
var spaceSection = 16

// Hit areas. Common interactive controls are at least 32x32 logical pixels so a 100% DPI
// pointer still lands on them; the main play/pause button sits in its own 40-44 band.
var hitAreaMinimum = 32
var playButtonHeight = 40
var playButtonHeightLarge = 44

// Chrome rows above the stage (source strip, compare action bar) share one height band.
var barRowHeight = 40
var barRowHeightMin = 36
var barRowHeightMax = 40

// The docked control strip (one main timeline plus the first-layer transport controls) has
// its own band; optional diagnostic rows that stack above the timeline are not part of it.
var controlStripMinHeight = 64
var controlStripMaxHeight = 80

// Panel widths. The left file sidebar defaults to 232 and resizes inside 200-288; the right
// inspector defaults to 288 and resizes inside 260-320. Defaults and clamps travel together
// so a resize can never push a panel over the canvas guard (canvasMinimumWidth below).
var fileSidebarWidthDefault = 232
var fileSidebarWidthMin = 200
var fileSidebarWidthMax = 288
var inspectorWidthDefault = 288
var inspectorWidthMin = 260
var inspectorWidthMax = 320

// The local-comparison strip claims a share of the workspace height inside this band.
var localStripShareMin = 0.28
var localStripShareMax = 0.40

// The nearby-frames area's expanded height band (collapsed is header-only).
var nearbyFramesHeightMin = 144
var nearbyFramesHeightMax = 184

// The stage keeps at least this many logical pixels of canvas after the actually expanded
// panels; below it the layout reflows (drawer instead of docked inspector) rather than
// squeezing text or controls.
var canvasMinimumWidth = 600

// Flat-control hover/press veils. One step stronger than `controlHover`/`controlPressed`
// would read as a fill; these stay a whisper so toolbars do not flicker.
var fluentHover = "#1fffffff"
var fluentPressed = "#33ffffff"
var subtleBorder = "#24ffffff"

// Source identity follows the application icon: A is system blue, B is system orange, C is
// system purple — macOS dark-mode system colors, desaturated enough to read as identity, not
// decoration. Use the helpers so chips, badges, labels and cards cannot assign different
// colours to one slot.
var sourceA = "#64d2ff"
var sourceABackground = "#0a2a3a"
var sourceABorder = "#0a84ff"

var sourceB = "#ff9f0a"
var sourceBBackground = "#3a2208"
var sourceBBorder = "#ff9f0a"

var sourceC = "#bf5af2"
var sourceCBackground = "#2a1540"
var sourceCBorder = "#bf5af2"

// Dark text for letters drawn on a filled source colour.
var sourceInk = "#0c0c0e"

// Annotation ink (DS-05): the brush palette as data, in menu order. The swatch menu and the
// default brush colour read this one list, so a colour exists in exactly one place instead of
// being written twice per menu row. macOS system colours, so the ink reads as marker ink
// rather than as UI chrome.
var annotationInk = ["#ff3b30", "#ffd60a", "#34c759", "#32ade6", "#ffffff", "#000000"]

// Transparency checkerboard (DS-05): the two greys the checkerboard paints behind an image
// with alpha. A token pair because the canvas painter and any future preview must agree.
var checkerboardDark = "#272727"
var checkerboardLight = "#404040"

// Pixel-grid overlay (DS-05): 54% black, drawn over the image at the inspector's request.
var pixelGridLine = "#88000000"

// Chrome veils (DS-05): alpha whites, so they read as a veil over whatever is beneath rather
// than as a fill of their own. menuOpenVeil sits behind the open menu-bar title (a position
// marker, not a selected action); the scrollbar handle has one value per pointer state.
var menuOpenVeil = "#2bffffff"
var scrollbarHandle = "#33ffffff"
var scrollbarHandleHover = "#47ffffff"
var scrollbarHandlePressed = "#59ffffff"

function sourceColor(slot) {
    return slot === 0 ? sourceA : (slot === 1 ? sourceB : sourceC);
}

function sourceBackground(slot) {
    return slot === 0 ? sourceABackground : (slot === 1 ? sourceBBackground : sourceCBackground);
}

function sourceBorder(slot) {
    return slot === 0 ? sourceABorder : (slot === 1 ? sourceBBorder : sourceCBorder);
}

function timelineMarkerColor(kind) {
    if (kind === "missing")
        return error;
    if (kind === "duplicate")
        return markerDuplicate;
    if (kind === "extra")
        return markerExtra;
    return kind === "anchor" ? markerAnchor : markerOther;
}

// The localized name of every alignment-marker kind `ReviewController` can mint, so the timeline
// tooltip, the OSC hover readout and the inspector legend cannot drift into different words for
// one kind. Pair it with `timelineMarkerColor` above, which owns the matching colour and the same
// neutral fallback. Plain literals, like the rest of this file: it is a `.pragma library` script,
// so `qsTr` is unavailable here and lupdate never sees these strings — the QML call sites keep
// their own `qsTr` context around them.
function timelineMarkerLabel(kind) {
    if (kind === "missing")
        return "缺失";
    if (kind === "duplicate")
        return "重复";
    if (kind === "extra")
        return "多余";
    if (kind === "anchor")
        return "锚点";
    if (kind === "low-confidence")
        return "低置信度";
    if (kind === "review-segment")
        return "待复核区间";
    if (kind === "rejected-segment")
        return "已拒绝区间";
    // A kind this file does not know yet is still an analysis marker, never a raw enum.
    return "分析标记";
}

// Maps a source label such as "A" or "源 B" to its slot; -1 when no letter is present.
function slotForLabel(label) {
    const match = /[ABC]/.exec(String(label || ""));
    return match ? match[0].charCodeAt(0) - 65 : -1;
}
