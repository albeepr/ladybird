import { registerDialogDeepLink } from "./dialog-deep-link.js";

const siteSettings = document.querySelector("#site-settings");
const siteSettingsAdd = document.querySelector("#site-settings-add");
const siteSettingsClose = document.querySelector("#site-settings-close");
const siteSettingsList = document.querySelector("#site-settings-list");
const siteSettingsInput = document.querySelector("#site-settings-input");
const siteSettingsDecision = document.querySelector("#site-settings-decision");
const siteSettingsRemoveAll = document.querySelector("#site-settings-remove-all");
const siteSettingsTitle = document.querySelector("#site-settings-title");

const PERMISSION_POLICIES = [
    { value: "allow", label: "Allow" },
    { value: "block", label: "Block" },
];

const SITE_SETTINGS = {
    autoplay: {
        title: "Autoplay",
        policies: Array.from(document.querySelector("#autoplay-policy").options, option => ({
            value: option.value,
            label: option.textContent,
        })),
    },
    camera: { title: "Camera", policies: PERMISSION_POLICIES },
    geolocation: { title: "Location", policies: PERMISSION_POLICIES },
    microphone: { title: "Microphone", policies: PERMISSION_POLICIES },
    notifications: { title: "Notifications", policies: PERMISSION_POLICIES },
};

let SETTINGS = {};
let CURRENT_SETTING = null;

function loadSiteSettings(data) {
    if (!Object.hasOwn(data, "siteSettings")) {
        return;
    }

    SETTINGS = data.siteSettings;

    for (const setting of Object.keys(SITE_SETTINGS)) {
        const control = document.querySelector(`#${setting}-policy`);
        if (control.type === "checkbox") {
            control.checked = SETTINGS[setting].policy === "ask";
        } else {
            control.value = SETTINGS[setting].policy;
        }
    }

    if (siteSettings.open) {
        renderSiteSettings();
    }
}

function forciblyEnableSiteSettings(settings) {
    settings.forEach(setting => {
        const label = document.querySelector(`#${setting}-forcibly-enabled`);
        label.classList.remove("hidden");

        const controls = document.querySelector(`#${setting}-controls`);
        controls.classList.add("hidden");
    });
}

function populatePolicySelect(select, value) {
    const policies = SITE_SETTINGS[CURRENT_SETTING].policies;
    select.replaceChildren();

    for (const { value, label } of policies) {
        const option = document.createElement("option");
        option.value = value;
        option.textContent = label;
        select.appendChild(option);
    }

    if (value === "allow-once") {
        const option = document.createElement("option");
        option.value = value;
        option.textContent = "Allow this time";
        select.appendChild(option);
    }

    select.value = value ?? policies[0].value;
}

function renderSiteSettings() {
    siteSettingsList.replaceChildren();

    // A deep link can open the dialog before settings have loaded.
    const siteFilters = SETTINGS[CURRENT_SETTING]?.siteFilters ?? [];
    if (siteFilters.length === 0) {
        const placeholder = document.createElement("div");
        placeholder.className = "dialog-list-item-placeholder";
        placeholder.textContent = "No sites added";
        siteSettingsList.appendChild(placeholder);
    }

    siteFilters.forEach(site => {
        const siteFilter = site.filter;
        const filter = document.createElement("span");
        filter.className = "dialog-list-item-label";
        filter.textContent = siteFilter;

        const select = document.createElement("select");
        select.setAttribute("aria-label", `Policy for ${siteFilter}`);
        populatePolicySelect(select, site.policy);
        select.addEventListener("change", () => {
            ladybird.sendMessage("addSiteSettingFilter", {
                setting: CURRENT_SETTING,
                filter: siteFilter,
                policy: select.value,
            });
        });

        const remove = document.createElement("button");
        remove.className = "dialog-button";
        remove.title = `Remove ${siteFilter}`;
        remove.innerHTML =
            '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M3 3l10 10M13 3L3 13" /></svg>';
        remove.addEventListener("click", () => {
            ladybird.sendMessage("removeSiteSettingFilter", {
                setting: CURRENT_SETTING,
                filter: siteFilter,
            });
        });

        const item = document.createElement("div");
        item.className = "dialog-list-item";
        item.dataset.filter = siteFilter;
        item.appendChild(filter);
        item.appendChild(select);
        item.appendChild(remove);

        siteSettingsList.appendChild(item);
    });
}

function showSiteSettings(setting) {
    if (CURRENT_SETTING !== setting) {
        siteSettingsInput.value = "";
        siteSettingsInput.setCustomValidity("");
    }

    const selectedPolicy = CURRENT_SETTING === setting ? siteSettingsDecision.value : undefined;
    CURRENT_SETTING = setting;

    siteSettingsTitle.innerText = SITE_SETTINGS[setting].title;
    populatePolicySelect(siteSettingsDecision, selectedPolicy);
    renderSiteSettings();

    setTimeout(() => siteSettingsInput.focus());
}

function addSiteSettingFilter() {
    let filter = ensureURLHasScheme(siteSettingsInput.value);
    if (!filter) {
        return;
    }

    const url = URL.parse(filter);
    if (!url || url.origin === "null") {
        siteSettingsInput.setCustomValidity("Enter a site URL, such as https://example.com.");
        siteSettingsInput.reportValidity();
        return;
    }
    filter = url.origin;

    ladybird.sendMessage("addSiteSettingFilter", {
        setting: CURRENT_SETTING,
        filter,
        policy: siteSettingsDecision.value,
    });

    siteSettingsInput.classList.add("success");
    siteSettingsInput.value = "";

    setTimeout(() => {
        siteSettingsInput.classList.remove("success");
    }, 1000);

    setTimeout(() => siteSettingsInput.focus());
}

siteSettingsAdd.addEventListener("click", addSiteSettingFilter);

siteSettingsInput.addEventListener("input", () => {
    siteSettingsInput.setCustomValidity("");
});

siteSettingsInput.addEventListener("keydown", event => {
    if (event.key === "Enter") {
        addSiteSettingFilter();
    }
});

siteSettingsClose.addEventListener("click", () => {
    siteSettings.close();
});

siteSettingsRemoveAll.addEventListener("click", () => {
    ladybird.sendMessage("removeAllSiteSettingFilters", { setting: CURRENT_SETTING });
});

for (const setting of Object.keys(SITE_SETTINGS)) {
    registerDialogDeepLink({
        hash: setting,
        tab: "permissions",
        dialog: siteSettings,
        onOpen: () => showSiteSettings(setting),
    });

    const control = document.querySelector(`#${setting}-policy`);
    control.addEventListener("change", () => {
        ladybird.sendMessage("setSiteSettingPolicy", {
            setting,
            policy: control.type === "checkbox" ? (control.checked ? "ask" : "block") : control.value,
        });
    });

    document.querySelector(`#${setting}-settings`).addEventListener("click", () => {
        location.hash = setting;
    });
}

document.addEventListener("WebUILoaded", () => {
    ladybird.sendMessage("loadForciblyEnabledSiteSettings");
});

document.addEventListener("WebUIMessage", event => {
    if (event.detail.name === "loadSettings") {
        loadSiteSettings(event.detail.data);
    } else if (event.detail.name === "forciblyEnableSiteSettings") {
        forciblyEnableSiteSettings(event.detail.data);
    } else if (event.detail.name === "loadFeatures") {
        for (const setting of Object.keys(SITE_SETTINGS)) {
            if (Object.hasOwn(event.detail.data, setting)) {
                document.querySelector(`#${setting}-policy`).disabled = event.detail.data[setting] !== true;
            }
        }
    }
});

// Lockedemus: round4. Every site with a setting of its own, in one place.
const allSites = document.querySelector("#all-sites");
const ALL_SITES = { siteSettings: null, contentBlockers: null, content: null };
const POLICY_NAMES = {
    allow: "Allowed",
    block: "Blocked",
    "allow-once": "Allowed this time",
    ask: "Ask",
    "allow-audio-and-video": "Allowed",
    "block-audio": "Sound blocked",
    "block-audio-and-video": "Blocked",
};

function siteName(value) {
    const url = URL.parse(value) ?? URL.parse(`https://${value}`);
    return url && url.hostname ? url.hostname.replace(/^www\./, "") : value;
}

function renderAllSites() {
    if (!allSites) {
        return;
    }

    const sites = new Map();
    const siteEntry = name => {
        if (!sites.has(name)) {
            sites.set(name, { notes: [], resets: [] });
        }
        return sites.get(name);
    };

    const siteSettings = ALL_SITES.siteSettings ?? {};
    for (const [setting, { title }] of Object.entries(SITE_SETTINGS)) {
        for (const site of siteSettings[setting]?.siteFilters ?? []) {
            const entry = siteEntry(siteName(site.filter));
            entry.notes.push(`${title}: ${POLICY_NAMES[site.policy] ?? site.policy}`);
            entry.resets.push(() => ladybird.sendMessage("removeSiteSettingFilter", { setting, filter: site.filter }));
        }
    }

    for (const site of ALL_SITES.contentBlockers?.disabledSites ?? []) {
        const entry = siteEntry(siteName(site));
        entry.notes.push("Ads and trackers: allowed (trusted site)");
        entry.resets.push(() => ladybird.sendMessage("setContentBlockerEnabledForSite", { site, enabled: true }));
    }

    const content = ALL_SITES.content ?? {};
    for (const [host, enabled] of Object.entries(content.forceDarkPerHost ?? {})) {
        const entry = siteEntry(siteName(host));
        entry.notes.push(`Dark mode: ${enabled ? "On" : "Off"}`);
        entry.resets.push(() => ladybird.sendMessage("resetHostSetting", { setting: "force-dark", host }));
    }
    for (const [host, factor] of Object.entries(content.zoomPerHost ?? {})) {
        const entry = siteEntry(siteName(host));
        entry.notes.push(`Zoom: ${Math.round(factor * 100)}%`);
        entry.resets.push(() => ladybird.sendMessage("resetHostSetting", { setting: "zoom", host }));
    }

    allSites.replaceChildren();
    if (sites.size === 0) {
        const placeholder = document.createElement("div");
        placeholder.className = "dialog-list-item-placeholder";
        placeholder.textContent = "No site has settings of its own yet.";
        allSites.appendChild(placeholder);
        return;
    }

    for (const [name, { notes, resets }] of [...sites.entries()].sort(([a], [b]) => a.localeCompare(b))) {
        const row = document.createElement("div");

        const tile = document.createElement("span");
        tile.className = "letter-tile";
        tile.setAttribute("aria-hidden", "true");
        tile.textContent = name.charAt(0).toUpperCase();

        const label = document.createElement("span");
        label.className = "item-name";
        label.textContent = name;
        const description = document.createElement("span");
        description.className = "description";
        description.style.display = "block";
        description.textContent = notes.join(" · ");
        label.appendChild(description);

        const reset = document.createElement("button");
        reset.className = "link-button";
        reset.textContent = "Reset";
        reset.setAttribute("aria-label", `Reset every setting of ${name}`);
        reset.addEventListener("click", () => {
            resets.forEach(resetOne => resetOne());
            ladybird.sendMessage("refreshSettings");
        });

        row.append(tile, label, reset);
        allSites.appendChild(row);
    }
}

document.addEventListener("WebUIMessage", event => {
    if (event.detail.name !== "loadSettings") {
        return;
    }
    const data = event.detail.data ?? {};
    for (const key of Object.keys(ALL_SITES)) {
        if (Object.hasOwn(data, key)) {
            ALL_SITES[key] = data[key];
        }
    }
    renderAllSites();
});
