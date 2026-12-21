#include "Barista.h"

#include "ShotHistoryPlugin.h"
#include <ESPAsyncWebServer.h>
#ifndef GAGGIMATE_SIM
#include <AsyncJson.h>
#endif
#include <LittleFS.h>
#include <algorithm>
#include <display/core/Controller.h>
#include <display/util/PsramAllocator.h>
#include <esp_system.h>

BaristaPlugin Barista;
namespace {
constexpr size_t MAX_ITEMS = 24, MAX_PENDING = 48;
constexpr const char *CACHE = "/dial.json";
constexpr const char *TEMP = "/dial.tmp";
using Guard = std::lock_guard<std::mutex>;
bool catalog(JsonArrayConst rows, int selected, std::vector<BaristaItem> &out) {
    if (rows.isNull() || rows.size() > MAX_ITEMS || selected < 0)
        return false;
    bool found = selected == 0;
    for (JsonObjectConst row : rows) {
        int id = row["id"] | 0;
        String name = row["name"] | "";
        name.trim();
        if (id <= 0 || name.isEmpty() || name.length() > 64)
            return false;
        for (const auto &existing : out)
            if (existing.id == id)
                return false;
        out.push_back({id, name});
        found |= id == selected;
    }
    return found;
}
} // namespace

void BaristaPlugin::setup(Controller *c, PluginManager *manager) {
    controller = c;
    boot = esp_random();
    if (LittleFS.exists(CACHE)) {
        File f = LittleFS.open(CACHE, FILE_READ);
        JsonDocument saved(&psramAllocator);
        if (f && f.size() <= 32768 && !deserializeJson(saved, f)) {
            Guard guard(lock);
            accept(saved.as<JsonVariantConst>(), true);
        }
    }
    manager->on("webui:server:register", [this](const Event &e) { routes(e.getPointer<AsyncWebServer>("server")); });
    manager->on("controller:mode:change", [this](const Event &e) {
        if (e.getInt("value") == MODE_STANDBY) {
            Guard guard(lock);
            next = {};
            oneShot = false;
        }
    });
}

bool BaristaPlugin::busy() {
    return !controller || controller->isActive() || controller->getMode() == MODE_STEAM;
}

void BaristaPlugin::routes(AsyncWebServer *server) {
    if (!server)
        return;
    server->on("/api/dial", HTTP_GET, [this](AsyncWebServerRequest *req) {
        JsonDocument reply(&psramAllocator);
        bool blocked = busy();
        {
            Guard guard(lock);
            reply["boot"] = boot;
            reply["beans"] = beans.size();
            reply["baskets"] = baskets.size();
            reply["bean"] = defaults.bean;
            reply["basket"] = defaults.basket;
            reply["pending"] = outbox.size();
            if (blocked || written != revision) {
                reply["busy"] = true;
                reply["edits"].to<JsonArray>();
            } else {
                describe(reply, false);
            }
        }
        String body;
        serializeJson(reply, body);
        req->send(200, "application/json", body);
    });
    auto receive = [this](AsyncWebServerRequest *req, JsonVariantConst data) {
        if (busy()) {
            req->send(409, "application/json", "{\"busy\":true}");
            return;
        }
        bool valid;
        {
            Guard guard(lock);
            valid = accept(data, false);
        }
        req->send(valid ? 200 : 400, "application/json", valid ? "{\"ok\":true}" : "{\"ok\":false}");
    };
#ifdef GAGGIMATE_SIM
    server->on("/api/dial", HTTP_POST, [receive](AsyncWebServerRequest *req) {
        JsonDocument data(&psramAllocator);
        if (req->_body.size() > 8192 || deserializeJson(data, req->_body.c_str()))
            return req->send(400);
        receive(req, data.as<JsonVariantConst>());
    });
#else
    server->on("/api/dial", HTTP_POST, [receive](AsyncWebServerRequest *req, JsonVariant &data) { receive(req, data); })
        .setMaxContentLength(8192);
#endif
}

void BaristaPlugin::describe(JsonDocument &doc, bool storage) {
    if (storage) {
        doc["bean"] = defaults.bean;
        doc["basket"] = defaults.basket;
        auto list = [&](const char *key, const std::vector<BaristaItem> &values) {
            JsonArray rows = doc[key].to<JsonArray>();
            for (const auto &item : values) {
                auto row = rows.add<JsonObject>();
                row["id"] = item.id;
                row["name"] = item.name;
            }
        };
        list("beans", beans);
        list("baskets", baskets);
    }
    auto rows = doc["edits"].to<JsonArray>();
    for (const auto &edit : outbox) {
        if (!storage && (!edit.ready || edit.notes))
            continue;
        auto row = rows.add<JsonObject>();
        row["key"] = edit.key;
        if (edit.shot) {
            row["shot"] = edit.shot;
            row["ts"] = edit.ts;
        }
        if (edit.bean >= 0)
            row["bean"] = edit.bean;
        if (edit.basket >= 0)
            row["basket"] = edit.basket;
        if (edit.rating >= 0)
            row["rating"] = edit.rating;
        if (edit.steam >= 0) {
            row["milk"] = true;
            row["steam"] = edit.steam;
        }
        if (edit.remember)
            row["remember"] = true;
        if (storage && edit.notes)
            row["notes"] = true;
    }
}

bool BaristaPlugin::accept(JsonVariantConst data, bool restore) {
    std::vector<BaristaItem> coffee, hardware;
    int bean = data["bean"] | -1, basket = data["basket"] | -1;
    if (!catalog(data["beans"], bean, coffee) || !catalog(data["baskets"], basket, hardware))
        return false;
    if (restore) {
        for (JsonObjectConst row : data["edits"].as<JsonArrayConst>()) {
            Edit edit{row["key"].as<String>(), row["shot"] | 0u, row["ts"] | 0u};
            edit.bean = row["bean"] | -1;
            edit.basket = row["basket"] | -1;
            edit.rating = row["rating"] | -1;
            edit.steam = row["steam"] | -1;
            edit.remember = row["remember"] | false;
            edit.notes = row["notes"] | false;
            if (outbox.size() < MAX_PENDING && edit.key.length())
                outbox.push_back(edit);
        }
    } else {
        auto acks = data["ack"].as<JsonArrayConst>();
        if (acks.isNull() || acks.size() > MAX_PENDING)
            return false;
        outbox.erase(std::remove_if(outbox.begin(), outbox.end(), [&](const Edit &edit) {
            for (JsonVariantConst key : acks)
                if (edit.ready && !edit.notes && key == edit.key)
                    return true;
            return false;
        }), outbox.end());
        ++revision;
    }
    // A delayed hub reply must not undo a default still waiting to be acknowledged.
    for (const auto &edit : outbox)
        if (edit.remember) {
            bean = edit.bean;
            basket = edit.basket;
        }
    beans = std::move(coffee);
    baskets = std::move(hardware);
    defaults.bean = bean;
    defaults.basket = basket;
    return true;
}

BaristaChoice BaristaPlugin::setupChoice() {
    Guard guard(lock);
    auto choice = oneShot ? next : defaults;
    choice.milk = next.milk;
    choice.seconds = next.seconds;
    return choice;
}
bool BaristaPlugin::hasNext() {
    Guard guard(lock);
    return oneShot;
}
uint32_t BaristaPlugin::shotId() {
    Guard guard(lock);
    return current;
}
BaristaChoice BaristaPlugin::shotChoice() {
    Guard guard(lock);
    return shot;
}
std::vector<BaristaItem> BaristaPlugin::items(bool coffee) {
    Guard guard(lock);
    return coffee ? beans : baskets;
}
String BaristaPlugin::lookup(bool coffee, int id) {
    for (const auto &item : coffee ? beans : baskets)
        if (item.id == id)
            return item.name;
    return "";
}
String BaristaPlugin::name(bool coffee, int id) {
    Guard guard(lock);
    return lookup(coffee, id);
}

bool BaristaPlugin::queue(Edit edit) {
    if (outbox.size() >= MAX_PENDING)
        return false;
    edit.key = String(boot, HEX) + "-" + String(++serial, HEX);
    edit.ready = !edit.shot || finalized;
    edit.notes = edit.shot != 0;
    outbox.push_back(edit);
    ++revision;
    return true;
}

bool BaristaPlugin::saveSetup(BaristaChoice choice, bool makeDefault) {
    Guard guard(lock);
    if (!makeDefault && outbox.size() >= MAX_PENDING)
        return false;
    if (makeDefault && (choice.bean != defaults.bean || choice.basket != defaults.basket)) {
        Edit edit{"", 0, 0};
        edit.bean = choice.bean;
        edit.basket = choice.basket;
        edit.remember = true;
        if (!queue(edit))
            return false;
        defaults.bean = choice.bean;
        defaults.basket = choice.basket;
    }
    oneShot = !makeDefault;
    next.bean = choice.bean;
    next.basket = choice.basket;
    return true;
}

void BaristaPlugin::beginShot(uint32_t id) {
    Guard guard(lock);
    current = id;
    finalized = false;
    epoch = 0;
    shot = oneShot ? next : defaults;
    shot.milk = next.milk;
    shot.seconds = next.seconds;
    // A local default can predate the hub's effective date, particularly after an outage.
    // Pin that pair on every affected shot until the hub acknowledges the default.
    const bool pin = oneShot || std::any_of(outbox.begin(), outbox.end(), [](const Edit &e) { return e.remember; });
    if (id && (pin || shot.milk)) {
        Edit edit{"", id, 0};
        if (pin) {
            edit.bean = shot.bean;
            edit.basket = shot.basket;
        }
        if (shot.milk)
            edit.steam = shot.seconds;
        if (!queue(edit))
            ESP_LOGW("Dial", "Offline queue full; unable to attach temporary setup");
    }
    next = {};
    oneShot = false;
}

void BaristaPlugin::openLog(uint32_t id, uint32_t timestamp) {
    Guard guard(lock);
    if (id != current)
        return;
    epoch = timestamp;
    for (auto &edit : outbox)
        if (edit.shot == id && !edit.ready)
            edit.ts = epoch;
}

void BaristaPlugin::finalize(uint32_t id, bool saved) {
    Guard guard(lock);
    if (current != id)
        return;
    finalized = saved;
    if (!saved)
        current = 0;
    for (auto it = outbox.begin(); it != outbox.end();) {
        if (it->shot == id && !it->ready) {
            ++revision;
            if (!saved) {
                it = outbox.erase(it);
                continue;
            }
            it->ready = true;
        }
        ++it;
    }
}

bool BaristaPlugin::review(uint32_t id, BaristaChoice choice, bool makeDefault) {
    Guard guard(lock);
    if (!id || id != current || choice.rating < 0 || choice.rating > 5)
        return false;
    Edit edit{"", id, epoch};
    if (choice.bean != shot.bean || makeDefault)
        edit.bean = choice.bean;
    if (choice.basket != shot.basket || makeDefault)
        edit.basket = choice.basket;
    if (choice.rating != shot.rating)
        edit.rating = choice.rating;
    edit.remember = makeDefault;
    if (edit.bean < 0 && edit.basket < 0 && edit.rating < 0)
        return true;
    if (!queue(edit))
        return false;
    shot.bean = choice.bean;
    shot.basket = choice.basket;
    shot.rating = choice.rating;
    if (makeDefault) {
        defaults.bean = choice.bean;
        defaults.basket = choice.basket;
    }
    return true;
}

bool BaristaPlugin::milk(uint32_t id, int seconds) {
    Guard guard(lock);
    if (!id) {
        if (seconds >= 0 && outbox.size() >= MAX_PENDING)
            return false;
        next.milk = seconds >= 0;
        next.seconds = next.milk ? seconds : 0;
        return true;
    }
    if (id != current || seconds < 0)
        return false;
    Edit edit{"", id, epoch};
    edit.steam = seconds;
    if (!queue(edit))
        return false;
    shot.milk = true;
    shot.seconds = seconds;
    return true;
}

// The history task already serializes finalization and idle work. Keep all flash accesses
// outside the state lock and publish only edits that have reached stable storage.
void BaristaPlugin::service() {
    static uint32_t retry = 0;
    if (retry && int32_t(millis() - retry) < 0)
        return;
    retry = 0;
    uint32_t snapshot = 0;
    JsonDocument state(&psramAllocator);
    Edit local{};
    String coffee, hardware;
    {
        Guard guard(lock);
        if (revision != written) {
            snapshot = revision;
            describe(state, true);
        } else {
            for (const auto &edit : outbox)
                if (edit.notes && edit.ready) {
                    local = edit;
                    coffee = lookup(true, edit.bean);
                    hardware = lookup(false, edit.basket);
                    break;
                }
        }
    }
    if (snapshot) {
        const size_t count = measureJson(state);
        String buffer;
        if (!state.overflowed() && count < 32768 && serializeJson(state, buffer) == count) {
            File f = LittleFS.open(TEMP, FILE_WRITE);
            bool ok = f && f.print(buffer) == count;
            f.close();
            if (ok && LittleFS.rename(TEMP, CACHE)) {
                Guard guard(lock);
                written = snapshot;
                return;
            }
        }
        retry = millis() + 5000;
        ESP_LOGE("Dial", "Cannot persist dial queue");
        return;
    }
    if (local.key.isEmpty())
        return;
    JsonDocument patch(&psramAllocator);
    if (local.bean >= 0 && (!local.bean || coffee.length()))
        patch["beanType"] = coffee;
    if (local.basket >= 0 && (!local.basket || hardware.length()))
        patch["basket"] = hardware;
    if (local.rating >= 0)
        patch["rating"] = local.rating;
    if (local.steam >= 0) {
        patch["drinkType"] = "milk";
        patch["steamSeconds"] = local.steam;
    }
    if (!ShotHistory.mergeDialNotes(local.shot, local.ts, patch)) {
        retry = millis() + 3000;
        return;
    }
    Guard guard(lock);
    for (auto &edit : outbox)
        if (edit.key == local.key) {
            edit.notes = false;
            ++revision;
            break;
        }
}
