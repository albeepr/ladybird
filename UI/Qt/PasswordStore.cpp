/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/JsonArray.h>
#include <AK/JsonObject.h>
#include <AK/HashTable.h>
#include <AK/JsonValue.h>
#include <AK/LexicalPath.h>
#include <AK/Memory.h>
#include <AK/Random.h>
#include <AK/StringBuilder.h>
#include <AK/Time.h>
#include <LibCore/Directory.h>
#include <LibCore/File.h>
#include <LibCore/System.h>
#include <LibFileSystem/FileSystem.h>
#include <LibURL/Parser.h>
#include <LibWebView/PasswordVault.h>
#include <UI/Qt/PasswordStore.h>

#include <QTimer>

namespace Ladybird {

static constexpr auto VAULT_FILE_NAME = "Passwords.vault"sv;
static constexpr auto ASSOCIATED_DATA = "lockedemus-passwords-v1"sv;
// The vault locks itself after this long without use.
static constexpr int AUTO_LOCK_MILLISECONDS = 5 * 60 * 1000;

static i64 now_ms()
{
    return UnixDateTime::now().milliseconds_since_epoch();
}

static String string_or_empty(JsonObject const& object, StringView key)
{
    if (auto value = object.get_string(key); value.has_value())
        return *value;
    return {};
}

static i64 integer_or_zero(JsonObject const& object, StringView key)
{
    return object.get_integer<i64>(key).value_or(0);
}

// Lockedemus: fill password. The host of a URL, lowercase and without "www.".
static ByteString site_of(StringView url_string)
{
    ByteString site;
    if (auto url = URL::Parser::basic_parse(url_string); url.has_value() && url->host().has_value())
        site = ByteString::formatted("{}", url->serialized_host());
    else
        site = ByteString { url_string };
    site = site.to_lowercase();
    if (site.starts_with("www."sv))
        site = site.substring(4);
    return site;
}

// The site and account that an entry is for, to find the same login when importing.
static ByteString login_key_for(StringView url_string, StringView username)
{
    auto site = ByteString { url_string };
    if (auto url = URL::Parser::basic_parse(url_string); url.has_value() && url->host().has_value())
        site = ByteString::formatted("{}", url->serialized_host());
    if (site.starts_with("www."sv))
        site = site.substring(4);
    return ByteString::formatted("{}\n{}", site, username).to_lowercase();
}

static ByteString login_key(PasswordEntry const& entry)
{
    return login_key_for(entry.url, entry.username);
}

static ByteString s_vault_directory;

void PasswordStore::set_vault_directory(ByteString directory)
{
    s_vault_directory = move(directory);
}

PasswordStore& PasswordStore::the()
{
    // NB: Never destroyed, so it outlives every page that listens to it.
    static auto* store = new PasswordStore;
    return *store;
}

PasswordStore::PasswordStore()
{
    // NB: The UI may run apart from the browser process, so it is told where its profile is instead of asking.
    if (!s_vault_directory.is_empty())
        m_path = LexicalPath::join(s_vault_directory, VAULT_FILE_NAME).string();
    m_lock_timer = new QTimer;
    m_lock_timer->setSingleShot(true);
    QObject::connect(m_lock_timer, &QTimer::timeout, [this] { lock(); });
}

bool PasswordStore::is_supported() const
{
    return !m_path.is_empty() && WebView::PasswordVault::is_supported();
}

void PasswordStore::unlock(StringView reason)
{
    if (m_unlocked) {
        keep_unlocked();
        notify(Event::Unlocked);
        return;
    }
    if (m_unlocking)
        return;
    if (!is_supported()) {
        notify(Event::UnlockFailed, "Saved passwords aren't available in this profile."sv);
        return;
    }
    m_unlocking = true;

    WebView::PasswordVault::verify_user(reason, [this](bool verified) {
        m_unlocking = false;
        if (!verified) {
            m_after_unlock.clear();
            notify(Event::UnlockFailed, "Touch ID or your Mac password is needed to open your passwords."sv);
            return;
        }
        if (auto result = load(); result.is_error()) {
            m_entries.clear();
            m_after_unlock.clear();
            auto message = ByteString::formatted("{}", result.error());
            notify(Event::UnlockFailed, message);
            return;
        }
        m_unlocked = true;
        keep_unlocked();
        remember_known_logins();
        notify(Event::Unlocked);
        // Lockedemus: save password. What waited for the vault to open runs now.
        auto actions = move(m_after_unlock);
        for (auto& action : actions)
            action();
    });
}

void PasswordStore::lock()
{
    m_lock_timer->stop();
    for (auto& entry : m_entries)
        entry.password = {};
    m_entries.clear();
    if (!m_key.is_empty())
        secure_zero(m_key.data(), m_key.size());
    m_key.clear();
    bool was_unlocked = m_unlocked;
    m_unlocked = false;
    if (was_unlocked)
        notify(Event::Locked);
}

void PasswordStore::verify_user(StringView reason, Function<void(bool)> on_complete)
{
    WebView::PasswordVault::verify_user(reason, move(on_complete));
}

void PasswordStore::keep_unlocked()
{
    if (m_unlocked)
        m_lock_timer->start(AUTO_LOCK_MILLISECONDS);
}

Optional<PasswordEntry const&> PasswordStore::find(StringView id) const
{
    for (auto const& entry : m_entries) {
        if (entry.id == id)
            return entry;
    }
    return {};
}

ErrorOr<void> PasswordStore::load()
{
    auto key = TRY(WebView::PasswordVault::load_key());
    bool vault_exists = FileSystem::exists(m_path);

    if (!key.has_value()) {
        // NB: A vault without its key can't be opened. It is left alone, never replaced, so nothing is lost.
        if (vault_exists)
            return Error::from_string_literal("Your saved passwords can't be opened: their key is missing from the Mac's keychain.");
        key = TRY(WebView::PasswordVault::create_key());
    }
    m_key = key.release_value();
    m_entries.clear();

    if (!vault_exists)
        return {};

    auto file = TRY(Core::File::open(m_path, Core::File::OpenMode::Read));
    auto sealed = TRY(file->read_until_eof());
    auto plaintext = TRY(WebView::PasswordVault::unseal(m_key, ASSOCIATED_DATA.bytes(), sealed));

    auto json = JsonValue::from_string(StringView { plaintext.bytes() });
    secure_zero(plaintext.data(), plaintext.size());
    if (json.is_error() || !json.value().is_object())
        return Error::from_string_literal("The password vault is damaged.");

    auto entries = json.value().as_object().get_array("entries"sv);
    if (!entries.has_value())
        return {};

    for (auto const& value : entries->values()) {
        if (!value.is_object())
            continue;
        auto const& object = value.as_object();
        PasswordEntry entry {
            .id = string_or_empty(object, "id"sv),
            .title = string_or_empty(object, "title"sv),
            .url = string_or_empty(object, "url"sv),
            .username = string_or_empty(object, "username"sv),
            .password = string_or_empty(object, "password"sv),
            .note = string_or_empty(object, "note"sv),
            .created = integer_or_zero(object, "created"sv),
            .modified = integer_or_zero(object, "modified"sv),
        };
        if (entry.id.is_empty())
            entry.id = generate_random_uuid();
        m_entries.append(move(entry));
    }
    return {};
}

ErrorOr<void> PasswordStore::persist()
{
    if (!m_unlocked || m_key.is_empty())
        return Error::from_string_literal("The password vault is locked.");

    JsonArray entries;
    for (auto const& entry : m_entries) {
        JsonObject object;
        object.set("id"sv, entry.id);
        object.set("title"sv, entry.title);
        object.set("url"sv, entry.url);
        object.set("username"sv, entry.username);
        object.set("password"sv, entry.password);
        object.set("note"sv, entry.note);
        object.set("created"sv, entry.created);
        object.set("modified"sv, entry.modified);
        entries.must_append(move(object));
    }
    JsonObject root;
    root.set("version"sv, 1);
    root.set("entries"sv, move(entries));

    auto serialized = root.serialized();
    auto sealed = TRY(WebView::PasswordVault::seal(m_key, ASSOCIATED_DATA.bytes(), serialized.bytes()));

    auto directory = LexicalPath { m_path }.parent();
    TRY(Core::Directory::create(directory, Core::Directory::CreateDirectories::Yes));

    // NB: Written next to the vault first, then put in its place, so a crash never leaves half a vault.
    auto temporary_path = ByteString::formatted("{}.new", m_path);
    {
        auto file = TRY(Core::File::open(temporary_path, Core::File::OpenMode::Write));
        TRY(file->write_until_depleted(sealed.bytes()));
    }
    TRY(Core::System::rename(temporary_path, m_path));
    return {};
}

ErrorOr<void> PasswordStore::save_entry(Optional<String> id, String title, String url, String username, String password, String note)
{
    if (!m_unlocked)
        return Error::from_string_literal("The password vault is locked.");

    auto now = now_ms();
    bool found = false;
    if (id.has_value() && !id->is_empty()) {
        for (auto& entry : m_entries) {
            if (entry.id != *id)
                continue;
            entry.title = move(title);
            entry.url = move(url);
            entry.username = move(username);
            entry.password = move(password);
            entry.note = move(note);
            entry.modified = now;
            found = true;
            break;
        }
    }
    if (!found) {
        m_entries.append({
            .id = generate_random_uuid(),
            .title = move(title),
            .url = move(url),
            .username = move(username),
            .password = move(password),
            .note = move(note),
            .created = now,
            .modified = now,
        });
    }

    TRY(persist());
    remember_known_logins();
    keep_unlocked();
    notify(Event::Changed);
    return {};
}

ErrorOr<void> PasswordStore::remove_entries(Vector<String> const& ids)
{
    if (!m_unlocked)
        return Error::from_string_literal("The password vault is locked.");

    m_entries.remove_all_matching([&](auto const& entry) {
        return ids.contains_slow(entry.id);
    });

    TRY(persist());
    remember_known_logins();
    keep_unlocked();
    notify(Event::Changed);
    return {};
}

ErrorOr<PasswordStore::ImportResult> PasswordStore::import_entries(Vector<PasswordEntry> imported)
{
    if (!m_unlocked)
        return Error::from_string_literal("The password vault is locked.");

    ImportResult result;
    auto now = now_ms();

    for (auto& incoming : imported) {
        if (incoming.password.is_empty()) {
            ++result.skipped;
            continue;
        }

        auto key = login_key(incoming);
        bool handled = false;
        for (auto& existing : m_entries) {
            if (login_key(existing) != key)
                continue;
            if (existing.password == incoming.password) {
                ++result.skipped;
            } else {
                existing.password = move(incoming.password);
                if (!incoming.note.is_empty())
                    existing.note = move(incoming.note);
                existing.modified = now;
                ++result.updated;
            }
            handled = true;
            break;
        }
        if (handled)
            continue;

        incoming.id = generate_random_uuid();
        if (incoming.created == 0)
            incoming.created = now;
        if (incoming.modified == 0)
            incoming.modified = now;
        m_entries.append(move(incoming));
        ++result.added;
    }

    TRY(persist());
    remember_known_logins();
    keep_unlocked();
    notify(Event::Changed);
    return result;
}

static void append_csv_field(StringBuilder& builder, StringView field)
{
    builder.append('"');
    for (auto c : field) {
        if (c == '"')
            builder.append('"');
        builder.append(c);
    }
    builder.append('"');
}

ByteString PasswordStore::export_csv() const
{
    // NB: The columns that Proton Pass, Chrome and most password managers read.
    StringBuilder builder;
    builder.append("name,url,username,password,note\n"sv);
    for (auto const& entry : m_entries) {
        append_csv_field(builder, entry.title.bytes_as_string_view());
        builder.append(',');
        append_csv_field(builder, entry.url.bytes_as_string_view());
        builder.append(',');
        append_csv_field(builder, entry.username.bytes_as_string_view());
        builder.append(',');
        append_csv_field(builder, entry.password.bytes_as_string_view());
        builder.append(',');
        append_csv_field(builder, entry.note.bytes_as_string_view());
        builder.append('\n');
    }
    return builder.to_byte_string();
}

u64 PasswordStore::add_listener(Listener listener)
{
    auto id = m_next_listener_id++;
    m_listeners.set(id, move(listener));
    return id;
}

void PasswordStore::remove_listener(u64 id)
{
    m_listeners.remove(id);
}

// Lockedemus: save password.
void PasswordStore::remember_known_logins()
{
    m_known_logins.clear();
    m_known_sites.clear();
    for (auto const& entry : m_entries) {
        m_known_logins.set(login_key(entry), entry.password.hash());
        m_known_sites.set(site_of(entry.url));
    }
}

// Lockedemus: fill password.
static bool same_site(ByteString const& a, ByteString const& b)
{
    if (a.is_empty() || b.is_empty())
        return false;
    return a == b || a.ends_with(ByteString::formatted(".{}", b)) || b.ends_with(ByteString::formatted(".{}", a));
}

void PasswordStore::with_verified_access(StringView reason, Function<void()> action)
{
    if (m_unlocked) {
        verify_user(reason, [this, action = move(action)](bool verified) {
            if (verified && m_unlocked)
                action();
        });
        return;
    }
    m_after_unlock.append(move(action));
    unlock(reason);
}

Vector<PasswordEntry> PasswordStore::logins_for_url(StringView url) const
{
    Vector<PasswordEntry> logins;
    auto site = site_of(url);
    for (auto const& entry : m_entries) {
        if (same_site(site_of(entry.url), site))
            logins.append(entry);
    }
    return logins;
}

bool PasswordStore::has_known_site(StringView url) const
{
    auto site = site_of(url);
    for (auto const& known : m_known_sites) {
        if (same_site(known, site))
            return true;
    }
    return false;
}

static String json_string(StringView value)
{
    return JsonValue { MUST(String::from_utf8(value)) }.serialized();
}

String PasswordStore::fill_script(StringView origin, StringView username, StringView password)
{
    // NB: The values go in as JSON strings, and the script fills nothing unless the page is still on the origin that
    //     the login was chosen for. The value setter of the prototype is used and input events fired, so pages that
    //     keep their own state of a field (React and the like) see the change.
    return MUST(String::formatted(R"~~~((() => {{
    const ORIGIN = {}, USERNAME = {}, PASSWORD = {};
    if (location.origin !== ORIGIN) return;
    const inputs = Array.from(document.querySelectorAll("input"));
    const visible = el => !!(el.offsetWidth || el.offsetHeight || el.getClientRects().length);
    const usable = el => !el.disabled && !el.readOnly;
    const setter = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value").set;
    const fill = (el, value) => {{
        el.focus();
        setter.call(el, value);
        el.dispatchEvent(new Event("input", {{ bubbles: true }}));
        el.dispatchEvent(new Event("change", {{ bubbles: true }}));
    }};
    const isUserField = el => ["text", "email", "tel"].includes(el.type) && usable(el) && visible(el);
    const passwords = inputs.filter(el => el.type === "password" && usable(el));
    const active = document.activeElement;
    const passwordField = (active && active.type === "password" && usable(active)) ? active : (passwords.find(visible) || passwords[0]);
    let userField = null;
    if (passwordField) {{
        const scope = passwordField.form ? Array.from(passwordField.form.elements) : inputs;
        for (let i = scope.indexOf(passwordField) - 1; i >= 0; i--) {{
            if (scope[i] instanceof HTMLInputElement && isUserField(scope[i])) {{ userField = scope[i]; break; }}
        }}
    }} else {{
        const hint = /user|email|login|account|identifier|phone/i;
        userField = inputs.find(el => isUserField(el) && hint.test([el.autocomplete, el.name, el.id, el.type].join(" "))) || null;
    }}
    if (userField && USERNAME) fill(userField, USERNAME);
    if (passwordField) fill(passwordField, PASSWORD);
}})();)~~~",
        json_string(origin), json_string(username), json_string(password)));
}

bool PasswordStore::is_known_login(StringView origin, StringView username, StringView password) const
{
    auto known = m_known_logins.get(login_key_for(origin, username));
    return known.has_value() && *known == MUST(String::from_utf8(password)).hash();
}

void PasswordStore::save_login(String origin, String username, String password)
{
    auto save = [this, origin = move(origin), username = move(username), password = move(password)] {
        if (auto result = upsert_login(origin, username, password); result.is_error())
            notify(Event::UnlockFailed, ByteString::formatted("Unable to save the password: {}", result.error()));
    };
    if (m_unlocked) {
        save();
        return;
    }
    m_after_unlock.append(move(save));
    unlock("save a password for this site"sv);
}

ErrorOr<void> PasswordStore::upsert_login(String const& origin, String const& username, String const& password)
{
    if (!m_unlocked)
        return Error::from_string_literal("The password vault is locked.");

    auto key = login_key_for(origin, username);
    auto now = now_ms();
    bool found = false;
    for (auto& entry : m_entries) {
        if (login_key(entry) != key)
            continue;
        found = true;
        if (entry.password == password)
            break;
        entry.password = password;
        entry.modified = now;
        break;
    }
    if (!found) {
        auto title = origin;
        for (auto prefix : { "https://"sv, "http://"sv }) {
            if (title.starts_with_bytes(prefix))
                title = MUST(title.substring_from_byte_offset(prefix.length()));
        }
        m_entries.append({
            .id = generate_random_uuid(),
            .title = move(title),
            .url = origin,
            .username = username,
            .password = password,
            .note = {},
            .created = now,
            .modified = now,
        });
    }
    TRY(persist());
    remember_known_logins();
    keep_unlocked();
    notify(Event::Changed);
    return {};
}

void PasswordStore::notify(Event event, StringView message)
{
    // NB: A listener can go away while the others hear about this, so the ids are taken first.
    Vector<u64> ids;
    for (auto const& it : m_listeners)
        ids.append(it.key);
    for (auto id : ids) {
        if (auto it = m_listeners.find(id); it != m_listeners.end())
            it->value(event, message);
    }
}

}
