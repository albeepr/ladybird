/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteBuffer.h>
#include <AK/Error.h>
#include <AK/Function.h>
#include <AK/Optional.h>
#include <AK/StringView.h>
#include <LibWebView/Export.h>

// Lockedemus password vault: the saved passwords are kept in one file, encrypted with AES-256-GCM. The key of that
// file is a random 256-bit key that the Mac keeps in the user's keychain, and the browser only opens the vault after
// the user has confirmed with Touch ID (or the Mac's password).
namespace WebView::PasswordVault {

WEBVIEW_API bool is_supported();

WEBVIEW_API ErrorOr<ByteBuffer> seal(ReadonlyBytes key, ReadonlyBytes associated_data, ReadonlyBytes plaintext);
WEBVIEW_API ErrorOr<ByteBuffer> unseal(ReadonlyBytes key, ReadonlyBytes associated_data, ReadonlyBytes sealed);

// The key of the vault from the keychain, or nothing when there is none yet.
WEBVIEW_API ErrorOr<Optional<ByteBuffer>> load_key();
// Makes a new random key and keeps it in the keychain.
WEBVIEW_API ErrorOr<ByteBuffer> create_key();

// Asks the user to confirm with Touch ID or the Mac's password. The answer comes on the calling thread's event loop.
WEBVIEW_API void verify_user(StringView reason, Function<void(bool)> on_complete);

}
