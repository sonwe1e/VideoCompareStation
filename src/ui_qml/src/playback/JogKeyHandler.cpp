#include "dvs/ui/JogKeyHandler.h"

#include <QEvent>

#include <algorithm>

namespace dvs::ui {

namespace {
// Numpad arrows arrive with KeypadModifier when NumLock is off; every other modifier makes the
// key a different shortcut (Shift+Left five frames, Ctrl+Left one second) that must pass through.
[[nodiscard]] bool isUnmodified(const Qt::KeyboardModifiers modifiers) noexcept {
    return modifiers == Qt::NoModifier || modifiers == Qt::KeypadModifier;
}
} // namespace

JogKeyHandler::JogKeyHandler(QObject* parent) : QObject(parent) {}

JogKeyHandler::~JogKeyHandler() {
    releaseHeldKeys();
    uninstallFilter();
}

QObject* JogKeyHandler::window() const noexcept {
    return window_;
}

void JogKeyHandler::setWindow(QObject* window) {
    if (window_ == window) {
        return;
    }
    releaseHeldKeys();
    uninstallFilter();
    window_ = window;
    if (window_ != nullptr) {
        window_->installEventFilter(this);
    }
    Q_EMIT windowChanged();
}

bool JogKeyHandler::enabled() const noexcept {
    return enabled_;
}

void JogKeyHandler::setEnabled(const bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    if (!enabled_) {
        releaseHeldKeys();
    }
    Q_EMIT enabledChanged();
}

bool JogKeyHandler::forwardEnabled() const noexcept {
    return forwardEnabled_;
}

void JogKeyHandler::setForwardEnabled(const bool enabled) {
    if (forwardEnabled_ == enabled) {
        return;
    }
    forwardEnabled_ = enabled;
    Q_EMIT forwardEnabledChanged();
}

bool JogKeyHandler::backwardEnabled() const noexcept {
    return backwardEnabled_;
}

void JogKeyHandler::setBackwardEnabled(const bool enabled) {
    if (backwardEnabled_ == enabled) {
        return;
    }
    backwardEnabled_ = enabled;
    Q_EMIT backwardEnabledChanged();
}

bool JogKeyHandler::playerPresetKeys() const noexcept {
    return playerPresetKeys_;
}

void JogKeyHandler::setPlayerPresetKeys(const bool enabled) {
    if (playerPresetKeys_ == enabled) {
        return;
    }
    playerPresetKeys_ = enabled;
    Q_EMIT playerPresetKeysChanged();
}

int JogKeyHandler::directionFor(const QKeyEvent& event) const noexcept {
    if (!isUnmodified(event.modifiers())) {
        return 0;
    }
    switch (event.key()) {
    case Qt::Key_A:
    case Qt::Key_Left:
        return -1;
    case Qt::Key_D:
    case Qt::Key_Right:
        return 1;
    case Qt::Key_Comma:
        return playerPresetKeys_ ? -1 : 0;
    case Qt::Key_Period:
        return playerPresetKeys_ ? 1 : 0;
    default:
        return 0;
    }
}

bool JogKeyHandler::eventFilter(QObject* watched, QEvent* event) {
    if (watched != window_) {
        return QObject::eventFilter(watched, event);
    }
    if (event->type() == QEvent::WindowDeactivate) {
        // OS focus loss (Alt+Tab, another application) must end a held jog even though no key
        // release will arrive while the window is inactive.
        releaseHeldKeys();
        return false;
    }
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) {
        return false;
    }
    const auto& keyEvent = *static_cast<QKeyEvent*>(event);
    // Qt's Windows plugin pairs presses and releases by virtual key. The logical key can
    // change with Shift, and two Left scan codes can share one virtual key and one release.
    // Synthetic events without native data use a separate range for their logical keys.
    const qint64 virtualKey = keyEvent.nativeVirtualKey();
    const qint64 key = virtualKey != 0 ? virtualKey : -static_cast<qint64>(keyEvent.key());
    if (keyEvent.isAutoRepeat()) {
        // Leave typing and navigation repeats with the control that received the initial press.
        return pressedDirections_.contains(key);
    }
    if (event->type() == QEvent::KeyRelease) {
        const int direction = pressedDirections_.take(key);
        if (direction == 0) {
            return false;
        }
        if (!anyKeyHeldFor(direction)) {
            Q_EMIT jogReleased(direction);
        }
        return true;
    }
    if (pressedDirections_.contains(key)) {
        return true;
    }
    const int direction = directionFor(keyEvent);
    if (!enabled_ || direction == 0 || !(direction > 0 ? forwardEnabled_ : backwardEnabled_)) {
        return false;
    }
    pressedDirections_.insert(key, direction);
    Q_EMIT jogPressed(direction);
    return true;
}

bool JogKeyHandler::anyKeyHeldFor(const int direction) const noexcept {
    return std::find(pressedDirections_.cbegin(), pressedDirections_.cend(), direction) !=
           pressedDirections_.cend();
}

void JogKeyHandler::releaseHeldKeys() {
    const bool heldBackward = anyKeyHeldFor(-1);
    const bool heldForward = anyKeyHeldFor(1);
    pressedDirections_.clear();
    if (heldBackward) {
        Q_EMIT jogReleased(-1);
    }
    if (heldForward) {
        Q_EMIT jogReleased(1);
    }
}

void JogKeyHandler::uninstallFilter() {
    if (window_ != nullptr) {
        window_->removeEventFilter(this);
    }
}

} // namespace dvs::ui
