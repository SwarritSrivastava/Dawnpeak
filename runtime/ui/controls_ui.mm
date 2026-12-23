// The Controls page (runtime/input_bind.h), shared by the in-game menu's Controls tab (menu.mm) and the start screen's
// settings: a picture of the device in use, lit as its keys and buttons are pressed, and what each input does with the
// key or button bound to it. The page follows the player: a key press shows the keyboard and mouse, a controller's
// button the controller, in its own button names; the two tabs on top switch by hand (the mouse never does: it is
// needed to click them). Select a row, then press the new button / key (Esc or 5 s without a press cancels; a button
// already in use swaps over). Drawn in whichever ImGui context is current.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "i18n.h"
#include "imgui.h"

extern "C" {
#include "../game.h"
#include "../input_bind.h"
#include "../settings.h"
}

static const ImU32 kGold = IM_COL32(236, 194, 84, 255), kDark = IM_COL32(24, 25, 22, 255), kPlate = IM_COL32(50, 52, 47, 255),
                   kKey = IM_COL32(74, 77, 70, 255), kFree = IM_COL32(38, 40, 36, 255), kText = IM_COL32(240, 236, 224, 255),
                   kDim = IM_COL32(150, 150, 138, 255);

// What the game does with an input, as its own Game Controls page has it ("": nothing; the input's name is shown)
static const char *action(int slot) {
    switch (slot) {
    case BIND_A: return "Talk / Investigate";
    case BIND_B: return "Crouch / Rise";
    case BIND_X: return "Items / Pok\xC3\xA9mon";
    case BIND_Y: return "Dodge";
    case BIND_L: return "Previous item";
    case BIND_R: return "Next item";
    case BIND_ZL: return "Focus on target";
    case BIND_ZR: return "Aim / Throw";
    case BIND_PLUS: return "Ride Pok\xC3\xA9mon";
    case BIND_MINUS: return "Arc Phone";
    case BIND_UP: return "Satchel";
    case BIND_DOWN: return "Pokédex";
    case BIND_LEFT: case BIND_RIGHT: return "Other mount";
    case BIND_LSTICK: return "Dash";
    default: return "";
    }
}

// The binding a picture's key or button belongs to: the row the cursor is on, a held one, one the game uses, a free one
struct Look { ImU32 fill, text; bool ring; };
static int g_hot = -1;  // the row under the cursor (last frame's)
static Look look(int dev, int host, bool held) {
    bool bound = false, hot = false;
    for (int i = 0; i < BIND_KEY_COUNT; i++)
        if ((dev == BIND_DEV_KEY || bind_pad_slot(i)) && (dev == BIND_DEV_KEY ? g_bind_key : g_bind_pad)[i] == host)
            bound = true, hot |= i == g_hot;
    if (held) return {kGold, kDark, true};
    return {bound ? kKey : kFree, bound ? kText : IM_COL32(110, 110, 102, 255), hot};
}

static void centred(ImDrawList *dl, ImVec2 c, const char *s, float size, float max_w, ImU32 col) {
    ImVec2 t = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, s);
    if (t.x > max_w) size *= max_w / t.x, t = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, s);
    dl->AddText(ImGui::GetFont(), size, ImVec2(c.x - t.x / 2, c.y - t.y / 2), col, s);
}

static void plate(ImDrawList *dl, ImVec2 a, ImVec2 b, float r, const char *s, float size, Look l) {
    dl->AddRectFilled(a, b, l.fill, r);
    if (l.ring) dl->AddRect(a, b, kGold, r, 0, 2.5f);
    centred(dl, ImVec2((a.x + b.x) / 2, (a.y + b.y) / 2), s, size, b.x - a.x - size * 0.4f, l.text);
}

// ---- the controller, in its own layout and names
static void draw_pad(ImDrawList *dl, ImVec2 o, float w, float h, int fam) {
    uint32_t held;
    float ax[6];
    input_pad_held(&held, ax);
    float u = fminf(h / 10.4f, w / 20);
    ImVec2 c(o.x + w / 2, o.y + h * 0.53f);
    auto at = [&](float x, float y) { return ImVec2(c.x + x * u, c.y + y * u); };
    auto on = [&](int b) { return look(BIND_DEV_PAD, b, held >> b & 1); };
    for (int s = -1; s <= 1; s += 2) dl->AddCircleFilled(at(s * 5.9f, 2.1f), 2.7f * u, kPlate, 48);  // (grips, under the body)
    dl->AddRectFilled(at(-7.6f, -2.7f), at(7.6f, 3.2f), kPlate, 2.6f * u);
    static const char *const side[3][4] = {{"L", "R", "ZL", "ZR"}, {"LB", "RB", "LT", "RT"}, {"L1", "R1", "L2", "R2"}};
    for (int s = 0; s < 2; s++) {
        float x = s ? 5.2f : -5.2f;
        plate(dl, at(x - 1.7f, -4.9f), at(x + 1.7f, -3.8f), 0.4f * u, side[fam][2 + s], 0.95f * u, on(s ? PADB_RTRIGGER : PADB_LTRIGGER));
        plate(dl, at(x - 2.0f, -3.6f), at(x + 2.0f, -2.6f), 0.4f * u, side[fam][s], 0.9f * u,
              on(s ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    }
    ImVec2 pad(fam == 2 ? -5.1f : -2.7f, fam == 2 ? -0.4f : 1.7f), ls(fam == 2 ? -2.7f : -5.1f, fam == 2 ? 1.7f : -0.4f), rs(2.7f, 1.7f);
    for (int s = 0; s < 2; s++) {  // the sticks, tilted as they are held
        ImVec2 q = s ? rs : ls;
        Look l = on(s ? SDL_GAMEPAD_BUTTON_RIGHT_STICK : SDL_GAMEPAD_BUTTON_LEFT_STICK);
        float x = ax[s * 2], y = ax[s * 2 + 1];
        bool moved = x * x + y * y > 0.04f;
        dl->AddCircleFilled(at(q.x, q.y), 1.35f * u, kDark, 40);
        ImVec2 k = at(q.x + x * 0.45f, q.y + y * 0.45f);
        dl->AddCircleFilled(k, 0.95f * u, l.fill, 40);
        if (l.ring || moved) dl->AddCircle(k, 0.95f * u, kGold, 40, 2.5f);
        centred(dl, k, s ? "R" : "L", 0.9f * u, 2 * u, l.text);
    }
    static const struct { int b; float x, y; } arms[4] = {{SDL_GAMEPAD_BUTTON_DPAD_UP, 0, -0.85f}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0, 0.85f},
                                                          {SDL_GAMEPAD_BUTTON_DPAD_LEFT, -0.85f, 0}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0.85f, 0}};
    dl->AddRectFilled(at(pad.x - 0.45f, pad.y - 0.45f), at(pad.x + 0.45f, pad.y + 0.45f), kKey);
    for (auto &a : arms) plate(dl, at(pad.x + a.x - 0.42f, pad.y + a.y - 0.42f), at(pad.x + a.x + 0.42f, pad.y + a.y + 0.42f), 0.12f * u, "", u, on(a.b));
    static const char *const face[2][4] = {{"B", "A", "Y", "X"}, {"A", "B", "X", "Y"}};  // (south, east, west, north)
    static const float fx[4] = {0, 1.25f, -1.25f, 0}, fy[4] = {1.25f, 0, 0, -1.25f};
    for (int i = 0; i < 4; i++) {
        Look l = on(SDL_GAMEPAD_BUTTON_SOUTH + i);
        ImVec2 p = at(5.1f + fx[i], -0.4f + fy[i]);
        float r = 0.72f * u, k = 0.3f * u, t = fmaxf(1.5f, 0.09f * u);
        dl->AddCircleFilled(p, r, l.fill, 32);
        if (l.ring) dl->AddCircle(p, r, kGold, 32, 2.5f);
        if (fam != 2) centred(dl, p, face[fam][i], 0.95f * u, 2 * r, l.text);
        else if (i == 0) dl->AddLine(ImVec2(p.x - k, p.y - k), ImVec2(p.x + k, p.y + k), l.text, t), dl->AddLine(ImVec2(p.x - k, p.y + k), ImVec2(p.x + k, p.y - k), l.text, t);
        else if (i == 1) dl->AddCircle(p, k * 1.1f, l.text, 24, t);
        else if (i == 2) dl->AddRect(ImVec2(p.x - k, p.y - k), ImVec2(p.x + k, p.y + k), l.text, 0, 0, t);
        else dl->AddTriangle(ImVec2(p.x, p.y - k * 1.2f), ImVec2(p.x - k * 1.15f, p.y + k * 0.8f), ImVec2(p.x + k * 1.15f, p.y + k * 0.8f), l.text, t);
    }
    for (int s = 0; s < 2; s++) {
        Look l = on(s ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_BACK);
        ImVec2 a = at(s ? 1.1f : -2.1f, -1.4f), b = at(s ? 2.1f : -1.1f, -0.75f);
        plate(dl, a, b, 0.32f * u, fam ? "" : s ? "+" : "-", 0.9f * u, l);
    }
}

// ---- the keyboard's main block and the mouse
struct Cap { int sc; float w; const char *s; };
static const Cap k_rows[5][15] = {
    {{53, 1, "`"}, {30, 1, "1"}, {31, 1, "2"}, {32, 1, "3"}, {33, 1, "4"}, {34, 1, "5"}, {35, 1, "6"}, {36, 1, "7"}, {37, 1, "8"}, {38, 1, "9"}, {39, 1, "0"}, {45, 1, "-"}, {46, 1, "="}, {42, 2, "Bksp"}, {}},
    {{43, 1.5f, "Tab"}, {20, 1, "Q"}, {26, 1, "W"}, {8, 1, "E"}, {21, 1, "R"}, {23, 1, "T"}, {28, 1, "Y"}, {24, 1, "U"}, {12, 1, "I"}, {18, 1, "O"}, {19, 1, "P"}, {47, 1, "["}, {48, 1, "]"}, {49, 1.5f, "\\"}, {}},
    {{57, 1.8f, "Caps"}, {4, 1, "A"}, {22, 1, "S"}, {7, 1, "D"}, {9, 1, "F"}, {10, 1, "G"}, {11, 1, "H"}, {13, 1, "J"}, {14, 1, "K"}, {15, 1, "L"}, {51, 1, ";"}, {52, 1, "'"}, {40, 2.2f, "Enter"}, {}},
    {{225, 2.3f, "Shift"}, {29, 1, "Z"}, {27, 1, "X"}, {6, 1, "C"}, {25, 1, "V"}, {5, 1, "B"}, {17, 1, "N"}, {16, 1, "M"}, {54, 1, ","}, {55, 1, "."}, {56, 1, "/"}, {229, 2.7f, "Shift"}, {}},
    {{224, 1.4f, "Ctrl"}, {227, 1.2f, "Win"}, {226, 1.3f, "Alt"}, {44, 6, "Space"}, {230, 1.3f, "Alt"}, {228, 1.4f, "Ctrl"}, {80, 0.8f, "<"}, {82, 0.8f, "^"}, {81, 0.8f, "v"}, {79, 0.8f, ">"}, {}},
};
static void draw_keyboard(ImDrawList *dl, ImVec2 o, float w, float h) {
    float k = fminf(h / 5.2f, w / 20), gap = k * 0.06f, x0 = o.x + (w - k * 19) / 2, y0 = o.y + (h - k * 5) / 2;
    for (int r = 0; r < 5; r++) {
        float x = x0;
        for (const Cap *c = k_rows[r]; c->sc; c++) {  // (names as the player's layout has them)
            const char *s = c->s;
            if (!s[1]) {
                const char *n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)c->sc, SDL_KMOD_NONE, false));
                if (n && n[0] && c->sc < 79 && strlen(n) <= 2) s = n;
            }
            plate(dl, ImVec2(x + gap, y0 + r * k + gap), ImVec2(x + c->w * k - gap, y0 + (r + 1) * k - gap), k * 0.16f, s,
                  k * (s[1] ? 0.36f : 0.46f), look(BIND_DEV_KEY, c->sc, input_key_held(c->sc)));
            x += c->w * k;
        }
    }
    float mx = x0 + 17.4f * k, mw = 1.35f * k, top = y0 + 0.5f * k, bot = y0 + 4.5f * k, split = top + 1.6f * k;
    auto m = [&](int b) { return look(BIND_DEV_KEY, BIND_MOUSE + b, input_key_held(BIND_MOUSE + b)); };
    dl->AddRectFilled(ImVec2(mx - mw, top), ImVec2(mx + mw, bot), kPlate, mw);
    Look l = m(1), r = m(3), mid = m(2);
    dl->AddRectFilled(ImVec2(mx - mw, top), ImVec2(mx - gap, split), l.fill, mw, ImDrawFlags_RoundCornersTopLeft);
    dl->AddRectFilled(ImVec2(mx + gap, top), ImVec2(mx + mw, split), r.fill, mw, ImDrawFlags_RoundCornersTopRight);
    if (l.ring) dl->AddRect(ImVec2(mx - mw, top), ImVec2(mx - gap, split), kGold, mw, ImDrawFlags_RoundCornersTopLeft, 2.5f);
    if (r.ring) dl->AddRect(ImVec2(mx + gap, top), ImVec2(mx + mw, split), kGold, mw, ImDrawFlags_RoundCornersTopRight, 2.5f);
    dl->AddRectFilled(ImVec2(mx - 0.34f * k, top + 0.36f * k), ImVec2(mx + 0.34f * k, top + 1.34f * k), kDark, 0.34f * k);
    plate(dl, ImVec2(mx - 0.25f * k, top + 0.45f * k), ImVec2(mx + 0.25f * k, top + 1.25f * k), 0.25f * k, "", k, mid);
    for (int b = 4; b <= 5; b++) {
        float y = split + (b == 5 ? 0.25f : 0.95f) * k;
        plate(dl, ImVec2(mx - mw - 0.12f * k, y), ImVec2(mx - mw + 0.2f * k, y + 0.6f * k), 0.1f * k, "", k, m(b));
    }
}

// ---- one binding: what it does on the left, its key or button on the right
static void binding_row(int dev, int slot, int fam, int cap_dev, int cap_slot, int ms_left, bool held) {
    bool waiting = cap_dev == dev && cap_slot == slot, fixed = dev == BIND_DEV_PAD && !bind_pad_slot(slot);
    ImGui::PushID(dev * 100 + slot);
    float fs = ImGui::GetFontSize(), h = fs * 1.75f, w = ImGui::GetContentRegionAvail().x, pad = fs * 0.45f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));  // (the row's own border shows the selection)
    ImGui::BeginDisabled(fixed);
    if (ImGui::InvisibleButton("##bind", ImVec2(w, h), ImGuiButtonFlags_EnableNav)) {
        if (waiting) bind_capture_cancel();
        else bind_capture_begin(dev, slot);
    }
    ImGui::EndDisabled();
    ImGui::PopStyleColor();
    bool sel = !fixed && (ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible));
    if (sel) g_hot = slot;
    if (waiting && !ImGui::IsItemVisible()) ImGui::SetScrollHereY(0.5f);  // (a capture started by a test hook)

    const int16_t *t = dev == BIND_DEV_PAD ? g_bind_pad : g_bind_key;
    bool dup = false;  // the same button / key on two inputs (a hand-edited dawnpeak.ini)
    for (int i = 0; i < BIND_KEY_COUNT && !fixed; i++)
        dup |= i != slot && (dev == BIND_DEV_KEY || bind_pad_slot(i)) && t[i] == t[slot] && t[slot] > (dev == BIND_DEV_PAD ? -1 : 0);
    char cap[96];
    if (waiting) snprintf(cap, sizeof cap, "%s  %d", tr(dev == BIND_DEV_PAD ? "Press a button..." : "Press a key..."), (ms_left + 999) / 1000);
    else snprintf(cap, sizeof cap, "%s", tr(fixed ? (slot < BIND_RS_UP ? "Left stick" : "Right stick") :
                                            dev == BIND_DEV_PAD ? bind_pad_label(t[slot], fam) : bind_key_label(t[slot])));

    ImDrawList *dl = ImGui::GetWindowDrawList();
    float r = fs * 0.27f, ty = p.y + (h - fs) / 2;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), sel ? IM_COL32(255, 255, 255, 22) : IM_COL32(0, 0, 0, 40), r);
    if (sel || waiting) dl->AddRect(p, ImVec2(p.x + w, p.y + h), kGold, r, 0, 2);
    // the keycap: gold while held, or its text gold when it isn't the default; red when used twice
    float cw = fmaxf(ImGui::CalcTextSize(cap).x + fs * 0.9f, h - pad), cx1 = p.x + w - pad, cx0 = cx1 - cw;
    ImU32 fill = waiting ? IM_COL32(140, 107, 31, 255) : held ? kGold : dup ? IM_COL32(140, 41, 31, 255) : fixed ? 0 : kKey;
    ImU32 text = held && !waiting ? kDark : fixed ? kDim : !bind_is_default_slot(dev, slot) ? kGold : kText;
    dl->AddRectFilled(ImVec2(cx0, p.y + pad * 0.5f), ImVec2(cx1, p.y + h - pad * 0.5f), fill, r);
    dl->AddText(ImVec2(cx0 + (cw - ImGui::CalcTextSize(cap).x) / 2, ty), text, cap);
    // what it does, then the Switch's name for it
    const char *act = action(slot), *name = tr(bind_input_name(slot));
    dl->PushClipRect(p, ImVec2(cx0 - pad, p.y + h), true);
    const char *first = act[0] ? tr(act) : name;
    dl->AddText(ImVec2(p.x + pad, ty), kText, first);
    if (act[0]) dl->AddText(ImGui::GetFont(), fs * 0.8f, ImVec2(p.x + pad + ImGui::CalcTextSize(first).x + fs * 0.6f, ty + fs * 0.14f), kDim, name);
    dl->PopClipRect();
    ImGui::PopID();
}

static bool device_tab(const char *label, const char *detail, bool on, float w) {
    float fs = ImGui::GetFontSize(), h = fs * 1.9f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));
    bool hit = ImGui::InvisibleButton(label, ImVec2(w, h), ImGuiButtonFlags_EnableNav);
    ImGui::PopStyleColor();
    bool sel = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), on ? IM_COL32(236, 194, 84, 40) : IM_COL32(0, 0, 0, 40), fs * 0.27f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), on ? kGold : IM_COL32(255, 255, 255, sel ? 120 : 38), fs * 0.27f, 0, on || sel ? 2.0f : 1.0f);
    dl->PushClipRect(p, ImVec2(p.x + w - fs * 0.4f, p.y + h), true);
    dl->AddText(ImVec2(p.x + fs * 0.6f, p.y + (h - fs) / 2), on ? kGold : kText, tr(label));
    if (detail && detail[0])
        dl->AddText(ImGui::GetFont(), fs * 0.8f, ImVec2(p.x + fs * 1.3f + ImGui::CalcTextSize(tr(label)).x, p.y + (h - fs) / 2 + fs * 0.14f), kDim, detail);
    dl->PopClipRect();
    return hit;
}

// The device the page shows: the one a button was last pressed on
static int follow_device(int capturing, uint32_t held, const float *ax) {
    static int view = BIND_DEV_KEY, last_frame = -2;
    static bool pad_was, key_was;
    int frame = ImGui::GetFrameCount();
    if (frame - last_frame > 1) {  // (just opened)
        view = input_last_device() == DEVICE_PAD ? BIND_DEV_PAD : BIND_DEV_KEY;
        pad_was = key_was = false;
    }
    last_frame = frame;
    bool pad_on = held || fabsf(ax[0]) > 0.6f || fabsf(ax[1]) > 0.6f || fabsf(ax[2]) > 0.6f || fabsf(ax[3]) > 0.6f, key_on = false;
    for (int i = 1; i < SDL_SCANCODE_COUNT && !key_on; i++) key_on = input_key_held(i);
    if (capturing >= 0) view = capturing;
    else if (pad_on && !pad_was) view = BIND_DEV_PAD;
    else if (key_on && !key_was) view = BIND_DEV_KEY;
    pad_was = pad_on, key_was = key_on;

    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    const char *name = ids && n > 0 ? SDL_GetGamepadNameForID(ids[0]) : NULL;
    char detail[160];
    snprintf(detail, sizeof detail, "%s", n > 0 ? name ? name : tr("connected") : tr("Not connected"));
    SDL_free(ids);
    float gap = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - gap) / 2;
    if (device_tab("Keyboard & mouse", "", view == BIND_DEV_KEY, w)) view = BIND_DEV_KEY;
    ImGui::SameLine();
    if (device_tab("Controller", detail, view == BIND_DEV_PAD, w)) view = BIND_DEV_PAD;
    return view;
}

extern "C" void controls_bindings_draw(float scale) {
    (void)scale;
    int fam = bind_label_family() % 3, cd, cs, ms;
    if (!bind_capture_active(&cd, &cs, &ms)) cd = cs = -1;
    uint32_t held;
    float ax[6];
    input_pad_held(&held, ax);
    int dev = follow_device(cd, held, ax);

    float fs = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x, h = fminf(fs * 9.5f, w * 0.3f);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(0, 0, 0, 60), fs * 0.27f);
    ImVec2 in(p.x + fs * 0.4f, p.y + fs * 0.4f);
    if (dev == BIND_DEV_PAD) draw_pad(dl, in, w - fs * 0.8f, h - fs * 0.8f, fam);
    else draw_keyboard(dl, in, w - fs * 0.8f, h - fs * 0.8f);
    ImGui::Dummy(ImVec2(w, h));
    g_hot = -1;

    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", tr("Select a binding, then press the new button or key. Esc (or 5 seconds) cancels. A button "
                                 "that's already in use swaps with the old one."));
    ImGui::PopTextWrapPos();

    // a finished capture: say what happened, keep dawnpeak.ini current
    static int seen_serial = -1;
    static char msg[400];
    int rdev, rslot, rother, serial;
    int kind = bind_last_result(&rdev, &rslot, &rother, &serial);
    if (seen_serial < 0) seen_serial = serial;
    if (serial != seen_serial) {
        seen_serial = serial;
        const char *now = rslot < 0 ? "" : tr(rdev == BIND_DEV_PAD ? bind_pad_label(g_bind_pad[rslot], fam) : bind_key_label(g_bind_key[rslot]));
        if (kind == 5)
            snprintf(msg, sizeof msg, "%s", tr(rdev == BIND_DEV_PAD ? "Controller bindings reset to the defaults."
                                                                     : "Keyboard bindings reset to the defaults."));
        else if (kind == 1) snprintf(msg, sizeof msg, tr("%s is now %s."), tr(bind_input_name(rslot)), now);
        else if (kind == 2)
            snprintf(msg, sizeof msg, tr("%s is now %s; %s moved to %s (swapped)."), tr(bind_input_name(rslot)), now,
                     tr(bind_input_name(rother)), tr(rdev == BIND_DEV_PAD ? bind_pad_label(g_bind_pad[rother], fam) : bind_key_label(g_bind_key[rother])));
        else if (kind == 3) snprintf(msg, sizeof msg, tr("Cancelled: %s unchanged."), tr(bind_input_name(rslot)));
        else if (kind == 4) snprintf(msg, sizeof msg, tr("Nothing pressed: %s unchanged."), tr(bind_input_name(rslot)));
        if (kind == 1 || kind == 2 || kind == 5) settings_save();
    }
    if (msg[0]) ImGui::TextColored(ImVec4(0.93f, 0.76f, 0.33f, 1), "%s", msg);

    // the game's actions, then the rest of the inputs, in two columns
    static const int order[] = {BIND_A, BIND_B, BIND_Y, BIND_LSTICK, BIND_ZL, BIND_ZR, BIND_L, BIND_R, BIND_X, BIND_PLUS, BIND_UP,
                                BIND_MINUS, BIND_DOWN, BIND_RSTICK, BIND_LEFT, BIND_RIGHT, BIND_LS_UP, BIND_LS_DOWN, BIND_LS_LEFT,
                                BIND_LS_RIGHT, BIND_RS_UP, BIND_RS_DOWN, BIND_RS_LEFT, BIND_RS_RIGHT, BIND_WALK};
    if (ImGui::BeginTable("##binds", 2, ImGuiTableFlags_SizingStretchSame)) {
        for (int slot : order) {
            if (dev == BIND_DEV_PAD && !bind_pad_slot(slot)) continue;  // (a controller's sticks are the sticks)
            ImGui::TableNextColumn();
            int host = (dev == BIND_DEV_PAD ? g_bind_pad : g_bind_key)[slot];
            binding_row(dev, slot, fam, cd, cs, ms, dev == BIND_DEV_KEY ? input_key_held(host) : host >= 0 && (held >> host & 1));
        }
        ImGui::EndTable();
    }
    ImGui::BeginDisabled(bind_is_default(dev));
    if (ImGui::Button(tr(dev == BIND_DEV_PAD ? "Reset controller to defaults" : "Reset keyboard to defaults"))) {
        bind_capture_cancel();
        bind_reset(dev);
    }
    ImGui::EndDisabled();
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", tr("Bindings apply to the game only. This menu always opens with F1 or Esc, the controller's "
                                 "Back + Start held together, or its Home / Guide button. Arrow keys that aren't bound act "
                                 "as the left stick, Enter as A."));
    ImGui::PopTextWrapPos();
}
