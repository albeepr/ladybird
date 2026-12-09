/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Vector.h>

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

class QLabel;
class QWidget;

namespace Ladybird {

// Lockedemus: everyday. While locked, every browser window is hidden and a small window asks for Touch ID.
class AppLock final : public QObject {
public:
    static AppLock& the();

    void install();
    void lock();
    bool is_locked() const { return m_locked; }

protected:
    virtual bool eventFilter(QObject*, QEvent*) override;

private:
    AppLock() = default;

    static bool is_enabled();
    static qint64 lock_after_milliseconds();

    void show_lock_window();
    void ask_for_touch_id();
    void unlock();

    bool m_locked { false };
    bool m_asking { false };
    QElapsedTimer m_in_background_since;
    Vector<QPointer<QWidget>> m_hidden_windows;
    QPointer<QWidget> m_lock_window;
    QPointer<QLabel> m_status;
};

}
