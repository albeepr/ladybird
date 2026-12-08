/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <UI/Qt/WebUIPage.h>

namespace Ladybird {

// about:passwords, the Lockedemus password manager.
class PasswordsPage final : public WebUIPage {
public:
    explicit PasswordsPage(u64 web_ui_id);
    virtual ~PasswordsPage() override;

    virtual void received_message(String const& name, JsonValue const& data) override;

private:
    void send_state();
    void send_entries();
    void send_error(StringView message);

    void reveal(JsonValue const&);
    void copy(JsonValue const&);
    void save(JsonValue const&);
    void remove(JsonValue const&);
    void import_entries(JsonValue const&);
    void export_entries();

    u64 m_listener_id { 0 };
};

}
