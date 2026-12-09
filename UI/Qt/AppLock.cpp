/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibWebView/PasswordVault.h>
#include <UI/Qt/AppLock.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/BrowserWindow.h>
#include <UI/Qt/PasswordStore.h>

#include <QApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace Ladybird {

AppLock& AppLock::the()
{
    // NB: Never destroyed, so it outlives every window that it hides.
    static auto* lock = new AppLock;
    return *lock;
}

bool AppLock::is_enabled()
{
    auto const& value = Application::settings().config_variable(WebView::ConfigVariableID::AppLock);
    return value.is_bool() && value.as_bool() && WebView::PasswordVault::is_supported();
}

qint64 AppLock::lock_after_milliseconds()
{
    auto minutes = Application::settings().config_variable(WebView::ConfigVariableID::AppLockMinutes).get_integer<i64>().value_or(15);
    return max<i64>(minutes, 1) * 60 * 1000;
}

void AppLock::install()
{
    qApp->installEventFilter(this);

    QObject::connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive) {
            if (!m_locked)
                m_in_background_since.start();
            return;
        }
        if (!m_locked && is_enabled() && m_in_background_since.isValid() && m_in_background_since.elapsed() >= lock_after_milliseconds())
            lock();
        m_in_background_since.invalidate();
        if (m_locked && m_lock_window) {
            m_lock_window->raise();
            m_lock_window->activateWindow();
        }
    });

    // Lockedemus opens locked.
    if (is_enabled())
        lock();
}

void AppLock::lock()
{
    if (m_locked) {
        if (m_lock_window) {
            m_lock_window->raise();
            m_lock_window->activateWindow();
        }
        return;
    }
    m_locked = true;
    PasswordStore::the().lock();

    for (auto* widget : QApplication::topLevelWidgets()) {
        if (qobject_cast<BrowserWindow*>(widget) && widget->isVisible()) {
            m_hidden_windows.append(widget);
            widget->hide();
        }
    }
    show_lock_window();
}

void AppLock::show_lock_window()
{
    auto* window = new QWidget(nullptr, Qt::Window);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(QStringLiteral("Lockedemus"));
    window->setFixedSize(380, 230);

    auto* layout = new QVBoxLayout(window);
    layout->setContentsMargins(28, 28, 28, 24);
    layout->setSpacing(12);

    auto* title = new QLabel(QStringLiteral("Lockedemus is locked"), window);
    auto title_font = title->font();
    title_font.setPointSize(title_font.pointSize() + 6);
    title_font.setBold(true);
    title->setFont(title_font);
    title->setAlignment(Qt::AlignCenter);

    m_status = new QLabel(QStringLiteral("Use Touch ID or your Mac password to open your windows."), window);
    m_status->setWordWrap(true);
    m_status->setAlignment(Qt::AlignCenter);

    auto* button = new QPushButton(QStringLiteral("Unlock with Touch ID"), window);
    button->setDefault(true);
    QObject::connect(button, &QPushButton::clicked, this, [this] { ask_for_touch_id(); });

    layout->addStretch();
    layout->addWidget(title);
    layout->addWidget(m_status);
    layout->addSpacing(8);
    layout->addWidget(button, 0, Qt::AlignCenter);
    layout->addStretch();

    m_lock_window = window;
    window->show();
    window->raise();
    window->activateWindow();

    QTimer::singleShot(400, this, [this] { ask_for_touch_id(); });
}

void AppLock::ask_for_touch_id()
{
    if (!m_locked || m_asking)
        return;
    m_asking = true;
    WebView::PasswordVault::verify_user("unlock Lockedemus"sv, [this](bool verified) {
        m_asking = false;
        if (verified) {
            unlock();
            return;
        }
        if (m_status)
            m_status->setText(QStringLiteral("Not unlocked. Click the button to try again."));
    });
}

void AppLock::unlock()
{
    m_locked = false;
    m_in_background_since.invalidate();
    for (auto& window : m_hidden_windows) {
        if (window)
            window->show();
    }
    m_hidden_windows.clear();
    if (m_lock_window)
        m_lock_window->close();
}

bool AppLock::eventFilter(QObject* object, QEvent* event)
{
    if (!m_locked)
        return false;

    // A window that opens while locked, such as the first one or a restored one, stays hidden until unlocked.
    if (event->type() == QEvent::Show) {
        if (auto* window = qobject_cast<BrowserWindow*>(object)) {
            QPointer<QWidget> pointer = window;
            if (!m_hidden_windows.contains_slow(pointer))
                m_hidden_windows.append(pointer);
            QTimer::singleShot(0, window, [pointer] {
                if (pointer && AppLock::the().is_locked())
                    pointer->hide();
            });
        }
        return false;
    }

    // Closing the lock window quits, rather than leaving Lockedemus running with nothing to show.
    if (event->type() == QEvent::Close && m_lock_window && object == m_lock_window.data())
        QTimer::singleShot(0, qApp, [] { QApplication::quit(); });

    return false;
}

}
