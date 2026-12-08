/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteBuffer.h>
#include <AK/ByteString.h>
#include <AK/Function.h>
#include <AK/HashMap.h>
#include <AK/String.h>
#include <AK/Vector.h>

class QTimer;

namespace Ladybird {

struct PasswordEntry {
    String id;
    String title;
    String url;
    String username;
    String password;
    String note;
    i64 created { 0 };
    i64 modified { 0 };
};

// Lockedemus saved passwords. They live in an encrypted vault file in the profile, and are in memory only while the
// vault is unlocked. The vault locks itself after a few minutes without use.
class PasswordStore {
public:
    enum class Event {
        Unlocked,
        UnlockFailed,
        Locked,
        Changed,
    };
    using Listener = Function<void(Event, StringView message)>;

    struct ImportResult {
        size_t added { 0 };
        size_t updated { 0 };
        size_t skipped { 0 };
    };

    static PasswordStore& the();
    // The profile's config directory, which the vault file lives in. Set once the UI knows its profile.
    static void set_vault_directory(ByteString directory);

    bool is_supported() const;
    bool is_unlocked() const { return m_unlocked; }

    void unlock(StringView reason);
    void lock();

    // Asks for Touch ID even while unlocked, for actions such as exporting.
    void verify_user(StringView reason, Function<void(bool)> on_complete);

    Vector<PasswordEntry> const& entries() const { return m_entries; }
    Optional<PasswordEntry const&> find(StringView id) const;

    ErrorOr<void> save_entry(Optional<String> id, String title, String url, String username, String password, String note);
    ErrorOr<void> remove_entries(Vector<String> const& ids);
    ErrorOr<ImportResult> import_entries(Vector<PasswordEntry>);
    ByteString export_csv() const;

    // Restarts the auto-lock countdown.
    void keep_unlocked();

    u64 add_listener(Listener);
    void remove_listener(u64 id);

private:
    PasswordStore();

    ErrorOr<void> load();
    ErrorOr<void> persist();
    void notify(Event, StringView message = {});

    ByteString m_path;
    ByteBuffer m_key;
    Vector<PasswordEntry> m_entries;
    bool m_unlocked { false };
    bool m_unlocking { false };
    HashMap<u64, Listener> m_listeners;
    u64 m_next_listener_id { 1 };
    QTimer* m_lock_timer { nullptr };
};

}
