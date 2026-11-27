#include "dvs/ui/HoldKeyHandler.h"

#include <QEvent>
#include <QKeyEvent>

namespace dvs::ui {

HoldKeyHandler::HoldKeyHandler(QObject* parent) : QObject(parent) {
    repeatDelayTimer_.setSingleShot(true);
    // Precise timers keep the accelerated step cadence out of the coarse-timer bucket.
    repeatDelayTimer_.setTimerType(Qt::PreciseTimer);
    repeatIntervalTimer_.setTimerType(Qt::PreciseTimer);
    QObject::connect(
        &repeatDelayTimer_, &QTimer::timeout, this, &HoldKeyHandler::onRepeatDelayElapsed);
    QObject::connect(
        &repeatIntervalTimer_, &QTimer::timeout, this, &HoldKeyHandler::onRepeatIntervalElapsed);
}

HoldKeyHandler::~HoldKeyHandler() {
    releaseHold();
    uninstallFilter();
}

QObject* HoldKeyHandler::window() const noexcept {
    return window_;
}

void HoldKeyHandler::setWindow(QObject* window) {
    if (window_ == window) {
        return;
    }
    releaseHold();
    uninstallFilter();
    window_ = window;
    if (window_ != nullptr) {
        window_->installEventFilter(this);
    }
    Q_EMIT windowChanged();
}

bool HoldKeyHandler::enabled() const noexcept {
    return enabled_;
}

void HoldKeyHandler::setEnabled(const bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    if (!enabled_) {
        releaseHold();
    }
    Q_EMIT enabledChanged();
}

int HoldKeyHandler::holdKey() const noexcept {
    return holdKey_;
}

void HoldKeyHandler::setHoldKey(const int key) {
    if (holdKey_ == key) {
        return;
    }
    releaseHold();
    holdKey_ = key;
    Q_EMIT holdKeyChanged();
}

bool HoldKeyHandler::repeatEnabled() const noexcept {
    return repeatEnabled_;
}

void HoldKeyHandler::setRepeatEnabled(const bool enabled) {
    if (repeatEnabled_ == enabled) {
        return;
    }
    repeatEnabled_ = enabled;
    // Turning the mode off during a hold ends its repeats without ending the hold itself: the
    // press/release pair stays intact for consumers such as the difference peek.
    if (!repeatEnabled_) {
        stopRepeating();
    }
    Q_EMIT repeatEnabledChanged();
}

int HoldKeyHandler::repeatDelayMilliseconds() const noexcept {
    return repeatDelayMilliseconds_;
}

void HoldKeyHandler::setRepeatDelayMilliseconds(const int milliseconds) {
    const int clamped = milliseconds < 0 ? 0 : milliseconds;
    if (repeatDelayMilliseconds_ == clamped) {
        return;
    }
    repeatDelayMilliseconds_ = clamped;
    Q_EMIT repeatDelayMillisecondsChanged();
}

int HoldKeyHandler::repeatIntervalMilliseconds() const noexcept {
    return repeatIntervalMilliseconds_;
}

void HoldKeyHandler::setRepeatIntervalMilliseconds(const int milliseconds) {
    const int clamped = milliseconds < 0 ? 0 : milliseconds;
    if (repeatIntervalMilliseconds_ == clamped) {
        return;
    }
    repeatIntervalMilliseconds_ = clamped;
    Q_EMIT repeatIntervalMillisecondsChanged();
}

int HoldKeyHandler::repeatStepFrames() const noexcept {
    return repeatStepFrames_;
}

void HoldKeyHandler::setRepeatStepFrames(const int frames) {
    const int clamped = frames < 0 ? 0 : frames;
    if (repeatStepFrames_ == clamped) {
        return;
    }
    repeatStepFrames_ = clamped;
    Q_EMIT repeatStepFramesChanged();
}

void HoldKeyHandler::startRepeating() {
    // A zero interval would make QTimer spin, so repeat mode degrades to "no repeats"; the
    // press itself still happened. A zero delay is valid and ticks on the next event loop turn.
    if (!repeatEnabled_ || repeatIntervalMilliseconds_ <= 0) {
        return;
    }
    stopRepeating();
    repeatDelayTimer_.start(repeatDelayMilliseconds_);
}

void HoldKeyHandler::stopRepeating() {
    repeatDelayTimer_.stop();
    repeatIntervalTimer_.stop();
}

void HoldKeyHandler::onRepeatDelayElapsed() {
    if (!holding_ || !repeatEnabled_) {
        stopRepeating();
        return;
    }
    Q_EMIT repeatTick(repeatStepFrames_);
    if (holding_ && repeatEnabled_ && repeatIntervalMilliseconds_ > 0) {
        repeatIntervalTimer_.start(repeatIntervalMilliseconds_);
    }
}

void HoldKeyHandler::onRepeatIntervalElapsed() {
    if (!holding_ || !repeatEnabled_) {
        stopRepeating();
        return;
    }
    Q_EMIT repeatTick(repeatStepFrames_);
}

void HoldKeyHandler::releaseHold() {
    // Single funnel for every hold end - release, disable, window change, hold-key change,
    // window deactivation and destruction - so a repeat timer can never outlive its hold.
    stopRepeating();
    if (!holding_) {
        return;
    }
    holding_ = false;
    Q_EMIT holdReleased();
}

void HoldKeyHandler::uninstallFilter() {
    if (window_ != nullptr) {
        window_->removeEventFilter(this);
    }
}

bool HoldKeyHandler::eventFilter(QObject* watched, QEvent* event) {
    if (watched != window_) {
        return QObject::eventFilter(watched, event);
    }
    if (event->type() == QEvent::WindowDeactivate) {
        // OS focus loss must end the hold even though no key release arrives while the
        // window is inactive; the raw view must never stay pinned on screen.
        releaseHold();
        return false;
    }
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) {
        return QObject::eventFilter(watched, event);
    }
    auto* const keyEvent = static_cast<QKeyEvent*>(event);
    if (!enabled_ || holdKey_ == 0 || keyEvent->key() != holdKey_) {
        return QObject::eventFilter(watched, event);
    }
    // Auto-repeat pairs (press and release alike) never change the hold: only the first
    // physical press arms it and only the real release ends it. Repeats are consumed either
    // way so nothing downstream re-triggers on the OS repeat clock.
    if (keyEvent->isAutoRepeat()) {
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        // Only the unmodified key may START a hold; Shift+` (the lock) and any other
        // modified variant belongs to the Shortcuts and passes through untouched.
        if (!(keyEvent->modifiers() == Qt::NoModifier ||
              keyEvent->modifiers() == Qt::KeypadModifier)) {
            return QObject::eventFilter(watched, event);
        }
        if (!holding_) {
            holding_ = true;
            // Arm the delay before announcing the press so a consumer that disables the
            // handler from inside holdPressed() still stops the timers through releaseHold().
            startRepeating();
            Q_EMIT holdPressed();
        }
        return true;
    }
    // KeyRelease: the real release of an armed hold ends it regardless of which modifiers
    // were pressed in the meantime - gating the release by "unmodified" would leave the raw
    // view pinned when the user happened to hold Shift while letting go.
    if (holding_) {
        releaseHold();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

} // namespace dvs::ui
