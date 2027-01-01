#pragma once

#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QTimer>
#include <QWindow>

// Keep the timer independent of scene changes, animations and incoming data.
// A Qt override also covers child controls with their own cursor shapes.
class IdleCursor final : public QObject {
public:
    explicit IdleCursor(QWindow *window, int delayMs = 5000) : window_(window) {
        timer_.setSingleShot(true);
        timer_.setInterval(delayMs);
        timer_.setTimerType(Qt::PreciseTimer);
        connect(&timer_, &QTimer::timeout, this, [this] {
            if (window_->isActive() && window_->isVisible() && !QGuiApplication::overrideCursor()) {
                QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
                hidden_ = true;
            }
        });
        qApp->installEventFilter(this);
        timer_.start();
    }
    ~IdleCursor() override { reveal(); }

protected:
    bool eventFilter(QObject *target, QEvent *event) override {
        if (target != window_) return false;
        switch (event->type()) {
        case QEvent::WindowDeactivate:
        case QEvent::Hide:
        case QEvent::Leave:
            timer_.stop();
            reveal();
            break;
        case QEvent::WindowActivate:
        case QEvent::Enter:
        case QEvent::MouseMove:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::Wheel:
        case QEvent::ShortcutOverride:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
            reveal();
            timer_.start();
            break;
        default:
            break;
        }
        return false;
    }

private:
    void reveal() {
        if (!hidden_) return;
        QGuiApplication::restoreOverrideCursor();
        hidden_ = false;
    }
    QWindow *window_;
    QTimer timer_;
    bool hidden_ = false;
};
