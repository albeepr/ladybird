/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibCore/EventLoop.h>
#include <LibWebView/PasswordVault.h>
#include <RustFFI.h>

namespace WebView::PasswordVault {

static FFI::FfiBytes ffi_bytes(ReadonlyBytes bytes)
{
    return { bytes.data(), bytes.size() };
}

static void take_bytes(void* context, FFI::FfiBytes bytes)
{
    auto& buffer = *static_cast<ByteBuffer*>(context);
    buffer.resize(bytes.length);
    ReadonlyBytes { bytes.data, bytes.length }.copy_to(buffer.bytes());
}

ErrorOr<ByteBuffer> seal(ReadonlyBytes key, ReadonlyBytes associated_data, ReadonlyBytes plaintext)
{
    ByteBuffer sealed;
    if (!FFI::webview_passkey_vault_seal(ffi_bytes(key), ffi_bytes(associated_data), ffi_bytes(plaintext), &sealed, take_bytes))
        return Error::from_string_literal("Unable to encrypt the password vault");
    return sealed;
}

ErrorOr<ByteBuffer> unseal(ReadonlyBytes key, ReadonlyBytes associated_data, ReadonlyBytes sealed)
{
    ByteBuffer plaintext;
    if (!FFI::webview_passkey_vault_unseal(ffi_bytes(key), ffi_bytes(associated_data), ffi_bytes(sealed), &plaintext, take_bytes))
        return Error::from_string_literal("Unable to decrypt the password vault");
    return plaintext;
}

#if !defined(AK_OS_MACOS)
bool is_supported()
{
    return false;
}

ErrorOr<Optional<ByteBuffer>> load_key()
{
    return Error::from_string_literal("The password vault is only available on macOS");
}

ErrorOr<ByteBuffer> create_key()
{
    return Error::from_string_literal("The password vault is only available on macOS");
}

void verify_user(StringView, Function<void(bool)> on_complete)
{
    Core::EventLoop::current().deferred_invoke([on_complete = move(on_complete)] mutable {
        on_complete(false);
    });
}
#endif

}
