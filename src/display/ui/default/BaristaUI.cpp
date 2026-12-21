#include "BaristaUI.h"
#include "B2Gauges.h"
#include "DefaultUI.h"
#include "ShotTrace.h"
#include "WiFiRecovery.h"
#include "eez/actions.h"
#include "eez/images.h"
#include "eez/screens.h"
#include <WiFi.h>
#include <display/core/Controller.h>
#include <display/core/process/BrewProcess.h>
#include <display/plugins/BLEScalePlugin.h>
#include <display/plugins/Barista.h>

LV_FONT_DECLARE(b2_numerals)
LV_FONT_DECLARE(b2_latin_18)
LV_FONT_DECLARE(b2_latin_20)
LV_FONT_DECLARE(b2_latin_24)

namespace BaristaUI {
namespace {
enum class View { None, Brew, Running, Finished, Steam, Setup, Review, Picker, Milk, Recap };
enum Key {
    NoKey,
    Setup,
    Wifi,
    Menu,
    Play,
    Stop,
    Profiles,
    Adjust,
    Target,
    Down,
    Up,
    Rate,
    Dismiss,
    Stars,
    Bean,
    Basket,
    Keep,
    Save,
    Back,
    Prev,
    Next,
    Choose,
    Clock,
    Reset,
    Done,
    Pair,
    Skip,
    Undo,
    One,
    Two,
    Three,
    Four,
    Five,
    KeyCount
};
constexpr uint32_t ink = 0, slate = 0x1c1d21, pale = 0xf1f3f9, silver = 0xeceef2, amber = 0xffac32;
constexpr uint32_t blue = 0x46a4ff, navy = 0x061831, red = 0xff4137, wine = 0x30090c, muted = 0xc1c5ce;
struct Widget {
    lv_obj_t *box = nullptr;
    lv_obj_t *label = nullptr;
};

// Every object is a child of the EEZ screen. LVGL destroys the whole tree
// on navigation, so invalidate the handles on LV_EVENT_DELETE.
Controller *machine;
View view = View::None;
View painted = View::None;
int epoch = 0;
Key focus = NoKey;
bool chartMode = false;
lv_obj_t *layer = nullptr;
Widget keys[KeyCount];
lv_obj_t *badge = nullptr, *hint = nullptr, *clockLabel = nullptr;
uint32_t lastRefresh = 0;
bool dirty = true;
bool error = false;
bool setup = false, remember = false, choosingBean = false;
BaristaChoice draft;
std::vector<BaristaItem> choices;
int indexInList = 0;
uint32_t steamShot = 0, pinnedShot = 0;
bool linkedSteam = false;
bool timing = false;
uint32_t elapsed = 0, since = 0;
String measured;
bool returnToResult = false;
bool recap = false;
int lastBattery = -3, lastHeat = -2, lastBar = -2;
lv_obj_t *scale = nullptr, *detail = nullptr, *tempLabel = nullptr, *barLabel = nullptr, *unit = nullptr;
ShotTrace trace;
bool weighed = false;

void act(Key k);
int wrap(int v, int count) { return (v % count + count) % count; }

void selectView(View next, Key key = NoKey) {
    if (next != view) {
        ++epoch;
        view = next;
        error = false;
    }
    focus = key;
    dirty = true;
}

void text(lv_obj_t *obj, const String &value) {
    if (obj && strcmp(lv_label_get_text(obj), value.c_str()) != 0)
        lv_label_set_text(obj, value.c_str());
}

// The built-in fonts only cover ASCII, degree, bullet and the control icons.
// Extend them locally so catalogue names survive the round trip unchanged.
lv_font_t withLatin(lv_font_t base, const lv_font_t *extra) {
    base.fallback = extra;
    return base;
}

const lv_font_t *catalogueFont(const lv_font_t *font) {
    static const auto small = withLatin(lv_font_montserrat_18, &b2_latin_18);
    static const auto medium = withLatin(lv_font_montserrat_20, &b2_latin_20);
    static const auto large = withLatin(lv_font_montserrat_24, &b2_latin_24);
    if (font == &lv_font_montserrat_18)
        return &small;
    if (font == &lv_font_montserrat_20)
        return &medium;
    if (font == &lv_font_montserrat_24)
        return &large;
    return font;
}

lv_obj_t *label(lv_obj_t *parent, const char *value, int x, int y, int width, const lv_font_t *font, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, catalogueFont(font), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, width);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_height(l, lv_font_get_line_height(font) + 3);
    lv_label_set_text(l, value);
    lv_obj_align(l, LV_ALIGN_CENTER, x, y);
    return l;
}

void onClick(lv_event_t *e) {
    if (painted != view || machine->getUI()->dialOwnsTouch() || machine->getUI()->isBrewConfirmVisible() ||
        WiFiRecovery::showing() || !machine->isReady() || !machine->getClientController()->isConnected())
        return;
    act(static_cast<Key>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))));
}

// A small set of stroked icons avoids extra fonts and image buffers on the display.
void ornament(lv_event_t *event) {
    auto *obj = lv_event_get_target(event);
    auto *ctx = lv_event_get_draw_ctx(event);
    const auto key = static_cast<Key>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    lv_area_t bounds;
    lv_obj_get_coords(obj, &bounds);
    const int cx = bounds.x1 + lv_area_get_width(&bounds) / 2;
    const int cy = bounds.y1 + lv_area_get_height(&bounds) / 2;
    lv_draw_line_dsc_t pen;
    lv_draw_line_dsc_init(&pen);
    pen.width = 2;
    pen.round_start = pen.round_end = true;
    pen.color = lv_color_hex(silver);
    auto stroke = [&](int x, int y, std::initializer_list<lv_point_t> path) {
        lv_point_t a{};
        bool start = true;
        for (auto p : path) {
            p.x += x;
            p.y += y;
            if (!start)
                lv_draw_line(ctx, &pen, &a, &p);
            start = false;
            a = p;
        }
    };
    if (key >= One && key <= Five) {
        const bool filled = key - One < draft.rating;
        pen.color = lv_color_hex(filled ? 0xffbe53 : 0x464951);
        constexpr lv_point_t star[] = {{0, -17}, {5, -6},   {17, -5}, {8, 4},    {10, 16},
                                       {0, 10},  {-10, 16}, {-8, 4},  {-17, -5}, {-5, -6}};
        lv_draw_rect_dsc_t fill;
        lv_draw_rect_dsc_init(&fill);
        fill.bg_color = pen.color;
        lv_point_t points[10];
        for (int n = 0; n < 10; ++n) {
            points[n] = star[n];
            points[n].x += cx;
            points[n].y += cy;
        }
        for (int n = 0; n < 10; ++n) {
            lv_point_t triangle[] = {points[n], points[(n + 1) % 10], {lv_coord_t(cx), lv_coord_t(cy)}};
            if (filled) {
                lv_draw_triangle(ctx, &fill, triangle);
                lv_draw_line(ctx, &pen, &triangle[0], &triangle[2]);
            }
            lv_draw_line(ctx, &pen, &triangle[0], &triangle[1]);
        }
        return;
    }
    if (key == Keep) {
        const int x = bounds.x2 - 37;
        lv_draw_rect_dsc_t fill;
        lv_draw_rect_dsc_init(&fill);
        fill.radius = LV_RADIUS_CIRCLE;
        auto pill = [&](int center, int halfWidth, int halfHeight, uint32_t color) {
            lv_area_t area{lv_coord_t(center - halfWidth), lv_coord_t(cy - halfHeight), lv_coord_t(center + halfWidth),
                           lv_coord_t(cy + halfHeight)};
            fill.bg_color = lv_color_hex(color);
            lv_draw_rect(ctx, &fill, &area);
        };
        pill(x, 22, 12, remember ? blue : 0x42454e);
        pill(x + (remember ? 10 : -10), 8, 8, 0xffffff);
        return;
    }
    const int x = bounds.x1 + 25;
    if (key == Basket) {
        stroke(x, cy, {{-12, -7}, {12, -7}});
        stroke(x, cy, {{-10, -7}, {-7, 8}, {7, 8}, {10, -7}});
        stroke(x, cy, {{-8, -2}, {8, -2}});
        for (int n : {-4, 0, 4})
            stroke(x + n, cy, {{0, 3}, {0, 4}});
    } else if (key == Bean || key == Setup) {
        stroke(x, cy,
               {{-9, 7}, {-10, 3}, {-8, -3}, {-4, -8}, {2, -10}, {7, -9}, {10, -5}, {10, 0}, {7, 5}, {2, 9}, {-4, 10}, {-9, 7}});
        stroke(x, cy, {{-8, 8}, {-3, 5}, {0, 1}, {1, -4}, {6, -9}});
    } else if (key == Menu || key == Stop) {
        lv_draw_rect_dsc_t fill;
        lv_draw_rect_dsc_init(&fill);
        fill.bg_color = lv_color_hex(key == Menu ? pale : red);
        fill.radius = key == Menu ? 2 : 4;
        auto square = [&](int x, int y, int r) {
            lv_area_t box{lv_coord_t(x - r), lv_coord_t(y - r), lv_coord_t(x + r), lv_coord_t(y + r)};
            lv_draw_rect(ctx, &fill, &box);
        };
        if (key == Menu) {
            for (int i : {-6, 6})
                for (int j : {-6, 6})
                    square(cx + i, cy + j, 4);
        } else {
            square(cx - 48, cy, 10);
        }
        return;
    } else if (key == Rate) {
        pen.color = lv_color_hex(ink);
        stroke(cx - 34, cy,
               {{0, -10}, {3, -3}, {10, -2}, {5, 3}, {6, 10}, {0, 6}, {-6, 10}, {-5, 3}, {-10, -2}, {-3, -3}, {0, -10}});
        return;
    }
    pen.color = lv_color_hex(muted);
    stroke(bounds.x2 - 21, cy, {{-2, -5}, {3, 0}, {-2, 5}});
}

void button(Key key, const char *value, int x, int y, int w, int h = 52, uint32_t bg = slate, uint32_t fg = pale) {
    auto *obj = lv_btn_create(layer);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    const bool row = key == Bean || key == Basket || key == Setup;
    const bool star = key >= One && key <= Five;
    const bool toggle = key == Keep;
    const bool outlined = bg == navy || bg == wine;
    const bool symbol = outlined || key == Rate;
    lv_obj_set_size(obj, w, h);
    lv_obj_align(obj, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_radius(obj, row || toggle ? 16 : h / 2, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(obj, star || toggle ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_60, LV_STATE_PRESSED);
    if (bg == slate || outlined) {
        lv_obj_set_style_border_width(obj, outlined ? 2 : 1, 0);
        lv_obj_set_style_border_color(obj, lv_color_hex(outlined ? (bg == navy ? blue : red) : 0x393b44), 0);
    }
    lv_obj_set_style_outline_color(obj, lv_color_hex(blue), 0);
    lv_obj_set_style_outline_pad(obj, 2, 0);
    const auto id = reinterpret_cast<void *>(static_cast<uintptr_t>(key));
    lv_obj_add_flag(obj, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(obj, onClick, key == Play || key == Target ? LV_EVENT_SHORT_CLICKED : LV_EVENT_CLICKED, id);
    if (row || star || toggle || key == Menu || key == Stop || key == Rate)
        lv_obj_add_event_cb(obj, ornament, LV_EVENT_DRAW_MAIN_END, id);
    keys[key].box = obj;
    if (star || key == Menu)
        return;
    if (key == Play || key == Done)
        label(obj, key == Play ? LV_SYMBOL_PLAY : LV_SYMBOL_OK, key == Play ? -43 : -34, 0, 32, &lv_font_montserrat_20, blue);
    const auto font = key == Clock                                    ? &b2_numerals
                      : key == Setup                                  ? &lv_font_montserrat_18
                      : key == Play || key == Stop || key == Profiles ? &lv_font_montserrat_24
                      : h <= 48 || toggle                             ? &lv_font_montserrat_18
                                                                      : &lv_font_montserrat_20;
    auto *caption = label(obj, value,
                          symbol   ? 16
                          : row    ? 3
                          : toggle ? -21
                                   : 0,
                          0,
                          w - (row      ? 87
                               : toggle ? 80
                               : symbol ? 40
                                        : 12),
                          font, fg);
    if (row || toggle)
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_LEFT, 0);
    keys[key].label = caption;
}

void makeBadge(bool menu = false) {
    const int x = menu ? -77 : -40;
    scale = lv_img_create(layer);
    lv_img_set_src(scale, &img_equality_40x40);
    lv_img_set_zoom(scale, 180);
    lv_obj_set_style_img_recolor(scale, lv_color_hex(pale), 0);
    lv_obj_set_style_img_recolor_opa(scale, LV_OPA_COVER, 0);
    lv_obj_align(scale, LV_ALIGN_CENTER, x, -176);
    badge = label(layer, "", x + 41, -176, 48, &lv_font_montserrat_24, pale);
    button(Wifi, LV_SYMBOL_WIFI, x + 99, -176, 48, 46, ink, muted);
    if (menu)
        button(Menu, "", 77, -176, 44, 44);
    else
        lv_obj_clear_flag(keys[Wifi].box, LV_OBJ_FLAG_CLICKABLE);
    lastBattery = -3;
}

void gaugeIcon(const lv_img_dsc_t *src, int x, uint32_t color) {
    lv_obj_t *image = lv_img_create(layer);
    lv_img_set_src(image, src);
    lv_img_set_zoom(image, 164);
    lv_obj_set_style_img_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_align(image, LV_ALIGN_CENTER, x, 67);
}

void rule(int x, int y, int w, int h) {
    auto *line = lv_obj_create(layer);
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, w, h);
    lv_obj_set_style_bg_color(line, lv_color_hex(0x353840), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(line, LV_ALIGN_CENTER, x, y);
}

void steamHint() {
    label(layer, LV_SYMBOL_UP, 0, 177, 42, &lv_font_montserrat_18, amber);
    label(layer, "Steam", 0, 202, 113, &lv_font_montserrat_18, muted);
}

void renderFace(lv_event_t *e) {
    if (painted == View::Finished)
        trace.draw(e, weighed);
    else
        B2Gauges::draw(e, machine->getCurrentTemp(), machine->getCurrentPressure());
}

bool canStart() {
    return machine->getMode() == MODE_BREW && !machine->isActive() && !machine->isErrorState() && objects.start_button &&
           !lv_obj_has_flag(objects.start_button, LV_OBJ_FLAG_HIDDEN) &&
           !lv_obj_has_state(objects.start_button, LV_STATE_DISABLED);
}

String itemName(bool beans, int id) {
    auto name = Barista.name(beans, id);
    if (!name.length())
        return beans ? "Choose beans" : "Basket";
    return name;
}

uint32_t duration() { return elapsed + (timing ? static_cast<uint32_t>(millis() - since) : 0); }

String formatted(uint32_t ms) {
    char out[20];
    snprintf(out, sizeof(out), "%02lu:%02lu", static_cast<unsigned long>(ms / 60000), static_cast<unsigned long>(ms / 1000 % 60));
    return String(out);
}

bool finishedShot() {
    std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
    auto *p = machine->getLastProcess();
    return !machine->getProcess() && p && p->getType() == MODE_BREW && !static_cast<BrewProcess *>(p)->isUtility();
}

bool readyForTimer() {
    return machine->getMode() == MODE_STEAM && machine->isActive() && machine->getCurrentTemp() + 5.0f > machine->getTargetTemp();
}

void createView() {
    // If an input caused a transition, its release belongs to the old screen.
    // In particular it cannot activate Brew underneath a dismissed modal.
    for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p))
        if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER && p->proc.state == LV_INDEV_STATE_PRESSED)
            lv_indev_wait_release(p);
    if (layer)
        lv_obj_del(layer);
    painted = view;
    if (view == View::None)
        return;
    layer = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, 480, 480);
    lv_obj_center(layer);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(
        layer,
        [](lv_event_t *e) {
            if (layer != lv_event_get_target(e))
                return;
            layer = nullptr;
            for (auto &w : keys)
                w = {};
            hint = badge = clockLabel = nullptr;
            scale = detail = tempLabel = barLabel = unit = nullptr;
            painted = View::None;
        },
        LV_EVENT_DELETE, nullptr);
    lv_obj_set_style_bg_color(layer, lv_color_hex(ink), 0);
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_CLICKABLE);
    if (!modal())
        lv_obj_add_event_cb(layer, renderFace, LV_EVENT_DRAW_MAIN_END, nullptr);
    dirty = true;
    lastHeat = lastBar = -2;
    switch (view) {
    case View::Brew:
        makeBadge(true);
        hint = label(layer, "", 0, -134, 310, &lv_font_montserrat_18, blue);
        clockLabel = label(layer, "", -16, -69, 246, &b2_numerals, pale);
        unit = label(layer, "°C", 73, -95, 56, &lv_font_montserrat_24, muted);
        button(Profiles, "", 0, -5, 250, 46, ink);
        button(Adjust, LV_SYMBOL_SETTINGS, 149, -5, 46, 44, ink, muted);
        button(Target, "", -149, -5, 46, 44, ink, muted);
        lv_obj_add_event_cb(
            keys[Target].box,
            [](lv_event_t *) {
                if (view == View::Brew && canStart() && !machine->getUI()->dialOwnsTouch())
                    action_on_volumetric_hold(nullptr);
            },
            LV_EVENT_LONG_PRESSED, nullptr);
        button(Setup, "Setup", 0, 47, 318, 52);
        button(Play, "Brew", 0, 125, 248, 72, navy);
        steamHint();
        button(Undo, "Milk " LV_SYMBOL_CLOSE, 144, -52, 84, 38, slate, amber);
        break;
    case View::Running:
        makeBadge();
        hint = label(layer, "EXTRACTING", 0, -131, 275, &lv_font_montserrat_18, pale);
        clockLabel = label(layer, "", -11, -66, 284, &b2_numerals, pale);
        unit = label(layer, "s", 103, -44, 28, &lv_font_montserrat_24, muted);
        detail = label(layer, "", 0, 0, 312, &lv_font_montserrat_34, pale);
        rule(0, 36, 278, 1);
        rule(0, 67, 1, 26);
        gaugeIcon(&img_thermometer_half_40x40, -119, red);
        gaugeIcon(&img_tachometer_fast_40x40, 30, blue);
        tempLabel = label(layer, "", -59, 67, 103, &lv_font_montserrat_24, pale);
        barLabel = label(layer, "", 101, 67, 119, &lv_font_montserrat_24, pale);
        button(Stop, "Stop", 0, 139, 200, 68, wine);
        break;
    case View::Finished:
        makeBadge();
        label(layer, LV_SYMBOL_OK, -76, -127, 35, &lv_font_montserrat_18, blue);
        label(layer, "FINISHED", 12, -127, 158, &lv_font_montserrat_18, pale);
        rule(0, -74, 1, 40);
        clockLabel = label(layer, "", 95, -74, 179, &lv_font_montserrat_34, pale);
        detail = label(layer, "", -95, -74, 179, &lv_font_montserrat_34, pale);
        hint = label(layer, "", 0, 77, 303, &lv_font_montserrat_20, muted);
        button(Rate, "Rate", -37, 130, 165, 60, silver, ink);
        button(Dismiss, LV_SYMBOL_OK, 89, 130, 60, 60);
        steamHint();
        break;
    case View::Review:
    case View::Setup: {
        const String title = setup ? String("Brew setup") : String("Shot #") + pinnedShot;
        label(layer, title.c_str(), 0, -177, 260, &lv_font_montserrat_24, silver);
        if (setup) {
            hint = label(layer, "", 0, -127, 320, &lv_font_montserrat_18, pale);
        } else {
            for (int j = 0; j < 5; ++j)
                button(static_cast<Key>(One + j), "", (j - 2) * 58, -119, 51, 51, ink);
            hint = label(layer, "", 0, -74, 330, &lv_font_montserrat_16, pale);
        }
        button(Bean, "", 0, setup ? -64 : -23, 332, 54);
        button(Basket, "", 0, setup ? 4 : 44, 332, 54);
        button(Keep, "", 0, setup ? 75 : 105, 259, 44, ink);
        button(Back, LV_SYMBOL_CLOSE, -83, 166, 54, 54);
        button(Save, LV_SYMBOL_OK "  Save", 34, 166, 147, 54, silver, ink);
        break;
    }
    case View::Picker:
        label(layer, choosingBean ? "Beans" : "Basket", 0, -148, 270, &lv_font_montserrat_24, silver);
        hint = label(layer, "", 0, -90, 340, &lv_font_montserrat_18, pale);
        if (!choices.empty()) {
            button(Prev, LV_SYMBOL_LEFT, -176, 0, 56, 56);
            button(Next, LV_SYMBOL_RIGHT, 176, 0, 56, 56);
        }
        clockLabel = label(layer, "", 0, 0, 282, &lv_font_montserrat_24, 0xffffff);
        lv_obj_set_height(clockLabel, LV_SIZE_CONTENT);
        lv_label_set_long_mode(clockLabel, LV_LABEL_LONG_WRAP);
        if (!choices.empty())
            button(Choose, "Choose", 0, 96, 184, 54, silver, ink);
        button(Back, LV_SYMBOL_LEFT "  Back", 0, 163, 117, 48);
        break;
    case View::Steam:
        makeBadge();
        label(layer, "S T E A M", 0, -123, 228, &lv_font_montserrat_20, amber);
        hint = label(layer, "", 0, -78, 248, &lv_font_montserrat_20, muted);
        button(Down, LV_SYMBOL_MINUS, -149, -78, 46, 42, ink, muted);
        button(Up, LV_SYMBOL_PLUS, 149, -78, 46, 42, ink, muted);
        button(Clock, "00:00", 0, -5, 330, 108, ink, pale);
        detail = label(layer, "", 0, 62, 292, &lv_font_montserrat_20, muted);
        button(Reset, LV_SYMBOL_REFRESH " Reset", -72, 135, 130, 60);
        button(Done, "Done", 72, 135, 130, 60, navy);
        label(layer, "Back", 0, 187, 125, &lv_font_montserrat_18, muted);
        label(layer, LV_SYMBOL_DOWN, 0, 211, 42, &lv_font_montserrat_16, muted);
        break;
    case View::Milk: {
        const String title = returnToResult ? String("Milk for #") + steamShot + "?" : String("For next shot?");
        label(layer, "Milk drink", 0, -158, 280, &lv_font_montserrat_20, amber);
        label(layer, title.c_str(), 0, -100, 340, &lv_font_montserrat_34, 0xffffff);
        label(layer, elapsed ? formatted(elapsed).c_str() : "No timer recorded", 0, -36, 320, &lv_font_montserrat_24, pale);
        button(Pair, returnToResult ? "Log milk" : "Pair next shot", 0, 42, 228, 54, returnToResult ? amber : slate,
               returnToResult ? ink : pale);
        button(Skip, returnToResult ? "Skip" : "Finish only", 0, 112, 228, 54, returnToResult ? slate : amber,
               returnToResult ? pale : ink);
        hint = label(layer, "", 0, 171, 260, &lv_font_montserrat_16, pale);
        break;
    }
    case View::Recap:
        label(layer, (String("Shot #") + pinnedShot).c_str(), 0, -156, 250, &lv_font_montserrat_24, silver);
        label(layer, measured.c_str(), 0, -73, 390, &lv_font_montserrat_34, 0xffffff);
        hint = label(layer, "", 0, -8, 340, &lv_font_montserrat_20, amber);
        button(Rate, "Rate", 0, 65, 174, 56, silver, ink);
        button(Dismiss, "Done", 0, 139, 128, 48);
        break;
    default:
        break;
    }
}

void visible(lv_obj_t *obj, bool show) {
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) != show)
        return;
    if (show)
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void color(lv_obj_t *obj, uint32_t hex) {
    const auto next = lv_color_hex(hex);
    if (lv_obj_get_style_text_color(obj, LV_PART_MAIN).full != next.full)
        lv_obj_set_style_text_color(obj, next, 0);
}

void showBadge() {
    if (!badge)
        return;
    const bool connected = WiFi.status() == WL_CONNECTED;
    color(keys[Wifi].label, connected ? muted : amber);
    const int value = BLEScales.displayBattery();
    if (value == lastBattery)
        return;
    lastBattery = value;
    visible(scale, value != -2);
    visible(badge, value >= 0);
    const char *icon = value > 80   ? LV_SYMBOL_BATTERY_FULL
                       : value > 55 ? LV_SYMBOL_BATTERY_3
                       : value > 30 ? LV_SYMBOL_BATTERY_2
                       : value > 10 ? LV_SYMBOL_BATTERY_1
                                    : LV_SYMBOL_BATTERY_EMPTY;
    color(badge, value < 20 ? red : pale);
    text(badge, icon);
    lv_obj_set_x(keys[Wifi].box, value == -2 ? (view == View::Brew ? -77 : 0) : (view == View::Brew ? 22 : 59));
}

void updateReadiness() {
    const auto &wm = machine->getWarnings();
    const bool blocked = wm.hasError();
    for (int n = 0; n < WARNING_TYPE_COUNT; ++n) {
        const auto type = static_cast<WarningType>(n);
        if ((blocked ? wm.isError(type) : wm.isWarn(type)) && type != WARNING_TEMPERATURE) {
            text(hint, WarningManager::label(type));
            color(hint, blocked ? red : amber);
            return;
        }
    }
    const auto delta = machine->getTargetTemp() - machine->getCurrentTemp();
    const bool stable = wm.isTemperatureStable() && abs(delta) <= 2;
    color(hint, blocked ? red : stable ? blue : amber);
    text(hint, stable ? "R E A D Y" : delta > 2 ? "Heating" : delta < -2 ? "Cooling" : "Stabilizing");
}

void number(const String &value) {
    text(clockLabel, value);
    const int width = lv_txt_get_width(value.c_str(), value.length(), &b2_numerals, 0, LV_TEXT_FLAG_NONE);
    const int offset = std::min(153, width / 2 + 12);
    if (lv_obj_get_style_x(unit, LV_PART_MAIN) != offset)
        lv_obj_set_x(unit, offset);
}

bool shotInProgress() {
    std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
    auto *p = machine->getProcess();
    return p && p->getType() == MODE_BREW && !static_cast<BrewProcess *>(p)->isUtility();
}

void updateShot() {
    const bool running = view == View::Running;
    String title;
    float grams;
    uint32_t ms;
    {
        std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
        auto *p = running ? machine->getProcess() : machine->getLastProcess();
        if (!p || p->getType() != MODE_BREW)
            return;
        auto *bp = static_cast<BrewProcess *>(p);
        grams = bp->currentVolume;
        title = bp->profile.label;
        weighed = machine->isVolumetricAvailable() || bp->target == ProcessTarget::VOLUMETRIC || grams > 0;
        ms = (bp->finished ? bp->finished : millis()) - bp->processStarted;
        trace.sample(bp->processStarted, ms, machine->getCurrentPressure(), grams, running);
        if (!running && !bp->finished)
            ms = trace.duration;
    }
    const String seconds = String(ms / 1000.0f, 1);
    const String weight = weighed ? String(grams, 1) + " g" : String("-- g");
    if (running) {
        number(seconds);
        text(detail, weighed ? weight : String(machine->getCurrentPumpFlow(), 1) + " ml/s");
        text(tempLabel, String(machine->getCurrentTemp(), 0) + "°C");
        text(barLabel, String(machine->getCurrentPressure(), 1) + " bar");
    } else {
        text(hint, title);
        text(clockLabel, seconds + " s");
        text(detail, weight);
    }
}

void refresh() {
    const auto now = millis();
    if (!dirty && (modal() || now - lastRefresh < (view == View::Running ? 90u : 300u)))
        return;
    dirty = false;
    lastRefresh = now;
    showBadge();
    if (view == View::Brew || view == View::Running || view == View::Steam) {
        int heat = B2Gauges::level(machine->getCurrentTemp(), 160.0f);
        int bar = B2Gauges::level(machine->getCurrentPressure(), 16.0f);
        if (lastHeat != heat || lastBar != bar) {
            lastHeat = heat;
            lastBar = bar;
            lv_obj_invalidate(layer);
        }
    }
    switch (view) {
    case View::Running:
    case View::Finished:
        updateShot();
        break;
    case View::Brew: {
        updateReadiness();
        number(String(machine->getCurrentTemp(), 0));
        text(keys[Profiles].label, machine->getProfileManager()->getSelectedProfile().label);
        text(keys[Target].label, machine->getSettings().isVolumetricTarget() ? "g" : "s");
        visible(keys[Target].box, machine->isVolumetricAvailable());
        visible(keys[Play].box, canStart());
        const auto a = Barista.setupChoice();
        String basketName = itemName(false, a.basket);
        basketName.replace(" · ", " ");
        const String beanName = a.bean ? itemName(true, a.bean) : String("Beans");
        text(keys[Setup].label, String(Barista.hasNext() ? "Next  " : "") + beanName + " " LV_SYMBOL_BULLET " " + basketName);
        visible(keys[Undo].box, a.milk);
        break;
    }
    case View::Review:
    case View::Setup:
        if (!setup) {
            for (int j = 0; j < 5; ++j) {
                lv_obj_invalidate(keys[One + j].box);
            }
        }
        text(hint, error          ? "Save failed. Try again."
                   : setup        ? (remember ? "For future shots" : "Next shot only")
                   : draft.rating ? String(draft.rating) + " of 5"
                                  : String("Turn to rate"));
        text(keys[Bean].label, itemName(true, draft.bean));
        text(keys[Basket].label, draft.basket ? itemName(false, draft.basket) : String("Choose basket"));
        text(keys[Keep].label, "Use as default");
        lv_obj_invalidate(keys[Keep].box);
        break;
    case View::Picker:
        if (choices.empty()) {
            text(hint, "Add items in Barista Memory");
            text(clockLabel, "No items yet");
        } else {
            text(hint, String(indexInList + 1) + " / " + static_cast<unsigned>(choices.size()));
            text(clockLabel, choices[indexInList].name);
        }
        break;
    case View::Steam: {
        const bool ready = readyForTimer();
        text(hint, String(machine->getCurrentTemp(), 0) + "°C " LV_SYMBOL_BULLET " " + (ready ? "Ready" : "Heating"));
        text(keys[Clock].label, formatted(duration()));
        text(detail, timing ? LV_SYMBOL_PAUSE "  Milk timer" : ready ? LV_SYMBOL_PLAY "  Milk timer" : "Milk timer");
        color(detail, timing ? amber : muted);
        break;
    }
    case View::Milk:
        text(hint, error ? "Save failed. Try again." : "Turn to choose");
        break;
    case View::Recap: {
        const auto choice = Barista.shotChoice();
        text(hint, choice.milk ? String("With milk") +
                                     (choice.seconds > 0 ? String("   ") + formatted(choice.seconds * 1000u) : String(""))
                               : String("Espresso"));
        break;
    }
    default:
        break;
    }
    for (int i = 1; i < KeyCount; ++i) {
        if (!keys[i].box)
            continue;
        const bool selected = i == focus || (focus == Stars && draft.rating && i == One + draft.rating - 1);
        const int width = selected ? 2 : 0;
        if (lv_obj_get_style_outline_width(keys[i].box, LV_PART_MAIN) != width)
            lv_obj_set_style_outline_width(keys[i].box, width, 0);
    }
}

void beginEdit(bool before) {
    if (machine->getMode() != MODE_BREW || machine->isBrewActive())
        return;
    setup = before;
    remember = before && !Barista.hasNext();
    if (!before && (!pinnedShot || pinnedShot != Barista.shotId()))
        return;
    draft = before ? Barista.setupChoice() : Barista.shotChoice();
    selectView(before ? View::Setup : View::Review, before ? Bean : Stars);
}

void showPicker(bool beans) {
    choosingBean = beans;
    choices = Barista.items(beans);
    indexInList = 0;
    for (size_t i = 0; i < choices.size(); ++i)
        if (choices[i].id == (beans ? draft.bean : draft.basket))
            indexInList = static_cast<int>(i);
    selectView(View::Picker, choices.empty() ? Back : Choose);
}

void beginSteam() {
    if ((view != View::Brew && view != View::Finished) || machine->getMode() != MODE_BREW || machine->isActive() ||
        machine->getSystemInfo().capabilities.dualBoiler)
        return;
    linkedSteam = view == View::Finished;
    if (linkedSteam) {
        if (!finishedShot() || !pinnedShot || pinnedShot != Barista.shotId())
            return;
        steamShot = pinnedShot;
        // A mode change clears the process and tares the scale. Keep a copy
        // of the result, never a pointer into Controller's process objects.
        {
            std::lock_guard<std::recursive_mutex> guard(machine->getProcessLock());
            if (!finishedShot())
                return;
            auto *bp = static_cast<BrewProcess *>(machine->getLastProcess());
            measured = bp->target == ProcessTarget::VOLUMETRIC ? String(bp->currentVolume, 1) + " g   " : String("");
            measured += formatted(bp->finished ? bp->finished - bp->processStarted : trace.duration);
        }
        machine->clear();
    } else {
        steamShot = 0;
    }
    action_on_steam_screen(nullptr);
}

void finishSteam(bool log) {
    if (machine->getMode() != MODE_STEAM)
        return;
    elapsed = duration();
    timing = false;
    returnToResult = linkedSteam;
    recap = linkedSteam;
    // Reuse the standard mode transition (deactivate then setMode) including
    // the controller's boiler refill routine. No pump commands from this UI.
    action_on_brew_screen(nullptr);
    if (log)
        selectView(View::Milk, linkedSteam ? Pair : Skip);
    else
        selectView(recap ? View::Recap : View::Brew, recap ? Rate : NoKey);
}

void act(Key k) {
    dirty = true;
    error = false;
    machine->updateLastAction();
    switch (k) {
    case Setup:
        beginEdit(true);
        break;
    case Wifi:
        if (view == View::Brew && !machine->isActive())
            WiFiRecovery::open(machine);
        break;
    case Play:
        if (view == View::Brew && canStart())
            action_on_brew_start(nullptr);
        break;
    case Stop:
        if (view == View::Running && machine->isBrewActive())
            machine->deactivate();
        break;
    case Menu:
    case Profiles:
    case Adjust:
    case Target:
        if (view == View::Brew && !machine->isActive()) {
            if (k == Menu)
                action_on_menu_click(nullptr);
            if (k == Profiles)
                action_on_profile_select(nullptr);
            if (k == Adjust)
                action_on_profile_settings(nullptr);
            if (k == Target)
                action_on_volumetric_click(nullptr);
        }
        break;
    case Up:
    case Down:
        if (machine->getMode() == MODE_STEAM)
            k == Up ? action_on_steam_temp_raise(nullptr) : action_on_steam_temp_lower(nullptr);
        break;
    case Rate:
        beginEdit(false);
        break;
    case Dismiss:
        if (view == View::Finished && finishedShot())
            machine->clear();
        recap = false;
        selectView(View::Brew);
        break;
    case Stars:
        focus = Save;
        break;
    case Bean:
        showPicker(true);
        break;
    case Basket:
        showPicker(false);
        break;
    case Keep:
        remember = !remember;
        focus = Save;
        break;
    case Save:
        if (setup ? Barista.saveSetup(draft, remember) : Barista.review(pinnedShot, draft, remember)) {
            if (!setup && !recap && finishedShot())
                machine->clear();
            recap = false;
            selectView(View::Brew);
        } else {
            error = true;
        }
        break;
    case Back:
        if (view == View::Steam)
            finishSteam(false);
        else if (view == View::Picker)
            selectView(setup ? View::Setup : View::Review, choosingBean ? Bean : Basket);
        else if (setup)
            selectView(View::Brew);
        else
            selectView(recap ? View::Recap : View::Finished, Rate);
        break;
    case Prev:
    case Next:
        if (!choices.empty())
            indexInList = wrap(indexInList + (k == Prev ? -1 : 1), choices.size());
        break;
    case Choose:
        if (!choices.empty()) {
            (choosingBean ? draft.bean : draft.basket) = choices[indexInList].id;
            selectView(setup ? View::Setup : View::Review, Save);
        }
        break;
    case Clock:
        if (timing) {
            elapsed = duration();
            timing = false;
        } else if (readyForTimer()) {
            since = millis();
            timing = true;
        }
        break;
    case Reset:
        timing = false;
        elapsed = 0;
        break;
    case Done:
        finishSteam(true);
        break;
    case Pair:
        if (!Barista.milk(returnToResult ? steamShot : 0, elapsed / 1000)) {
            error = true;
            break;
        }
        [[fallthrough]];
    case Skip:
        selectView(returnToResult ? View::Recap : View::Brew, returnToResult ? Rate : NoKey);
        break;
    case Undo:
        Barista.milk(0, -1);
        break;
    default:
        if (k >= One && k <= Five) {
            const int n = k - One + 1;
            draft.rating = draft.rating == n ? 0 : n;
            focus = Save;
        }
        break;
    }
}

template <size_t N> void moveFocus(const Key (&keysInOrder)[N], int steps) {
    int pos = 0;
    for (size_t i = 0; i < N; ++i)
        if (keysInOrder[i] == focus)
            pos = static_cast<int>(i);
    focus = keysInOrder[wrap(pos + steps, N)];
}
} // namespace

bool modal() {
    return view == View::Review || view == View::Setup || view == View::Picker || view == View::Milk || view == View::Recap;
}

int generation() { return epoch; }

bool swipe(bool up) {
    if (!machine || !layer || painted != view || lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN) ||
        machine->getUI()->dialOwnsTouch() || machine->getUI()->isBrewConfirmVisible() || WiFiRecovery::showing() ||
        !machine->isReady() || !machine->getClientController()->isConnected() || machine->getSystemInfo().protocolMismatch ||
        machine->isErrorState())
        return false;
    if (up && (view == View::Brew || view == View::Finished)) {
        machine->updateLastAction();
        beginSteam();
        return true;
    }
    if (!up && view == View::Steam) {
        machine->updateLastAction();
        finishSteam(false);
        return true;
    }
    return false;
}

bool input(int steps, bool click) {
    if (view == View::Running && click && shotInProgress()) {
        act(Stop);
        return true;
    }
    if (view == View::Steam) {
        if (click)
            act(Clock);
        return click; // Keep the installed steam temperature adjustment.
    }
    if (view != View::Finished && !modal())
        return false;
    machine->updateLastAction();
    if (click) {
        act(focus);
        return true;
    }
    if (!steps)
        return true;
    dirty = true;
    if (view == View::Picker) {
        if (!choices.empty())
            indexInList = wrap(indexInList + steps, choices.size());
    } else if (view == View::Finished) {
        moveFocus({Rate, Dismiss}, steps);
    } else if (view == View::Milk) {
        moveFocus({Pair, Skip}, steps);
    } else if (view == View::Recap) {
        moveFocus({Rate, Dismiss}, steps);
    } else if (focus == Stars) {
        draft.rating = wrap(draft.rating + steps, 6);
    } else if (view == View::Setup) {
        moveFocus({Save, Bean, Basket, Keep, Back}, steps);
    } else {
        moveFocus({Save, Bean, Basket, Keep, Back, Stars}, steps);
    }
    return true;
}

void tick(Controller *controller, ScreensEnum screen, bool chart, bool blocked) {
    machine = controller;
    const int mode = controller->getMode();
    const bool valid = controller->isReady() && controller->getClientController()->isConnected() &&
                       !controller->getSystemInfo().protocolMismatch && !controller->isErrorState();
    if (blocked || WiFiRecovery::showing()) {
        if (layer && !lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (!valid || (mode != MODE_BREW && mode != MODE_STEAM) || screen == SCREEN_ID_STANDBY_SCREEN) {
        linkedSteam = recap = returnToResult = false;
        selectView(View::None);
    } else if (screen == SCREEN_ID_STATUS_SCREEN && mode == MODE_BREW) {
        recap = false;
        if (shotInProgress()) {
            if (view != View::Running)
                selectView(View::Running);
        } else if (!finishedShot() || !Barista.shotId()) {
            if (view != View::None)
                selectView(View::None);
        } else if ((view != View::Review && view != View::Picker && view != View::Finished) || pinnedShot != Barista.shotId()) {
            pinnedShot = Barista.shotId();
            selectView(View::Finished, Rate);
        }
    } else if (screen == SCREEN_ID_STEAM_SCREEN && mode == MODE_STEAM) {
        if (view != View::Steam) {
            elapsed = 0;
            timing = false;
            selectView(View::Steam);
        }
    } else if (screen == SCREEN_ID_BREW_SCREEN && mode == MODE_BREW) {
        linkedSteam = false;
        if (controller->isBrewActive()) {
            recap = false;
            selectView(View::None);
        } else if ((!modal() && view != View::Brew) || (recap && pinnedShot != Barista.shotId())) {
            recap = false;
            selectView(View::Brew);
        }
    } else {
        linkedSteam = recap = returnToResult = false;
        selectView(View::None);
    }

    if (view != painted || (layer && lv_obj_get_parent(layer) != lv_scr_act()) ||
        (chart != chartMode && (view == View::Running || view == View::Finished))) {
        chartMode = chart;
        createView();
    }
    if (!layer)
        return;
    if (lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(layer, LV_OBJ_FLAG_HIDDEN);
    refresh();
}
} // namespace BaristaUI
