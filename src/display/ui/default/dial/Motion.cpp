#include "Motion.h"
#include "../B2Gauges.h"
#include "MenuSheet.h"
#include "Slide.h"
#include "Swipe.h"
#include <esp32-hal-psram.h>
#ifndef GAGGIMATE_SIM
#include <esp_heap_caps.h>
#endif

namespace Dial::Motion {
namespace {
// Two short-lived RGB565 images in external RAM. Keep space available for
// machine tasks. A board without room can still use every gesture.
struct Frames {
    lv_color_t *from = nullptr, *to = nullptr;
    int size = 0;
    bool attempted = false;

    void release() {
        free(from);
        free(to);
        *this = {};
    }

    size_t bytes() const { return size * size * sizeof(lv_color_t); }

    bool reserve() {
        if (attempted)
            return from && to;
        attempted = true;
        auto *display = lv_disp_get_default();
        size = lv_disp_get_hor_res(display);
        if ((size != 466 && size != 480) || size != lv_disp_get_ver_res(display))
            return false;
#ifndef GAGGIMATE_SIM
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < 2 * bytes() + 512 * 1024)
            return false;
#endif
        from = static_cast<lv_color_t *>(ps_malloc(bytes()));
        if (from)
            to = static_cast<lv_color_t *>(ps_malloc(bytes()));
        if (to)
            return true;
        free(from);
        from = nullptr;
        return false;
    }

    void clearMenuHandle(lv_color_t *page) const {
        for (int i = 0; i < pullHeight; ++i) {
            auto *row = page + (size / 2 + pullBottom + i - pullHeight / 2) * size;
            std::memset(row + (size - pullWidth) / 2, 0, pullWidth * sizeof(*row));
        }
    }

    // Fade the outermost moving rows just inside the stationary gauges.
    // Scale the RGB565 lanes together in a single 32-bit multiply.
    static void shade(lv_color_t *pixels, int count, unsigned light) {
        static_assert(sizeof(lv_color_t) == 2, "The round display uses RGB565");
        constexpr uint32_t lanes = 0x07e0f81f;
        while (count--) {
            const uint32_t value = pixels->full;
            const uint32_t mixed = ((((value << 16) | value) & lanes) * light >> 5) & lanes;
            (pixels++)->full = uint16_t(mixed | (mixed >> 16));
        }
    }

    void copy(lv_draw_ctx_t *ctx, int shift, bool horizontal, bool fixedRails) const {
        const auto &clip = *ctx->clip_area;
        const auto &area = *ctx->buf_area;
        const int stride = lv_area_get_width(&area);
        const Slide slide{size, shift, horizontal};
        const int inset = std::min(std::abs(shift), size - std::abs(shift));
        const int extent = std::max(0, 40 - inset) * (size / 2 - instrumentRadius) / 40;
        const int r = instrumentRadius + 1;
        const int top = std::max<int>({0, clip.y1, area.y1});
        const int bottom = std::min<int>({size - 1, clip.y2, area.y2});
        const int left = std::max<int>({0, clip.x1, area.x1});
        const int right = std::min<int>({size - 1, clip.x2, area.x2});
        if (right < left)
            return;
        for (int y = top; y <= bottom; ++y) {
            auto *row = static_cast<lv_color_t *>(ctx->buf) + (y - area.y1) * stride + (left - area.x1);
            const int width = right - left + 1;
            if (!fixedRails) {
                slide.row(row, from, to, left, y, width);
                continue;
            }
            // Only clear the two margins that the moving pixels don't
            // overwrite. This keeps each PSRAM scanline to a single pass.
            const int dy = std::max(0, std::abs(y - size / 2) - extent);
            const int half = dy < r ? int(std::sqrt(float(r * r - dy * dy))) : 0;
            const int x = std::max(left, size / 2 - half);
            const int last = std::min(right, size / 2 + half - 1);
            if (last < x) {
                std::memset(row, 0, width * sizeof(*row));
                continue;
            }
            if (x > left)
                std::memset(row, 0, (x - left) * sizeof(*row));
            auto *dst = row + (x - left);
            slide.row(dst, from, to, x, y, last - x + 1);
            const int light = (r - dy) * 32 / 44 + std::max(0, 32 - inset);
            if (light < 32)
                shade(dst, last - x + 1, light);
            if (last < right)
                std::memset(row + (last - left + 1), 0, (right - last) * sizeof(*row));
        }
    }
};
Frames images;
lv_obj_t *cover = nullptr;
View lastPage = View::None, arriving = View::None;
bool captured = false, horizontal = false, menuTransition = false;
int direction = 1, position = 0;
uint32_t started = 0;
constexpr uint32_t duration = 230;

bool gauges(View page) {
    return page == View::Brew || page == View::Steam || page == View::Running || page == View::Water || page == View::Flush;
}

bool menuPair(View from, View to) {
    return (from == View::Brew && to == View::Menu) || (from == View::Menu && to == View::Brew);
}

void drawSheet(lv_event_t *event, const MenuSheet &sheet, bool opening) {
    auto *ctx = lv_event_get_draw_ctx(event);
    const auto &area = *ctx->buf_area;
    const auto &clip = *ctx->clip_area;
    const int left = std::max<int>({0, area.x1, clip.x1});
    const int right = std::min<int>({sheet.size - 1, area.x2, clip.x2});
    if (left > right)
        return;
    const int top = std::max<int>({0, area.y1, clip.y1});
    const int last = std::min<int>({sheet.size - 1, area.y2, clip.y2});
    const auto *brew = opening ? images.from : images.to;
    const auto *menu = opening ? images.to : images.from;
    const int stride = lv_area_get_width(&area);
    for (int y = top; y <= last; ++y) {
        auto *row = static_cast<lv_color_t *>(ctx->buf) + (y - area.y1) * stride + (left - area.x1);
        if (images.to)
            sheet.row(row, brew, menu, left, y, right - left + 1);
        if (const int dim = sheet.shade(y))
            Frames::shade(row, right - left + 1, 32 - dim);
    }
    // The grip belongs to the leading edge. Hide the seam at both ends
    // so the first and last frames match the resting faces exactly.
    Canvas canvas(event);
    canvas.handle(sheet.handle - sheet.size / 2);
    if (sheet.strength)
        canvas.rect(0, sheet.edge - sheet.size / 2 - 1, sheet.size, 1, 0, mix(edge, black, sheet.strength * 10));
}

// When external memory is tight, draw this exact page at its moving
// position in the live buffer. Only the cached path replaces the context.
void render(lv_event_t *event, View page, const Model &model, Controls &controls, lv_color_t *pixels, int offset,
            bool fixedRails, const MenuSheet *sheet) {
    auto *ctx = lv_event_get_draw_ctx(event);
    auto *buf = ctx->buf;
    auto *area = ctx->buf_area;
    const auto *clip = ctx->clip_area;
    auto screen = bounds(images.size / 2, images.size / 2, images.size, images.size);
    if (pixels) {
        ctx->buf = pixels;
        ctx->buf_area = &screen;
        ctx->clip_area = &screen;
        std::memset(pixels, 0, images.bytes());
    } else if (sheet) {
        // Even without the cache, each page owns a disjoint clip, including
        // the gauges, the recipe row and the Steam hint below the menu.
        screen = *clip;
        if (page == View::Menu)
            screen.y2 = std::min<int>(screen.y2, sheet->edge - 1);
        else
            screen.y1 = std::max<int>(screen.y1, sheet->edge);
        if (screen.y1 > screen.y2)
            return;
        ctx->clip_area = &screen;
        offset = page == View::Menu ? sheet->offset : 0;
    }
    Face frame(event, model, &controls);
    frame.cy += offset;
    frame.cueOpacity = sheet ? LV_OPA_COVER : 0;
    frame.showHandle = !sheet;
    frame.paint(page);
    if (!fixedRails && gauges(page))
        B2Gauges::draw(event, model.heat, model.pressureLevel, offset);
    ctx->buf = buf;
    ctx->buf_area = area;
    ctx->clip_area = clip;
}

void onCover(lv_event_t *event) {
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        cover = nullptr;
        images.release();
        break;
    case LV_EVENT_COVER_CHECK:
        // The first render needs the incoming page underneath. All later
        // frames can skip drawing that hierarchy, including the stock UI.
        if (captured)
            static_cast<lv_cover_check_info_t *>(lv_event_get_param(event))->res = LV_COVER_RES_COVER;
        break;
    case LV_EVENT_DRAW_MAIN_END: {
        auto *ctx = lv_event_get_draw_ctx(event);
        if (!captured) {
            if (lv_area_get_width(ctx->clip_area) != images.size || lv_area_get_height(ctx->clip_area) != images.size)
                return;
            std::memcpy(images.to, ctx->buf, images.bytes());
            if (menuTransition)
                images.clearMenuHandle(direction > 0 ? images.to : images.from);
            captured = true;
            started = millis();
        }
        if (menuTransition) {
            const MenuSheet sheet(images.size, direction > 0 ? position : images.size + position);
            drawSheet(event, sheet, direction > 0);
        } else
            images.copy(ctx, position, horizontal, false);
        break;
    }
    default:
        break;
    }
}

void stop() {
    if (!cover)
        return;
    for (auto *p = lv_indev_get_next(nullptr); p; p = lv_indev_get_next(p))
        if (lv_indev_get_type(p) == LV_INDEV_TYPE_POINTER && p->proc.state == LV_INDEV_STATE_PRESSED)
            lv_indev_wait_release(p);
    lv_obj_del(cover);
}

bool immediate(View page) {
    return page == View::None || page == View::Running || page == View::Flush;
}

void begin(View from, View to) {
    auto *display = lv_disp_get_default();
    auto *driver = display->driver;
    auto *buffer = driver->draw_buf;
    // The mounted OLED keeps the complete previous frame in one direct
    // buffer even after EEZ has replaced the old screen's object tree.
    if (!driver->direct_mode || !buffer || buffer->buf2 || !buffer->buf_act || display->scr_to_load ||
        buffer->size < size_t(lv_disp_get_hor_res(display)) * lv_disp_get_ver_res(display) || !images.reserve()) {
        images.release();
        return;
    }
    std::memcpy(images.from, buffer->buf_act, images.bytes());
    menuTransition = menuPair(from, to);
    horizontal = !menuTransition && to != View::Standby && from != View::Standby;
    const bool back = from == View::Picker || from == View::Wireless || to == View::Brew || to == View::Menu ||
                      to == View::Finished || to == View::Recap;
    direction = horizontal ? (back ? 1 : -1) : (to == View::Standby || to == View::Menu ? 1 : -1);
    captured = false;
    position = 0;
    started = millis();
    cover = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(cover);
    lv_obj_add_flag(cover, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(cover, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_size(cover, images.size, images.size);
    lv_obj_center(cover);
    lv_obj_add_event_cb(cover, onCover, LV_EVENT_ALL, nullptr);
    lv_obj_invalidate(lv_scr_act());
}
} // namespace

bool playing() { return cover != nullptr; }

void drag(lv_event_t *event, View from, View to, const Model &current, const Model &next, Controls &controls, int offset) {
    if (cover) {
        Canvas(event).clear();
        return;
    }
    const bool fixed = gauges(from) && gauges(to);
    const bool menu = menuPair(from, to);
    const int size = lv_disp_get_ver_res(nullptr);
    const int shift = std::clamp(offset, -Swipe::travel, Swipe::travel) * size / Swipe::travel;
    const int adjacent = shift + (offset < 0 ? size : -size);
    const MenuSheet sheet(size, to == View::Menu ? shift : size + shift);
    const bool first = !images.attempted;
    const bool cached = images.reserve();
    if (!cached)
        Canvas(event).clear();
    if (first || !cached) {
        const Key focus = controls.focus;
        render(event, from, current, controls, images.from, cached ? 0 : shift, fixed, menu ? &sheet : nullptr);
        controls.focus = to == View::Menu ? GoBrew : to == View::Recap ? Rate : NoKey;
        render(event, to, next, controls, images.to, cached ? 0 : adjacent, fixed, menu ? &sheet : nullptr);
        controls.focus = focus;
        controls.clear();
    }
    if (menu) {
        drawSheet(event, sheet, to == View::Menu);
        return;
    }
    if (cached)
        images.copy(lv_event_get_draw_ctx(event), shift, false, fixed);
    const int edge = std::min(std::abs(shift), size - std::abs(shift));
    if (edge < 48) {
        const bool incoming = std::abs(shift) > size / 2;
        const auto page = incoming ? to : from;
        if (page == View::Brew || page == View::Finished || page == View::Steam) {
            Face cue(event, incoming ? next : current, nullptr);
            cue.cy += incoming ? adjacent : shift;
            cue.cueOpacity = 255 - 255 * edge / 48;
            cue.cue(page != View::Steam);
        }
    }
    if (fixed)
        B2Gauges::draw(event, current.heat, current.pressureLevel);
}

void endDrag(View landed) {
    if (!cover)
        images.release();
    arriving = landed;
}

void visit(View page) {
    // Discarding a short extraction updates the current result in place.
    // It must not start another trip through the navigation stack.
    if (page == View::Stopped)
        page = View::Finished;
    if (page != lastPage) {
        const bool skip = page == arriving || immediate(page) || immediate(lastPage) || cover;
        stop();
        if (!skip)
            begin(lastPage, page);
        arriving = View::None;
        lastPage = page;
        return;
    }
    if (!cover)
        return;
    const uint32_t elapsed = millis() - started;
    if (elapsed >= duration) {
        stop();
        return;
    }
    if (!captured)
        return;
    const int next = direction * int(images.size * Swipe::ease(float(elapsed) / duration, .45f) + .5f);
    if (position != next) {
        if (menuTransition) {
            const MenuSheet sheet(images.size, std::max(position, next) + (direction > 0 ? 0 : images.size));
            const auto dirty = bounds(images.size / 2, sheet.dirtyHeight() / 2, images.size, sheet.dirtyHeight());
            lv_obj_invalidate_area(cover, &dirty);
        } else
            lv_obj_invalidate(cover);
        position = next;
    }
}
} // namespace Dial::Motion
