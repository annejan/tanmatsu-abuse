// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Input: the keyboard, a USB mouse and a gamepad become the engine's events.
//
// Abuse aims with the mouse, 360 degrees around the player. The badge has no
// mouse of its own, so there are three ways to aim:
//   - a USB mouse moves the cross, as on a PC;
//   - the right stick of a gamepad points: the cross is in that direction
//     from the player, at a fixed distance;
//   - on the keyboard, four keys (the arrows) turn the same direction: a held
//     key turns it to that side, two keys to the diagonal, and a short press
//     moves it a few degrees. It stays where it is when the keys are let go.
//     Who walks the other way without shooting takes the aim along.
// Outside the level (the menus) the arrows and the left stick are the arrow
// keys, and the right stick moves the pointer.

#include <math.h>
#include <string.h>

#include "common.h"

// The fields of a window are private there; the arrow keys need them.
#define private public
#include "jwindow.h"
#undef private

#include "ab_engine.h"
#include "ab_platform.h"
#include "cache.h"
#include "demo.h"
#include "event.h"
#include "filter.h"
#include "game.h"
#include "level.h"
#include "lisp.h"
#include "property.h"
#include "specs.h"
#include "video.h"
#include "view.h"

int  get_key_binding(char const* dir, int i);

int        playing_state(int state);
void       ab_menu_view();

InputManager* ab_menu_fields;  // the buttons of the main menu (menu.cpp)

namespace {

const float PI_F        = 3.14159265f;
const float AIM_SPEED   = 4.2f;   // radians a second
const float AIM_RADIUS  = 72.0f;  // past the 45 pixels below which the engine takes its own angle
const int   AIM_HEIGHT  = 18;     // of the gun above the player's feet
const float MOUSE_SPEED = 0.5f;   // pixels of 320 for a count of the mouse
const int   DEAD_ZONE   = 9000;   // of 32767

// Up to here the engine's own codes (keys.h). -1: nothing.
enum { AIM_LEFT = 1000, AIM_RIGHT, AIM_UP, AIM_DOWN, TOGGLE, HELP, QUICK_SAVE, QUICK_LOAD, LARGER_VIEW };

int  held[JK_MAX_KEY + 1];  // how many keys and buttons send this code now
int  sent_by[256];          // what the press of this scancode sent; 0: nothing
bool aim_held[4];
bool angle_mode;  // the cross follows `angle`; else the mouse
bool mouse_used;  // since the last Tab: then all of the arrows move the player
bool sticks_aim;
float    angle;   // 0 is right, a quarter turn is up
float    rest_x, rest_y;
uint32_t last_ms, aim_ms;
uint32_t pad_was;
bool     was_playing;
bool     arrow_out;  // the engine has not handled the last arrow key of a menu yet

bool in_level() {
    return the_game != NULL && playing_state(the_game->state) && current_level != NULL && player_list != NULL &&
           player_list->m_focus != NULL && demo_man.current_state() != demo_manager::PLAYING;
}

// A scancode to the engine's code, as the engine knows them outside a level.
int plain_code(uint32_t scancode, bool shift) {
    static const char low[]  = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\b\t -=[]\\#;'`,./";
    static const char high[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\b\t _+{}|~:\"~<>?";
    if (scancode >= 4 && scancode < 4 + sizeof(low) - 1) {
        return (uint8_t)(shift ? high : low)[scancode - 4];
    }
    if (scancode >= 58 && scancode <= 67 && scancode != 61) {
        return JK_F1 + (int)scancode - 58;
    }
    switch (scancode) {
        case 57: return JK_CAPS;
        case 73: return JK_INSERT;
        case 74: return JK_HOME;
        case 75: return JK_PAGEUP;
        case 76: return JK_DEL;
        case 77: return JK_END;
        case 78: return JK_PAGEDOWN;
        case 79: return JK_RIGHT;
        case 80: return JK_LEFT;
        case 81: return JK_DOWN;
        case 82: return JK_UP;
        case 88: return JK_ENTER;
        case 61: return ab_menu_fields != NULL ? LARGER_VIEW : JK_F1 + 3;
        case 224: return JK_CTRL_L;
        case 225: return JK_SHIFT_L;
        case 226: return JK_ALT_L;
        case 228: return JK_CTRL_R;
        case 229: return JK_SHIFT_R;
        case 230: return JK_ALT_R;
        default: return -1;
    }
}

// The same in a level. A capital letter would be another key to the engine,
// so Shift changes nothing there and is free to be a button.
int level_code(uint32_t scancode) {
    const int  code   = plain_code(scancode, false);
    const bool swap   = ab_settings.aim_keys != 0;
    const bool arrows = !swap && !mouse_used;  // the arrows aim
    switch (code) {
        case JK_LEFT: return arrows ? AIM_LEFT : JK_LEFT;
        case JK_RIGHT: return arrows ? AIM_RIGHT : JK_RIGHT;
        case JK_UP: return arrows ? AIM_UP : JK_UP;
        case JK_DOWN: return arrows ? AIM_DOWN : JK_DOWN;
        case 'a': return swap && !mouse_used ? AIM_LEFT : JK_LEFT;
        case 'd': return swap && !mouse_used ? AIM_RIGHT : JK_RIGHT;
        case 'w': return swap && !mouse_used ? AIM_UP : JK_UP;
        case 's': return swap && !mouse_used ? AIM_DOWN : JK_DOWN;
        case JK_SPACE:
        case JK_ENTER: return get_key_binding("b2", 0);
        case JK_SHIFT_L:
        case JK_SHIFT_R:
        case JK_CTRL_L:
        case JK_ALT_R:
        case JK_ALT_L: return get_key_binding("b1", 0);
        case 'q': return get_key_binding("b3", 0);
        case 'e': return get_key_binding("b4", 0);
        case JK_TAB: return TOGGLE;
        case 'h':
        case JK_F1: return HELP;
        case JK_F2: return QUICK_SAVE;
        case JK_F3: return QUICK_LOAD;
        case JK_F4:
        case LARGER_VIEW: return LARGER_VIEW;
        case 'm':  // the map of the network game
        case 'c':  // its chat
        case '9':  // a speed test
        case 'x': return -1;
        default: return code;
    }
}

void show(char const* text) {
    the_game->show_help(text);
}

void show_keys() {
    show(mouse_used               ? "WASD/arrows move, mouse aims, F2 save"
         : ab_settings.aim_keys   ? "Arrows move, WASD aim, Space fires"
                                  : "WASD move, arrows aim, Space fires");
}

// 400x240, two pixels of the panel for each one, or 320x200 as the game was
// made: less of the level, and larger.
void larger_view() {
    ab_settings.larger_view = !ab_settings.larger_view;
    ab_settings_save();
    if (in_level()) {
        show(ab_settings.larger_view ? "View 400x240 from the next start" : "View 320x200 from the next start");
    } else {
        ab_menu_view();
    }
}

// The last of the 15 places in the engine's own list of saved games.
const int QUICK_SLOT = 15;

void quick_save() {
    if (player_list->m_focus->hp() <= 0) {
        return;
    }
    char name[20];
    snprintf(name, sizeof(name), "save%04d.spe", QUICK_SLOT);
    // The player starts here again after a death, as with a save console.
    LSymbol* last = LSymbol::Find("has_saved_this_level");
    if (last != NULL && !NILP(last)) {
        last->SetNumber(QUICK_SLOT);
    }
    const bool saved = current_level->save(name, 1) != 0;
    show(saved ? "Saved. F3 loads it" : "Not saved: is the card full?");
    // A level that shows a text of its own covers ours: the sound of the
    // game's save consoles tells it too.
    LSymbol* sound = LSymbol::Find("SAVE_SND");
    if (saved && sound != NULL && !NILP(sound) && DEFINEDP(sound->GetValue())) {
        cache.sfx(lnumber_value(sound->GetValue()))->play(127);
    }
}

void quick_load() {
    char name[200];
    snprintf(name, sizeof(name), "%ssave%04d.spe", get_save_filename_prefix(), QUICK_SLOT);
    if (access(name, R_OK) == 0 && strlen(name) < 100) {
        the_game->request_level_load(name);
    } else {
        show("No saved game yet: F2 saves");
    }
}

float turn_to(float from, float to, float most) {
    float d = remainderf(to - from, 2 * PI_F);
    if (fabsf(d) > PI_F - 0.05f) {
        d = cosf(from) > 0 ? fabsf(d) : -fabsf(d);  // to the other side: over the head
    }
    return remainderf(from + (d > most ? most : d < -most ? -most : d), 2 * PI_F);
}

// The buttons that the keys are for now: of the last window, which is on
// top, or of the main menu.
InputManager* menu_fields(Jwindow** window) {
    *window = NULL;
    for (Jwindow* w = wm != NULL ? wm->m_first : NULL; w != NULL; w = w->next) {
        if (!w->is_hidden() && w->inm != NULL && w->inm->m_first != NULL) {
            *window = w;
        }
    }
    return *window != NULL ? (*window)->inm : ab_menu_fields;
}

// An arrow key in a menu: where the pointer goes, which selects the button
// there. False: there is no button on that side, and the key is the button's
// own (a slider). The engine itself knows only the mouse and the Tab key.
// key 0: the first button.
bool next_field(int key, ivec2 from, ivec2* to) {
    Jwindow*      window;
    InputManager* fields = menu_fields(&window);
    if (fields == NULL) {
        return false;
    }
    const ivec2 origin = window != NULL ? window->m_pos : ivec2(0, 0);
    struct box_t {
        int x1, y1, x2, y2;
    };
    const auto area = [&](ifield* f) {
        box_t b;
        f->area(b.x1, b.y1, b.x2, b.y2);
        return box_t{b.x1 + origin.x, b.y1 + origin.y, b.x2 + origin.x, b.y2 + origin.y};
    };
    ifield* at    = NULL;
    ifield* first = NULL;
    for (ifield* f = fields->m_first; f != NULL; f = f->next) {
        if (f->selectable()) {
            const box_t b = area(f);
            first         = first == NULL ? f : first;
            if (from.x >= b.x1 && from.x <= b.x2 && from.y >= b.y1 && from.y <= b.y2) {
                at = f;
            }
        }
    }
    ifield* best = at == NULL || key == 0 ? first : NULL;
    if (best == NULL) {
        const box_t a    = area(at);
        int         most = 1 << 30;
        for (ifield* f = fields->m_first; f != NULL; f = f->next) {
            if (f == at || !f->selectable()) {
                continue;
            }
            const box_t b  = area(f);
            const int   dx = (b.x1 + b.x2 - a.x1 - a.x2) / 2, dy = (b.y1 + b.y2 - a.y1 - a.y2) / 2;
            const int   along  = key == JK_LEFT ? -dx : key == JK_RIGHT ? dx : key == JK_UP ? -dy : dy;
            const int   across = abs(key == JK_LEFT || key == JK_RIGHT ? dy : dx);
            // On that side, and not past the corner.
            if (along > 2 && across <= along && along + 2 * across < most) {
                most = along + 2 * across;
                best = f;
            }
        }
    }
    if (best == NULL) {
        return false;
    }
    const box_t b = area(best);
    *to           = ivec2((b.x1 + b.x2) / 2, (b.y1 + b.y2) / 2);
    return true;
}

int axis(int value) {
    return value > -DEAD_ZONE && value < DEAD_ZONE ? 0 : value;
}

}  // namespace

// In the lower left corner of the main menu: the size of the view and its key.
void ab_menu_view() {
    if (ab_menu_fields == NULL || wm == NULL) {
        return;
    }
    JCFont* const font = wm->font();
    const ivec2   size = font->Size();
    const ivec2   at(3, yres - 2 * size.y - 4);
    const bool        same  = (ab_settings.larger_view != 0) == (xres == 400);
    const char* const wants = ab_settings.larger_view ? "400x240" : "320x200";
    char              line[2][20];
    snprintf(line[0], sizeof(line[0]), "%s %s", same ? "View" : "Next", wants);
    snprintf(line[1], sizeof(line[1]), "F4 changes");
    main_screen->Bar(at, at + ivec2(12 * size.x, 2 * size.y + 1), wm->black());
    for (int i = 0; i < 2; i++) {
        font->PutString(main_screen, at + ivec2(0, i * (size.y + 1)), line[i], wm->medium_color());
    }
    main_screen->AddDirty(at, at + ivec2(12 * size.x + 1, 2 * size.y + 2));
}

EventHandler::EventHandler(image* screen, palette* pal) {
    m_screen              = screen;
    m_pending             = 0;
    last_key              = 0;
    m_ignore_wheel_events = false;
    m_right_stick_x = m_right_stick_y = -1;
    m_pos                             = screen->Size() / 2;
    m_center                          = ivec2(0, 0);
    m_button                          = 0;

    // An arrow until the game has loaded its own: a triangle with an edge.
    const int     w = 7, h = 10;
    uint8_t       pixels[w * h];
    const uint8_t light = pal->brightest(1), dark = pal->darkest(1);
    for (int y = 0; y < h; y++) {
        const int width = y < 7 ? y + 1 : 10 - y;
        for (int x = 0; x < w; x++) {
            pixels[y * w + x] = x >= width ? 0 : x == 0 || x == width - 1 || y == h - 1 ? dark : light;
        }
    }
    image* arrow = new image(ivec2(w, h));
    for (int y = 0; y < h; y++) {
        memcpy(arrow->scan_line(y), pixels + y * w, w);
    }
    m_sprite = new Sprite(screen, arrow, m_pos);
    SysInit();
}

EventHandler::~EventHandler() {
    delete m_sprite;
}

void EventHandler::SysInit() {
}

void EventHandler::SysWarpMouse(ivec2) {
    // The pointer is m_pos: there is no other one to take along.
}

void EventHandler::flush_screen() {
    update_dirty(main_screen);
}

// One event of the platform becomes one or two in m_events. False: there was
// none.
int EventHandler::IsPending() {
    if (m_events.first() != NULL) {
        return m_pending = 1;
    }
    if (arrow_out) {
        // The menus skip a move that has another event behind it, and Enter
        // right after an arrow would press the button before. So once: nothing.
        arrow_out = false;
        return m_pending = 0;
    }

    const auto push = [this](int type, int key) {
        Event* ev        = new Event();
        ev->type         = type;
        ev->key          = key;
        ev->mouse_move   = m_pos;
        ev->mouse_button = m_button;
        ev->window       = NULL;
        Push(ev);
    };
    if (the_game != NULL) {
        ab_files_keep();  // the start is over: the engine asks for keys
    }
    ab_volume_save(false);
    const bool level = in_level();
    // A page without a button, such as the title or the end, goes on at any
    // key: a press from before it was there is not for it.
    Jwindow*   on_top;
    const bool film = !level && menu_fields(&on_top) == NULL;
    abp_input_page(!level, film ? 250 : 1000);
    const auto press = [&](int code) {
        if (!level && code >= JK_UP && code <= JK_RIGHT && next_field(code, m_pos, &m_pos)) {
            // Only that, and no key.
            push(EV_MOUSE_MOVE, 0);
            arrow_out = true;
        } else {
            push(EV_KEY, code);
        }
    };
    // Any number of keys may send one code: the engine sees the first press
    // and the last release.
    const auto send = [&](int code, bool down) {
        if (code >= AIM_LEFT && code <= AIM_DOWN) {
            aim_held[code - AIM_LEFT] = down;
            if (down) {
                angle_mode = true;
                sticks_aim = false;
            }
        } else if (code >= TOGGLE) {
            if (!down || (!level && code != LARGER_VIEW)) {
                return;
            }
            switch (code) {
                case TOGGLE:
                    if (mouse_used) {
                        mouse_used = false;
                    } else {
                        ab_settings.aim_keys = !ab_settings.aim_keys;
                        ab_settings_save();
                    }
                    show_keys();
                    break;
                case HELP: show_keys(); break;
                case LARGER_VIEW:
                    larger_view();
                    if (!level) {
                        push(EV_MOUSE_MOVE, 0);  // the menu shows a change after an event only
                    }
                    break;
                case QUICK_SAVE: quick_save(); break;
                default: quick_load(); break;
            }
        } else if (code > 0 && code <= JK_MAX_KEY) {
            if (down) {
                if (held[code]++ == 0) {
                    press(code);
                }
            } else if (held[code] > 0 && --held[code] == 0) {
                push(EV_KEYRELEASE, code);
            }
        }
    };
    const auto wheel = [&](bool up) {
        if (!m_ignore_wheel_events) {
            const int code = get_key_binding(up ? "b3" : "b4", 0);
            push(EV_KEY, code);
            push(EV_KEYRELEASE, code);
        }
    };

    if (level != was_playing) {
        // The keys mean something else from here on. What is still down is
        // let go, and the engine forgets it too.
        was_playing = level;
        for (int code = 0; code <= JK_MAX_KEY; code++) {
            if (held[code] > 0) {
                held[code] = 0;
                push(EV_KEYRELEASE, code);
            }
        }
        memset(sent_by, 0, sizeof(sent_by));
        memset(aim_held, 0, sizeof(aim_held));
        pad_was = 0;
        if (level) {
            // For the record of a run by script: which level it was in.
            fprintf(stderr, "In %s\n", current_level->name());
            static bool told;
            if (!told) {
                told       = true;
                angle_mode = !mouse_used;
                show_keys();
            }
        } else {
            angle_mode = false;
        }
    }
    // A menu or a window that opens: without a mouse the pointer goes to its
    // first button, so that Enter works at once.
    static InputManager* menu_was;
    Jwindow*             window;
    InputManager*        menu = level ? NULL : menu_fields(&window);
    if (menu != menu_was) {
        menu_was = menu;
        if (menu != NULL && !mouse_used && next_field(0, m_pos, &m_pos)) {
            push(EV_MOUSE_MOVE, 0);
        }
    }

    abp_event_t in;
    while (m_events.first() == NULL && abp_poll(&in)) {
        switch (in.type) {
            case ABP_QUIT: ab_exit(0);
            case ABP_KEY_DOWN:
            case ABP_KEY_UP: {
                const uint32_t scancode = in.code & 255;
                static bool    shift;
                if (scancode == 225 || scancode == 229) {
                    shift = in.type == ABP_KEY_DOWN;
                }
                if (in.type == ABP_KEY_DOWN) {
                    const int code = level ? level_code(scancode) : plain_code(scancode, shift);
                    if (sent_by[scancode] == code && !level && code > 0) {
                        press(code);  // a repeat: the menus use it
                    } else if (sent_by[scancode] == 0 && code > 0) {
                        sent_by[scancode] = code;
                        send(code, true);
                    }
                } else if (sent_by[scancode] != 0) {
                    const int code    = sent_by[scancode];
                    sent_by[scancode] = 0;
                    send(code, false);
                }
                break;
            }
            case ABP_MOVE: {
                const float scale = MOUSE_SPEED * (float)xres / 320.0f;
                rest_x += (float)in.dx * scale;
                rest_y += (float)in.dy * scale;
                const int dx = (int)rest_x, dy = (int)rest_y;
                rest_x -= (float)dx;
                rest_y -= (float)dy;
                if (dx != 0 || dy != 0) {
                    mouse_used = true;
                    angle_mode = false;
                    m_pos      = Max(ivec2(0, 0), Min(m_pos + ivec2(dx, dy), m_screen->Size() - ivec2(1, 1)));
                    push(EV_MOUSE_MOVE, 0);
                }
                break;
            }
            case ABP_BUTTON_DOWN:
            case ABP_BUTTON_UP: {
                const int bit = in.code == 1 ? LEFT_BUTTON : in.code == 3 ? RIGHT_BUTTON : 0;
                if (in.code == 2 && in.type == ABP_BUTTON_DOWN) {
                    wheel(false);
                } else if (bit != 0) {
                    m_button = in.type == ABP_BUTTON_DOWN ? m_button | bit : m_button & ~bit;
                    push(EV_MOUSE_BUTTON, 0);
                }
                break;
            }
            case ABP_WHEEL: wheel(in.dy > 0); break;
            default: break;
        }
    }

    // The gamepad, and the aim: at most once in 10 ms.
    const uint32_t now = abp_ticks_ms();
    uint32_t       ms  = now - last_ms;
    if (ms >= 10 && !arrow_out) {
        last_ms = now;
        ms      = ms > 100 ? 100 : ms;
        abp_pad_t pad;
        abp_pad(&pad);
        const int lx = axis(pad.lx), ly = axis(pad.ly), rx = axis(pad.rx), ry = axis(pad.ry);

        uint32_t buttons = pad.buttons;
        buttons |= (lx < 0 ? ABP_PAD_LEFT : lx > 0 ? ABP_PAD_RIGHT : 0);
        // In a level up is a jump and down is a switch: not by a stick that
        // is mostly to the side.
        const int steep = level ? 16000 : 0;
        buttons |= (ly < -steep ? ABP_PAD_UP : ly > steep ? ABP_PAD_DOWN : 0);

        const struct {
            uint32_t button;
            int      in_level, in_menu;
        } map[] = {
            {ABP_PAD_LEFT, JK_LEFT, JK_LEFT},
            {ABP_PAD_RIGHT, JK_RIGHT, JK_RIGHT},
            {ABP_PAD_UP, JK_UP, JK_UP},
            {ABP_PAD_DOWN, JK_DOWN, JK_DOWN},
            {ABP_PAD_A, JK_UP, JK_ENTER},
            {ABP_PAD_B, JK_DOWN, JK_ESC},
            {ABP_PAD_X, get_key_binding("b1", 0), JK_SPACE},
            {ABP_PAD_Y, get_key_binding("b4", 0), JK_SPACE},
            {ABP_PAD_LB, get_key_binding("b3", 0), JK_UP},
            {ABP_PAD_RB, get_key_binding("b4", 0), JK_DOWN},
            {ABP_PAD_LT, get_key_binding("b1", 0), -1},
            {ABP_PAD_RT, get_key_binding("b2", 0), -1},
            {ABP_PAD_START, JK_ESC, JK_ENTER},
            {ABP_PAD_BACK, 'p', JK_ESC},
        };
        for (const auto& m : map) {
            const bool is = (buttons & m.button) != 0, was = (pad_was & m.button) != 0;
            if (is != was) {
                send(level ? m.in_level : m.in_menu, is);
            }
        }
        if (!level && ((buttons ^ pad_was) & ABP_PAD_RT)) {
            m_button = buttons & ABP_PAD_RT ? m_button | LEFT_BUTTON : m_button & ~LEFT_BUTTON;
            push(EV_MOUSE_BUTTON, 0);
        }
        pad_was = buttons;

        const ivec2 before = m_pos;
        if (level) {
            const float step = AIM_SPEED * (float)ms / 1000.0f;
            const int   kx = (int)aim_held[1] - (int)aim_held[0], ky = (int)aim_held[2] - (int)aim_held[3];
            if (rx != 0 || ry != 0) {
                angle_mode = sticks_aim = true;
                angle                   = atan2f((float)-ry, (float)rx);
                aim_ms                  = now;
            } else if (kx != 0 || ky != 0) {
                angle  = turn_to(angle, atan2f((float)ky, (float)kx), step);
                aim_ms = now;
            } else if (angle_mode && now - aim_ms > 700 && !held[get_key_binding("b2", 0)]) {
                const int walk = (held[JK_RIGHT] > 0) - (held[JK_LEFT] > 0);
                if (walk != 0 && cosf(angle) * (float)walk < -0.05f) {
                    angle = remainderf(PI_F - angle, 2 * PI_F);
                }
            }
            if (angle_mode && m_right_stick_x >= 0) {
                // Along the line to the edge of the view, not past it: that
                // would change the angle.
                const float dx = cosf(angle), dy = -sinf(angle);
                const float cx = (float)m_right_stick_x, cy = (float)(m_right_stick_y - AIM_HEIGHT);
                float       r  = AIM_RADIUS;
                const ivec2 a = player_list->m_aa, b = player_list->m_bb;
                if (dx > 0.01f) r = fminf(r, ((float)b.x - cx) / dx);
                if (dx < -0.01f) r = fminf(r, ((float)a.x - cx) / dx);
                if (dy > 0.01f) r = fminf(r, ((float)b.y - cy) / dy);
                if (dy < -0.01f) r = fminf(r, ((float)a.y - cy) / dy);
                r     = fmaxf(r, 0);
                m_pos = Max(ivec2(0, 0), Min(ivec2((int)lroundf(cx + dx * r), (int)lroundf(cy + dy * r)),
                                             m_screen->Size() - ivec2(1, 1)));
            }
        } else if (rx != 0 || ry != 0) {
            const float speed = 200.0f * (float)xres / 320.0f * (float)ms / 1000.0f / 32767.0f;
            rest_x += (float)rx * speed;
            rest_y += (float)ry * speed;
            const int dx = (int)rest_x, dy = (int)rest_y;
            rest_x -= (float)dx;
            rest_y -= (float)dy;
            m_pos = Max(ivec2(0, 0), Min(m_pos + ivec2(dx, dy), m_screen->Size() - ivec2(1, 1)));
        }
        if (m_pos != before) {
            push(EV_MOUSE_MOVE, 0);
        }
    }
    return m_pending = m_events.first() != NULL;
}

void EventHandler::Get(Event& ev) {
    while (!IsPending()) {
        abp_delay_ms(2);
    }
    Event* first = (Event*)m_events.first();
    ev           = *first;
    m_events.unlink(first);
    delete first;
    m_pending = m_events.first() != NULL;
}
