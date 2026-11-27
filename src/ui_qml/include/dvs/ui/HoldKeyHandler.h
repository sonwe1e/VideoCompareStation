#pragma once

#include <QObject>
#include <QTimer>

namespace dvs::ui {

// Window-level hold-key watcher for "press and hold to peek" semantics (D4). Installed as an
// event filter on the review window, it converts one configurable key into press/release
// pairs and consumes OS auto-repeat so repeats never re-trigger the hold. The video
// difference-mode backtick peek uses it: holding shows the reference original, releasing
// restores the difference view. While disabled it passes every key through untouched, so
// dialogs, text fields and menus keep their own keys; window deactivation releases the hold
// so focus loss never pins the raw view on screen.
//
// Opt-in repeat mode accelerates a held frame-step key. With `repeatEnabled` the handler
// keeps its one press per physical hold, then emits `repeatTick(repeatStepFrames)` once
// `repeatDelayMilliseconds` have passed and again every `repeatIntervalMilliseconds` until
// the hold ends. The tick carries the frame count so the step size has one source of truth
// here instead of being repeated in QML. The timers are owned by the handler and are stopped
// by `releaseHold()`, which every hold end funnels through (release, disable, window change,
// key change, window deactivation, destruction): a repeating timer can never outlive its
// hold. Off by default so the peek keeps its single press.
class HoldKeyHandler : public QObject {
    Q_OBJECT

    // The watched window. Changing it releases the hold and re-installs the filter.
    Q_PROPERTY(QObject* window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    // The Qt::Key code watched while enabled; 0 watches nothing.
    Q_PROPERTY(int holdKey READ holdKey WRITE setHoldKey NOTIFY holdKeyChanged)
    Q_PROPERTY(
        bool repeatEnabled READ repeatEnabled WRITE setRepeatEnabled NOTIFY repeatEnabledChanged)
    // Hold delay before the first accelerated tick; defaults to the product contract's 300 ms.
    Q_PROPERTY(int repeatDelayMilliseconds READ repeatDelayMilliseconds WRITE
                   setRepeatDelayMilliseconds NOTIFY repeatDelayMillisecondsChanged)
    // Distance between accelerated ticks; defaults to the product contract's 60 ms.
    Q_PROPERTY(int repeatIntervalMilliseconds READ repeatIntervalMilliseconds WRITE
                   setRepeatIntervalMilliseconds NOTIFY repeatIntervalMillisecondsChanged)
    // Canonical frames carried by each repeat tick; defaults to the contract's 5.
    Q_PROPERTY(int repeatStepFrames READ repeatStepFrames WRITE setRepeatStepFrames NOTIFY
                   repeatStepFramesChanged)

public:
    explicit HoldKeyHandler(QObject* parent = nullptr);
    ~HoldKeyHandler() override;

    HoldKeyHandler(const HoldKeyHandler&) = delete;
    HoldKeyHandler& operator=(const HoldKeyHandler&) = delete;

    [[nodiscard]] QObject* window() const noexcept;
    void setWindow(QObject* window);
    [[nodiscard]] bool enabled() const noexcept;
    void setEnabled(bool enabled);
    [[nodiscard]] int holdKey() const noexcept;
    void setHoldKey(int key);
    [[nodiscard]] bool repeatEnabled() const noexcept;
    void setRepeatEnabled(bool enabled);
    [[nodiscard]] int repeatDelayMilliseconds() const noexcept;
    void setRepeatDelayMilliseconds(int milliseconds);
    [[nodiscard]] int repeatIntervalMilliseconds() const noexcept;
    void setRepeatIntervalMilliseconds(int milliseconds);
    [[nodiscard]] int repeatStepFrames() const noexcept;
    void setRepeatStepFrames(int frames);

Q_SIGNALS:
    // Exactly one press per physical hold (auto-repeats are consumed silently); the release
    // also fires once, including the forced release from disable, window change, window
    // deactivation and destruction.
    void holdPressed();
    void holdReleased();
    // One accelerated step request while repeat mode is on: the first fires after the repeat
    // delay and the rest every repeat interval until the hold ends. Carries the configured
    // frame count so consumers never hardcode the step size.
    void repeatTick(int stepFrames);
    void windowChanged();
    void enabledChanged();
    void holdKeyChanged();
    void repeatEnabledChanged();
    void repeatDelayMillisecondsChanged();
    void repeatIntervalMillisecondsChanged();
    void repeatStepFramesChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void releaseHold();
    // Starts the delay timer for a fresh hold. No-op unless repeat mode is on and the delay and
    // interval are usable.
    void startRepeating();
    // Stops both repeat timers. Called from every hold end so no repeating timer survives it.
    void stopRepeating();
    // Timer callbacks: the delay timer emits the first tick and arms the interval timer; the
    // interval timer emits the following ticks. Both refuse to tick without a live hold.
    void onRepeatDelayElapsed();
    void onRepeatIntervalElapsed();
    void uninstallFilter();

    QObject* window_ = nullptr;
    bool enabled_ = false;
    int holdKey_ = 0;
    bool holding_ = false;
    bool repeatEnabled_ = false;
    int repeatDelayMilliseconds_ = 300;
    int repeatIntervalMilliseconds_ = 60;
    int repeatStepFrames_ = 5;
    QTimer repeatDelayTimer_;
    QTimer repeatIntervalTimer_;
};

} // namespace dvs::ui
