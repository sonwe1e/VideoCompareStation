import QtQuick

// The picture workspace's application-level keyboard chords. They used to sit inline in
// ImageWorkspace.qml and only touch that root's public surface, so the component takes the
// workspace as a pointer instead of duplicating its state.
//
// UX-15: this workspace's split line was drag-only, while the video surface has had
// Alt+arrows since E1. These mirror ReviewShortcuts one-for-one - 1 % steps, Shift for 5 %,
// axis-gated - so the same chord moves the same control in both workspaces.
//
// They are application Shortcuts, not extra branches in the workspace key handler: arrow
// keys never reach that handler because a focused child (canvas, list) consumes them for
// its own navigation, which is exactly why the video side uses Shortcuts too. `W` stays in
// the key handler - a bare letter there is what keeps text fields safe; an Alt chord has
// no such competition, and edit mode (the only place this workspace has text entry) turns
// these off wholesale.
Item {
    id: control

    // The workspace these chords drive. Untyped for the same reason ReviewShortcuts takes
    // `controller` as a var: its type is the file that instantiates this component, so
    // naming it here would make the two components type-cyclic. The property is not named
    // `control` because the workspace root's own id is `control`; a property of that name
    // would shadow the id in the instantiation binding.
    required property var workspace

    objectName: "imageWorkspaceShortcuts"
    visible: false

    readonly property bool wipeKeysActive: workspace.visible && !workspace.editModeActive && !workspace.anyEditDialogOpen && workspace.compareMode === 5 && workspace.hasPair
    readonly property bool wipeHorizontal: workspace.imageReview ? workspace.imageReview.wipeOrientation === 1 : false

    function nudgeWipe(delta) {
        if (!workspace.imageReview)
            return;
        const current = Number(workspace.imageReview.wipePosition);
        workspace.imageReview.wipePosition = Math.max(0, Math.min(1, current + delta));
    }

    // IMG-P2-b: the picture had a wheel and buttons but no keyboard zoom. Ctrl+= / Ctrl+-
    // step the same 15 % the wheel uses, anchored at the centre; Ctrl+0 restores fit, the same
    // verb as the reset button. All three stay off while an edit session owns the canvas, where
    // the Ctrl chords belong to the annotation tools.
    // The image workspace stays resident after its first activation (Main keeps it for instant
    // return), so visibility - not mere existence - decides which workspace owns the chords.
    // Without it the video workspace's Ctrl+0 and this one are both enabled and the reset lands
    // in a hidden view.
    Shortcut {
        sequences: ["Ctrl+=", "Ctrl++"]
        context: Qt.ApplicationShortcut
        enabled: control.workspace.visible && !!control.workspace.imageReview && !control.workspace.editModeActive
        onActivated: control.workspace.imageReview.zoomBy(1.15, 0.5, 0.5)
    }
    Shortcut {
        sequence: "Ctrl+-"
        context: Qt.ApplicationShortcut
        enabled: control.workspace.visible && !!control.workspace.imageReview && !control.workspace.editModeActive
        onActivated: control.workspace.imageReview.zoomBy(1 / 1.15, 0.5, 0.5)
    }
    Shortcut {
        sequence: "Ctrl+0"
        context: Qt.ApplicationShortcut
        enabled: control.workspace.visible && !!control.workspace.imageReview && !control.workspace.editModeActive
        onActivated: control.workspace.imageReview.resetView()
    }

    Shortcut {
        sequence: "Alt+Left"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && !control.wipeHorizontal
        onActivated: control.nudgeWipe(-0.01)
    }
    Shortcut {
        sequence: "Alt+Right"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && !control.wipeHorizontal
        onActivated: control.nudgeWipe(0.01)
    }
    Shortcut {
        sequence: "Shift+Alt+Left"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && !control.wipeHorizontal
        onActivated: control.nudgeWipe(-0.05)
    }
    Shortcut {
        sequence: "Shift+Alt+Right"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && !control.wipeHorizontal
        onActivated: control.nudgeWipe(0.05)
    }
    Shortcut {
        sequence: "Alt+Up"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && control.wipeHorizontal
        onActivated: control.nudgeWipe(-0.01)
    }
    Shortcut {
        sequence: "Alt+Down"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && control.wipeHorizontal
        onActivated: control.nudgeWipe(0.01)
    }
    Shortcut {
        sequence: "Shift+Alt+Up"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && control.wipeHorizontal
        onActivated: control.nudgeWipe(-0.05)
    }
    Shortcut {
        sequence: "Shift+Alt+Down"
        context: Qt.ApplicationShortcut
        enabled: control.wipeKeysActive && control.wipeHorizontal
        onActivated: control.nudgeWipe(0.05)
    }
}
