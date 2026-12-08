/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/JsonArray.h>
#include <AK/JsonObject.h>
#include <AK/Memory.h>
#include <LibCore/File.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/PasswordStore.h>
#include <UI/Qt/PasswordsPage.h>
#include <UI/Qt/StringUtils.h>

#include <QClipboard>
#include <QFileDialog>
#include <QGuiApplication>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>

namespace Ladybird {

// A copied password is taken off the clipboard after this long, unless something else was copied since.
static constexpr int CLIPBOARD_CLEAR_MILLISECONDS = 60 * 1000;

static String string_or_empty(JsonObject const& object, StringView key)
{
    if (auto value = object.get_string(key); value.has_value())
        return *value;
    return {};
}

PasswordsPage::PasswordsPage(u64 web_ui_id)
    : WebUIPage(web_ui_id)
{
    m_listener_id = PasswordStore::the().add_listener([this](PasswordStore::Event event, StringView message) {
        switch (event) {
        case PasswordStore::Event::Unlocked:
        case PasswordStore::Event::Changed:
            send_state();
            send_entries();
            break;
        case PasswordStore::Event::Locked:
            send_state();
            break;
        case PasswordStore::Event::UnlockFailed:
            send_state();
            send_error(message);
            break;
        }
    });
}

PasswordsPage::~PasswordsPage()
{
    PasswordStore::the().remove_listener(m_listener_id);
}

void PasswordsPage::received_message(String const& name, JsonValue const& data)
{
    auto& store = PasswordStore::the();

    if (name == "load"sv) {
        send_state();
        if (store.is_unlocked())
            send_entries();
    } else if (name == "unlock"sv) {
        if (consume_user_activation())
            store.unlock("open your saved passwords"sv);
    } else if (name == "lock"sv) {
        store.lock();
    } else if (name == "reveal"sv) {
        reveal(data);
    } else if (name == "copy"sv) {
        copy(data);
    } else if (name == "save"sv) {
        save(data);
    } else if (name == "remove"sv) {
        remove(data);
    } else if (name == "import"sv) {
        import_entries(data);
    } else if (name == "export"sv) {
        if (consume_user_activation())
            export_entries();
    } else {
        warnln("Received message from about:passwords for unrecognized interface: {}", name);
    }
}

void PasswordsPage::send_state()
{
    auto& store = PasswordStore::the();
    JsonObject state;
    state.set("supported"sv, store.is_supported());
    state.set("unlocked"sv, store.is_unlocked());
    send_message("state"_string, move(state));
}

void PasswordsPage::send_entries()
{
    auto& store = PasswordStore::the();
    if (!store.is_unlocked())
        return;

    // NB: The list never carries the passwords themselves; the page asks for one when the user wants to see it.
    JsonArray entries;
    for (auto const& entry : store.entries()) {
        JsonObject object;
        object.set("id"sv, entry.id);
        object.set("title"sv, entry.title);
        object.set("url"sv, entry.url);
        object.set("username"sv, entry.username);
        object.set("note"sv, entry.note);
        object.set("modified"sv, entry.modified);
        entries.must_append(move(object));
    }
    send_message("entries"_string, move(entries));
}

void PasswordsPage::send_error(StringView message)
{
    send_message("error"_string, MUST(String::from_utf8(message)));
}

void PasswordsPage::reveal(JsonValue const& data)
{
    auto& store = PasswordStore::the();
    if (!store.is_unlocked() || !data.is_object())
        return;
    auto id = data.as_object().get_string("id"sv);
    if (!id.has_value())
        return;
    auto entry = store.find(*id);
    if (!entry.has_value())
        return;

    store.keep_unlocked();
    JsonObject object;
    object.set("id"sv, entry->id);
    object.set("password"sv, entry->password);
    send_message("revealed"_string, move(object));
}

void PasswordsPage::copy(JsonValue const& data)
{
    auto& store = PasswordStore::the();
    if (!store.is_unlocked() || !data.is_object())
        return;
    auto const& object = data.as_object();
    auto id = object.get_string("id"sv);
    auto field = object.get_string("field"sv);
    if (!id.has_value() || !field.has_value())
        return;
    auto entry = store.find(*id);
    if (!entry.has_value())
        return;

    store.keep_unlocked();
    auto* clipboard = QGuiApplication::clipboard();
    if (*field == "username"sv) {
        clipboard->setText(qstring_from_ak_string(entry->username));
        return;
    }

    auto text = qstring_from_ak_string(entry->password);
    clipboard->setText(text);
    QTimer::singleShot(CLIPBOARD_CLEAR_MILLISECONDS, [text] {
        auto* clipboard = QGuiApplication::clipboard();
        if (clipboard->text() == text)
            clipboard->clear();
    });
}

void PasswordsPage::save(JsonValue const& data)
{
    if (!data.is_object())
        return;
    auto const& object = data.as_object();

    Optional<String> id;
    if (auto value = object.get_string("id"sv); value.has_value() && !value->is_empty())
        id = *value;

    auto password = string_or_empty(object, "password"sv);
    if (password.is_empty()) {
        send_error("A password is needed."sv);
        return;
    }

    auto result = PasswordStore::the().save_entry(move(id),
        string_or_empty(object, "title"sv),
        string_or_empty(object, "url"sv),
        string_or_empty(object, "username"sv),
        move(password),
        string_or_empty(object, "note"sv));
    if (result.is_error())
        send_error(ByteString::formatted("Unable to save: {}", result.error()));
    else
        send_message("saved"_string, JsonValue {});
}

void PasswordsPage::remove(JsonValue const& data)
{
    if (!data.is_object())
        return;
    auto ids_array = data.as_object().get_array("ids"sv);
    if (!ids_array.has_value())
        return;

    Vector<String> ids;
    for (auto const& value : ids_array->values()) {
        if (value.is_string())
            ids.append(value.as_string());
    }
    if (auto result = PasswordStore::the().remove_entries(ids); result.is_error())
        send_error(ByteString::formatted("Unable to delete: {}", result.error()));
}

void PasswordsPage::import_entries(JsonValue const& data)
{
    if (!data.is_object())
        return;
    auto rows = data.as_object().get_array("entries"sv);
    if (!rows.has_value())
        return;

    Vector<PasswordEntry> entries;
    for (auto const& value : rows->values()) {
        if (!value.is_object())
            continue;
        auto const& object = value.as_object();
        entries.append({
            .id = {},
            .title = string_or_empty(object, "title"sv),
            .url = string_or_empty(object, "url"sv),
            .username = string_or_empty(object, "username"sv),
            .password = string_or_empty(object, "password"sv),
            .note = string_or_empty(object, "note"sv),
            .created = object.get_integer<i64>("created"sv).value_or(0),
            .modified = object.get_integer<i64>("modified"sv).value_or(0),
        });
    }

    auto result = PasswordStore::the().import_entries(move(entries));
    if (result.is_error()) {
        send_error(ByteString::formatted("Unable to import: {}", result.error()));
        return;
    }
    JsonObject summary;
    summary.set("added"sv, static_cast<u64>(result.value().added));
    summary.set("updated"sv, static_cast<u64>(result.value().updated));
    summary.set("skipped"sv, static_cast<u64>(result.value().skipped));
    send_message("imported"_string, move(summary));
}

void PasswordsPage::export_entries()
{
    auto& store = PasswordStore::the();
    if (!store.is_unlocked())
        return;

    // NB: An export is every password in plain text, so it asks for Touch ID again, whatever the state of the vault.
    store.verify_user("export your saved passwords to a file"sv, [](bool verified) {
        auto& store = PasswordStore::the();
        if (!verified || !store.is_unlocked())
            return;

        auto* dialog = new QFileDialog(nullptr, "Export passwords", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setAcceptMode(QFileDialog::AcceptSave);
        dialog->selectFile("Lockedemus Passwords.csv");

        QObject::connect(dialog, &QDialog::finished, [dialog = QPointer { dialog }](auto result) {
            auto& store = PasswordStore::the();
            if (result != QDialog::Accepted || !dialog || dialog->selectedFiles().isEmpty() || !store.is_unlocked())
                return;

            auto destination = ak_byte_string_from_qstring(dialog->selectedFiles().first());
            auto csv = store.export_csv();
            auto file = Core::File::open(destination, Core::File::OpenMode::Write);
            if (file.is_error()) {
                Application::the().display_error_dialog(MUST(String::formatted("Unable to export passwords: {}", file.error())));
                return;
            }
            if (auto written = file.value()->write_until_depleted(csv.bytes()); written.is_error())
                Application::the().display_error_dialog(MUST(String::formatted("Unable to export passwords: {}", written.error())));
            secure_zero(const_cast<char*>(csv.characters()), csv.length());
        });
        dialog->open();
    });
}

}
