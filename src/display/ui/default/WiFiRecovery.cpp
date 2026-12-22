#include "WiFiRecovery.h"
#include "dial/Canvas.h"
#include <display/core/Controller.h>
#include <display/ui/default/eez/screens.h>

namespace WiFiRecovery {
namespace {
using State = Controller::WifiSetup;
constexpr uint32_t ink = Dial::black, slate = Dial::panel, blue = Dial::blue, gold = Dial::amber, pale = Dial::silver;
constexpr int buttonHeight = 54;
constexpr int mainActionY = 119, secondaryActionY = 181;
lv_obj_t *panel = nullptr;
bool manual = false;
bool refresh = false;
bool closing = false;
State lastState{};
uint32_t lastIp = 0;
unsigned long nextCheck = 0;

void clicked(lv_event_t *event) { open(static_cast<Controller *>(lv_event_get_user_data(event))); }

void bindShortcut(lv_obj_t *obj, Controller *controller) {
    if (!obj || lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE))
        return;
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(obj, 6);
    lv_obj_add_event_cb(obj, clicked, LV_EVENT_CLICKED, controller);
}

void text(const char *value, int y, const lv_font_t *font, uint32_t color, int width = 340) {
    lv_obj_t *label = lv_label_create(panel);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(label, width);
    lv_label_set_text(label, value);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, y);
}

void button(const char *name, int y, lv_event_cb_t action, Controller *controller, bool primary = false) {
    lv_obj_t *btn = lv_btn_create(panel);
    lv_obj_remove_style_all(btn);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    // Use the wide middle chord for the main action and fit the
    // secondary control inside the lower arc.
    const int buttonWidth = y >= 180 ? 218 : y >= 150 ? 248 : y >= 100 ? 318 : 380;
    lv_obj_set_size(btn, buttonWidth, buttonHeight);
    lv_obj_align(btn, LV_ALIGN_CENTER, 0, y);
    lv_obj_set_style_radius(btn, buttonHeight / 2, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(primary ? Dial::midnight : slate), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_set_style_text_color(btn, lv_color_hex(pale), 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(primary ? Dial::cobalt : Dial::edge), 0);
    lv_obj_set_style_border_width(btn, primary ? 2 : 1, 0);
    lv_obj_set_style_text_font(btn, &dial_body, 0);
    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, name);
    lv_obj_center(label);
    lv_obj_add_event_cb(btn, action, LV_EVENT_CLICKED, controller);
}

void back(lv_event_t *) { closing = true; }

void draw(Controller *controller, State state, uint32_t ip) {
    lv_obj_clean(panel);
    const bool offline = state == State::Station || state == State::StartFailed;
    if (state == State::Requested || state == State::Testing || state == State::Queued || state == State::Saved) {
        text(state == State::Saved ? LV_SYMBOL_OK : LV_SYMBOL_REFRESH, -112, &lv_font_montserrat_34, blue);
        text(state == State::Saved       ? "Wi-Fi connected"
             : state == State::Requested ? "Starting hotspot"
                                         : "Checking Wi-Fi",
             -51, &dial_title, 0xffffff);
        text(state == State::Saved ? "Return your phone to home Wi-Fi." : "Keep this screen open.", 6, &dial_body, pale, 275);
    } else if (offline && !ip) {
        text(LV_SYMBOL_WIFI, -133, &lv_font_montserrat_34, gold);
        text("Wi-Fi offline", -75, &dial_title, 0xffffff);
        text(state == State::StartFailed ? "Could not start. Try again." : "Set up Wi-Fi with your phone.", -30, &dial_body,
             pale);
        button(
            "Start hotspot", 46,
            [](lv_event_t *e) { static_cast<Controller *>(lv_event_get_user_data(e))->requestWifiHotspot(); }, controller, true);
    } else {
        const bool hotspot = !offline;
        text(!hotspot                 ? "Open machine"
             : state == State::Failed ? "Retry on phone"
                                      : "Join GaggiMate",
             hotspot ? -185 : -182, &dial_title, state == State::Failed ? gold : blue);
        if (hotspot && manual) {
            text("Wi-Fi network", -118, &dial_body, pale);
            text("GaggiMate", -86, &dial_title, 0xffffff);
            text("Hotspot password", -38, &dial_body, pale);
            const String password = controller->getSettings().getWifiApPassword();
            text(password.c_str(), 11, password.length() <= 20 ? &dial_title : &dial_caption, 0xffffff, 370);
        } else {
            lv_obj_t *qr = lv_qrcode_create(panel, hotspot ? 176 : 208, lv_color_black(), lv_color_white());
            if (qr) {
                lv_obj_set_style_outline_width(qr, 17, 0);
                lv_obj_set_style_outline_color(qr, lv_color_white(), 0);
                lv_obj_align(qr, LV_ALIGN_CENTER, 0, hotspot ? -54 : -27);
                const String value = qrContent(controller, hotspot);
                if (!value.isEmpty())
                    lv_qrcode_update(qr, value.c_str(), value.length());
            }
        }
        text(hotspot ? "Then open 4.4.4.1" : WiFi.localIP().toString().c_str(), hotspot ? 71 : 118, &dial_body, pale);
        if (hotspot) {
            button(
                manual ? "Show QR code" : "Join manually", mainActionY,
                [](lv_event_t *) {
                    manual = !manual;
                    refresh = true;
                },
                controller, true);
            if (!controller->getSettings().getWifiSsid().isEmpty()) {
                button(
                    "Cancel setup", secondaryActionY,
                    [](lv_event_t *e) {
                        static_cast<Controller *>(lv_event_get_user_data(e))->cancelWifiSetup();
                        closing = true;
                    },
                    controller);
                return;
            }
        }
    }
    const int backY = state == State::Hotspot || state == State::Failed ? secondaryActionY : offline && ip ? 172 : 110;
    button("Back", backY, back, controller);
}
} // namespace

String qrContent(Controller *controller, bool hotspot) {
    if (!hotspot)
        return WiFi.status() == WL_CONNECTED ? "http://" + WiFi.localIP().toString() + "/" : String();
    const String password = controller->getSettings().getWifiApPassword();
    String escaped;
    escaped.reserve(password.length() + 4);
    for (size_t i = 0; i < password.length(); ++i) {
        const char c = password[i];
        if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"')
            escaped += '\\';
        escaped += c;
    }
    return "WIFI:S:GaggiMate;T:WPA;P:" + escaped + ";;";
}

void open(Controller *controller) {
    if (panel || !controller->wifiSetupAllowed())
        return;
    panel = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, LV_PCT(100), LV_PCT(100));
    lv_obj_center(panel);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(ink), 0);
    lv_obj_add_event_cb(panel, [](lv_event_t *) { panel = nullptr; }, LV_EVENT_DELETE, nullptr);
    manual = closing = false;
    refresh = true;
}

bool showing() { return panel != nullptr; }

void tick(Controller *controller) {
    if (objects.info_screen && lv_scr_act() == objects.info_screen) {
        if (objects.obj20 && !lv_obj_has_flag(objects.obj20, LV_OBJ_FLAG_CLICKABLE))
            lv_label_set_text_static(objects.obj20, LV_SYMBOL_WIFI " Wi-Fi setup " LV_SYMBOL_RIGHT);
        bindShortcut(objects.obj20, controller);
        bindShortcut(objects.obj21, controller);
        bindShortcut(objects.qrcode, controller);
    }
    if (!panel)
        return;
    if (closing || lv_obj_get_parent(panel) != lv_scr_act() || !controller->wifiSetupAllowed()) {
        lv_obj_del(panel);
        return;
    }
    const unsigned long now = millis();
    if (!refresh && static_cast<int32_t>(now - nextCheck) < 0)
        return;
    nextCheck = now + 250;
    const State state = controller->wifiSetup();
    const uint32_t ip = WiFi.status() == WL_CONNECTED ? static_cast<uint32_t>(WiFi.localIP()) : 0;
    if (refresh || state != lastState || ip != lastIp) {
        lastState = state;
        lastIp = ip;
        refresh = false;
        draw(controller, state, ip);
    }
}
} // namespace WiFiRecovery
