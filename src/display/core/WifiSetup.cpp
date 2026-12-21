#include "Controller.h"
#include <display/config.h>
#include <display/core/constants.h>
#include <esp_log.h>

bool Controller::wifiSetupAllowed() const {
    const int mode = getMode();
    return (mode == MODE_BREW || mode == MODE_STANDBY) && !isActive() && !isAutotuning() && !isUpdating();
}

void Controller::requestWifiHotspot() {
    if (!wifiSetupAllowed() || WiFi.status() == WL_CONNECTED)
        return;
    const WifiSetup state = wifiSetup();
    if (state == WifiSetup::Station || state == WifiSetup::StartFailed)
        wifiSetupState = WifiSetup::Requested;
}

bool Controller::startWifiHotspot() {
    const String pass = settings.getWifiApPassword();
    WiFi.setAutoReconnect(false);
    if (pass.length() < WIFI_AP_PASSWORD_MIN_LENGTH || pass.length() > 63 ||
        !WiFi.mode(WIFI_AP_STA) || !WiFi.softAPConfig(WIFI_AP_IP, WIFI_AP_IP, WIFI_SUBNET_MASK) ||
        !WiFi.softAP(WIFI_AP_SSID, pass.c_str())) {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        wifiSetupState = WifiSetup::StartFailed;
        return false;
    }
    WiFi.setTxPower(WIFI_POWER_19_5dBm);
    isApConnection = true;
    wifiSetupState = WifiSetup::Hotspot;
    ESP_LOGI("WiFi", "Setup hotspot active at http://4.4.4.1/");
#ifdef GAGGIMATE_HEADLESS
    // Headless boards have no QR display. Preserve their serial provisioning route.
    ESP_LOGI("WiFi", "Setup password: %s", pass.c_str());
#endif
    return true;
}

bool Controller::tryWifi(const String &ssid, const String &password) {
    if (ssid.isEmpty() || ssid.length() > 32 || password.length() < 8 || password.length() > 63 ||
        strlen(ssid.c_str()) != ssid.length() || strlen(password.c_str()) != password.length() || !wifiSetupAllowed())
        return false;

    std::lock_guard<std::mutex> lock(wifiSetupMutex);
    if (wifiSetup() != WifiSetup::Hotspot && wifiSetup() != WifiSetup::Failed)
        return false;
    trialSsid = ssid;
    trialPassword = password;
    wifiSetupState = WifiSetup::Queued;
    return true;
}

void Controller::loopWifiSetup() {
    const WifiSetup state = wifiSetup();
    if (state == WifiSetup::Station || state == WifiSetup::StartFailed)
        return;

    if (state == WifiSetup::Requested) {
        if (!wifiSetupAllowed() || WiFi.status() == WL_CONNECTED || wifiCancelRequested.exchange(false)) {
            wifiSetupState = WifiSetup::Station;
            return;
        }
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(false);
        if (startWifiHotspot())
            pluginManager->trigger("controller:wifi:connect", "AP", 1);
        return;
    }

    // A shot, steam assist, refill or update takes priority. Do not change radio mode during it.
    if (!wifiSetupAllowed())
        return;

    const unsigned long now = millis();
    const bool saved = state == WifiSetup::Saved;
    const bool cancel = wifiCancelRequested.exchange(false);
    if (cancel || (saved && now - wifiVerifiedAt >= 4500)) {
        {
            std::lock_guard<std::mutex> lock(wifiSetupMutex);
            wifiSetupState = WifiSetup::Station;
            trialSsid = "";
            trialPassword = "";
        }
        if (!saved)
            WiFi.disconnect(false, true);
        if (!WiFi.mode(WIFI_STA)) {
            wifiSetupState = saved ? WifiSetup::Saved : WifiSetup::Failed;
            return;
        }
        isApConnection = false;
        WiFi.setAutoReconnect(true);
        pluginManager->trigger("controller:wifi:hotspot-closed");
        if (saved && WiFi.status() == WL_CONNECTED) {
            wifiConnectedPending = true;
        } else if (!settings.getWifiSsid().isEmpty() && !settings.getWifiPassword().isEmpty()) {
            WiFi.begin(settings.getWifiSsid(), settings.getWifiPassword());
        }
        return;
    }
    if (state == WifiSetup::Queued) {
        wifiVerifiedAt = 0;
        wifiTrialStart = now;
        wifiSetupState = WifiSetup::Testing;
        WiFi.begin(trialSsid, trialPassword);
        return;
    }
    if (state != WifiSetup::Testing)
        return;

    // A matching association plus a stable lease is required. A bad passphrase never replaces the old network.
    bool valid = WiFi.status() == WL_CONNECTED;
#ifndef GAGGIMATE_SIM
    valid = valid && WiFi.SSID() == trialSsid && static_cast<uint32_t>(WiFi.localIP()) != 0;
#endif
    if (valid && !wifiVerifiedAt)
        wifiVerifiedAt = now;
    if (!valid)
        wifiVerifiedAt = 0;
    if (wifiVerifiedAt && now - wifiVerifiedAt >= 1500) {
        const String previousSsid = settings.getWifiSsid();
        const String previousPassword = settings.getWifiPassword();
        settings.setWifiSsid(trialSsid);
        settings.setWifiPassword(trialPassword);
        if (settings.save(true)) {
            trialSsid = "";
            trialPassword = "";
            wifiVerifiedAt = now;
            wifiSetupState = WifiSetup::Saved;
            pluginManager->trigger("controller:wifi:recovered");
            return;
        }
        settings.setWifiSsid(previousSsid);
        settings.setWifiPassword(previousPassword);
        settings.save(true);
    } else if (now - wifiTrialStart < 22000) {
        return;
    }
    WiFi.disconnect(false, true);
    trialSsid = "";
    trialPassword = "";
    wifiSetupState = WifiSetup::Failed;
}
