/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibCore/EventLoop.h>
#include <LibWebView/PasswordVault.h>

#import <Foundation/Foundation.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <Security/Security.h>

namespace WebView::PasswordVault {

static constexpr size_t KEY_LENGTH = 32;
static NSString* const s_service = @"Lockedemus Password Vault";
static NSString* const s_account = @"vault-key";

static NSMutableDictionary* key_query()
{
    NSMutableDictionary* query = [NSMutableDictionary dictionary];
    query[(__bridge id)kSecClass] = (__bridge id)kSecClassGenericPassword;
    query[(__bridge id)kSecAttrService] = s_service;
    query[(__bridge id)kSecAttrAccount] = s_account;
    return query;
}

bool is_supported()
{
    return true;
}

ErrorOr<Optional<ByteBuffer>> load_key()
{
    NSMutableDictionary* query = key_query();
    query[(__bridge id)kSecReturnData] = @YES;
    query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitOne;

    CFTypeRef result = nullptr;
    auto status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
    if (status == errSecItemNotFound)
        return Optional<ByteBuffer> {};
    if (status != errSecSuccess || !result)
        return Error::from_string_literal("The Mac's keychain did not give the key of the password vault");

    NSData* data = (__bridge_transfer NSData*)result;
    if (data.length != KEY_LENGTH)
        return Error::from_string_literal("The key of the password vault in the keychain is damaged");
    auto key = TRY(ByteBuffer::copy(static_cast<u8 const*>(data.bytes), data.length));
    return Optional<ByteBuffer> { move(key) };
}

ErrorOr<ByteBuffer> create_key()
{
    auto key = TRY(ByteBuffer::create_uninitialized(KEY_LENGTH));
    if (SecRandomCopyBytes(kSecRandomDefault, KEY_LENGTH, key.data()) != errSecSuccess)
        return Error::from_string_literal("Unable to make a key for the password vault");

    NSMutableDictionary* attributes = key_query();
    attributes[(__bridge id)kSecValueData] = [NSData dataWithBytes:key.data() length:key.size()];
    attributes[(__bridge id)kSecAttrLabel] = @"Lockedemus Password Vault";
    attributes[(__bridge id)kSecAttrAccessible] = (__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
    if (SecItemAdd((__bridge CFDictionaryRef)attributes, nullptr) != errSecSuccess)
        return Error::from_string_literal("Unable to keep the key of the password vault in the Mac's keychain");
    return key;
}

void verify_user(StringView reason, Function<void(bool)> on_complete)
{
    LAContext* context = [[LAContext alloc] init];
    NSString* localized_reason = [[NSString alloc] initWithBytes:reason.characters_without_null_termination() length:reason.length() encoding:NSUTF8StringEncoding];

    __block auto held_on_complete = move(on_complete);
    __block auto event_loop = Core::EventLoop::current_weak();
    [context evaluatePolicy:LAPolicyDeviceOwnerAuthentication
            localizedReason:localized_reason
                      reply:^(BOOL success, NSError*) {
                          // NB: The reply comes on a queue of the framework; the answer goes back to the browser's thread.
                          auto origin_event_loop = event_loop->take();
                          if (!origin_event_loop.is_alive())
                              return;
                          bool is_verified = success;
                          origin_event_loop->deferred_invoke([on_complete = move(held_on_complete), is_verified, context] mutable {
                              (void)context;
                              on_complete(is_verified);
                          });
                      }];
}

}
