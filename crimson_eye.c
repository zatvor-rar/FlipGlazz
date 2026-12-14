#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <string.h>
#include "eye.h"

typedef struct {
    FuriMessageQueue* keys;
    FuriMutex* lock;
    uint8_t pixels[EyeBytes];
    int menu, values[4];
} Display;

static void draw(Canvas* c, void* context) {
    Display* d = context;
    canvas_clear(c);
    furi_mutex_acquire(d->lock, FuriWaitForever);
    if(d->menu < 0) {
        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, 0, 0, 128, 64);
        canvas_set_color(c, ColorWhite);
        canvas_draw_xbm(c, 0, 0, 128, 64, d->pixels);
    } else {
        static const char* const names[] = {"Noise", "Wave", "Speed", "Invert"};
        canvas_set_font(c, FontSecondary);
        for(int i = 0; i < 4; ++i) {
            int y = i*16;
            canvas_set_color(c, ColorBlack);
            if(i == d->menu) {
                canvas_draw_box(c, 0, y, 128, 16);
                canvas_set_color(c, ColorWhite);
            }
            char value[] = {'0' + d->values[i], 0};
            canvas_draw_str(c, 6, y+12, names[i]);
            canvas_draw_str(c, 80, y+12, "<");
            canvas_draw_str(c, 93, y+12, i == 3 ? (d->values[i] ? "On" : "Off") : value);
            canvas_draw_str(c, 118, y+12, ">");
        }
    }
    canvas_set_color(c, ColorBlack);
    furi_mutex_release(d->lock);
}

static void input(InputEvent* ev, void* context) {
    Display* d = context;
    if(ev->key == InputKeyOk) {
        if(ev->type != InputTypeShort && ev->type != InputTypeLong) return;
    } else if(ev->type != InputTypePress &&
              (ev->type != InputTypeRepeat || ev->key == InputKeyBack)) return;
    furi_message_queue_put(d->keys, ev, 0);
}

static bool handle(Eye* e, int* menu, InputEvent ev) {
    if(ev.key == InputKeyBack) {
        if(*menu < 0) return false;
        *menu = -1;
    } else if(ev.key == InputKeyOk) {
        if(ev.type == InputTypeLong) *menu = *menu < 0 ? 0 : -1;
        else if(*menu < 0) eye_blink(e);
        else *menu = -1;
    } else {
        int dx = (ev.key == InputKeyRight) - (ev.key == InputKeyLeft);
        int dy = (ev.key == InputKeyDown) - (ev.key == InputKeyUp);
        if(*menu < 0) eye_aim(e, dx, dy);
        else if(dy) *menu = (*menu + dy + 4) % 4;
        else {
            int* fields[] = {&e->noise, &e->wave, &e->speed, &e->invert};
            int lo = *menu == 2, count = *menu == 3 ? 2 : 4 - lo;
            int* v = fields[*menu];
            *v = lo + (*v - lo + dx + count) % count;
        }
    }
    return true;
}

int32_t crimson_eye_app(void* arg) {
    UNUSED(arg);
    Eye e = eye_init();
    Display d = {.keys = furi_message_queue_alloc(16, sizeof(InputEvent)),
                 .lock = furi_mutex_alloc(FuriMutexTypeNormal), .menu = -1};
    eye_render(&e, d.pixels);
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, &d);
    view_port_input_callback_set(vp, input, &d);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    uint8_t frame[EyeBytes];
    int menu = -1;
    uint32_t period = furi_ms_to_ticks(40), next = furi_get_tick() + period;
    while(true) {
        int32_t wait = (int32_t)(next - furi_get_tick());
        if(wait > 0) {
            InputEvent ev;
            if(furi_message_queue_get(d.keys, &ev, wait) == FuriStatusOk) {
                if(!handle(&e, &menu, ev)) break;
                continue;
            }
        }
        if(menu < 0) {
            eye_step(&e);
            eye_render(&e, frame);
        }
        furi_mutex_acquire(d.lock, FuriWaitForever);
        d.menu = menu;
        if(menu < 0) memcpy(d.pixels, frame, EyeBytes);
        else {
            d.values[0] = e.noise;
            d.values[1] = e.wave;
            d.values[2] = e.speed;
            d.values[3] = e.invert;
        }
        furi_mutex_release(d.lock);
        view_port_update(vp);
        next += period;
        if((int32_t)(next - furi_get_tick()) <= 0) next = furi_get_tick() + period;
    }
    view_port_enabled_set(vp, false);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(d.lock);
    furi_message_queue_free(d.keys);
    return 0;
}
