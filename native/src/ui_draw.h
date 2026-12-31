// GDI+ drawing in the manner of FFXV's own menus: navy bands, gold titles,
// notched rows, a pointing hand on a line of blue light, and round party plates.
// Everything here is drawn from scratch. No image or font of the game is used.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
// gdiplus.h expects min and max in its own namespace.
namespace Gdiplus { using std::min; using std::max; }
#include <objidl.h>
#include <gdiplus.h>
#include <memory>

namespace lt {
namespace ui {
using namespace Gdiplus;
constexpr ARGB White = 0xFFFFFFFF, Soft = 0xFFC9CEDF, Off = 0xFF7D8092, Gold = 0xFFFFF3A6, Navy = 0xE0141A32, NavyLine = 0xFF48517A,
               RowFill = 0xC80A0A20, RowEdge = 0xB0767690, Teal = 0xFF9FE8DC, Amber = 0xFFFFD98A, Red = 0xFFFF9C8E;
enum Face { Thin, Menu, Faces };
enum Align { Left, Centre, Right };

class Canvas {
    std::unique_ptr<PrivateFontCollection> fonts_[Faces]; std::unique_ptr<FontFamily> families_[Faces], other_; ULONG_PTR token_{};
    bool load(Face f, HMODULE module, int id) {
        const HRSRC r = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10)); if (!r) return false;
        fonts_[f] = std::make_unique<PrivateFontCollection>();
        if (fonts_[f]->AddMemoryFont(LockResource(LoadResource(module, r)), INT(SizeofResource(module, r))) != Ok) return false;
        families_[f] = std::make_unique<FontFamily>(); INT found = 0;
        return fonts_[f]->GetFamilies(1, families_[f].get(), &found) == Ok && found == 1;
    }
    // The menu font covers western letters. Names in other scripts use Segoe UI, which Windows extends.
    const FontFamily* pick(const wchar_t* t, Face f) const {
        for (; *t; t++) if (*t > 0xFF && !(*t >= 0x2010 && *t <= 0x203A)) return other_.get();
        return families_[f] ? families_[f].get() : other_.get();
    }
    static std::wstring wide(const char* t) { wchar_t w[256]; if (!MultiByteToWideChar(CP_UTF8, 0, t, -1, w, 256)) w[0] = 0; w[255] = 0; return w; }
    static std::wstring spaced(const wchar_t* t) { std::wstring s; for (; *t; t++) { s += *t; if (*t == L' ') s += L' '; } return s; } // the game sets words far apart
public:
    Graphics* g{}; float s = 1;
    bool start(HMODULE module) {
        GdiplusStartupInput in; if (GdiplusStartup(&token_, &in, nullptr) != Ok) return false;
        for (const wchar_t* n : {L"Segoe UI", L"Open Sans"}) { other_ = std::make_unique<FontFamily>(n); if (other_->IsAvailable()) break; }
        if (!other_->IsAvailable()) other_.reset(FontFamily::GenericSansSerif()->Clone());
        for (int f = 0; f < Faces; f++) if (!load(Face(f), module, 101 + f)) families_[f].reset();
        return true;
    }
    void begin(Graphics& to, float scale) { g = &to; s = scale; to.SetSmoothingMode(SmoothingModeAntiAlias); to.SetTextRenderingHint(TextRenderingHintAntiAlias); to.SetPixelOffsetMode(PixelOffsetModeHalf); }
    RectF box(float x, float y, float w, float h) const { return {std::round(x * s), std::round(y * s), std::round(w * s), std::round(h * s)}; }
    float hair() const { return std::max(1.f, std::round(s)); }
    void fill(RectF r, ARGB c) { SolidBrush b{Color(c)}; g->FillRectangle(&b, r); }
    void shade(RectF r, ARGB a, ARGB b, bool across = false) {
        if (r.Width <= 0 || r.Height <= 0) return;
        LinearGradientBrush brush(RectF(r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2), Color(a), Color(b), across ? LinearGradientModeHorizontal : LinearGradientModeVertical);
        g->FillRectangle(&brush, r);
    }
    void frame(RectF r, ARGB c) { const float w = hair(); Pen p{Color(c), w}; g->DrawRectangle(&p, r.X + w / 2, r.Y + w / 2, r.Width - w, r.Height - w); }
    void rule(float x, float y, float w, ARGB c) { fill({x * s, std::round(y * s), w * s, hair()}, c); }
    void line(float x, float y, float x2, float y2, ARGB c, float w = 1) { Pen p{Color(c), w * s}; g->DrawLine(&p, x * s, y * s, x2 * s, y2 * s); }
    float width(const char* t, Face f, float size) {
        const auto w = spaced(wide(t).c_str()); Font font(pick(w.c_str(), f), size * s, FontStyleRegular, UnitPixel); RectF r;
        StringFormat how(StringFormat::GenericTypographic()); how.SetFormatFlags(how.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces);
        g->MeasureString(w.c_str(), -1, &font, PointF(0, 0), &how, &r); return r.Width / s;
    }
    // Middle of the line at y. Letters carry a soft shadow, as over the game's world.
    void text(const char* t, float x, float y, float w, Face f, float size, ARGB c, Align a = Left, bool wrap = false, float h = 0) {
        const auto t2 = spaced(wide(t).c_str()); Font font(pick(t2.c_str(), f), size * s, FontStyleRegular, UnitPixel);
        StringFormat how(StringFormat::GenericTypographic()); how.SetFormatFlags(wrap ? 0 : StringFormatFlagsNoWrap); how.SetTrimming(StringTrimmingEllipsisCharacter);
        how.SetAlignment(a == Left ? StringAlignmentNear : a == Centre ? StringAlignmentCenter : StringAlignmentFar); how.SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter);
        const RectF r = wrap ? RectF(x * s, y * s, w * s, h * s) : RectF(x * s, (y - size) * s, w * s, size * 2 * s);
        SolidBrush dark{Color(0x90000010)}, b{Color(c)};
        for (float d : {.6f, 1.2f}) { RectF q = r; q.Offset(d * s, d * s); g->DrawString(t2.c_str(), -1, &font, q, &how, &dark); }
        g->DrawString(t2.c_str(), -1, &font, r, &how, &b);
    }
    // ---- the game's menu parts ------------------------------------------
    // Bands above and below a full screen page. w: page width in units of 1/720 of its height.
    void page(float w, const char* title, const char* below, const char* help) {
        fill(box(0, 0, w, 720), 0x780A0C1E); shade(box(0, 0, w, 60), 0xD80E1330, 0xE0141A34); rule(0, 60, w, NavyLine);
        fill(box(0, 657, w, 63), Navy); rule(0, 676, w, NavyLine);
        text(title, 0, 48, w, Menu, 19, Gold, Centre); if (below) text(below, 0, 75, w, Menu, 13.5f, Gold, Centre);
        text(help, 40, 666.5f, w - 80, Menu, 13, White, Centre);
    }
    void row(float x, float y, float w, float h) { // light ends cut by a notch, dark middle
        const auto r = box(x, y, w, h); const float e = std::max(1.f, 2 * s), n = 13 * s, k = 4 * s, d = 2 * s, m = r.Y + r.Height / 2;
        const PointF in[] = {{r.X + d, m}, {r.X + n - k, r.Y + e + k}, {r.X + n, r.Y + e + k}, {r.X + n, r.Y + e}, {r.GetRight() - n, r.Y + e}, {r.GetRight() - n, r.Y + e + k}, {r.GetRight() - n + k, r.Y + e + k},
                             {r.GetRight() - d, m}, {r.GetRight() - n + k, r.GetBottom() - e - k}, {r.GetRight() - n, r.GetBottom() - e - k}, {r.GetRight() - n, r.GetBottom() - e}, {r.X + n, r.GetBottom() - e}, {r.X + n, r.GetBottom() - e - k}, {r.X + n - k, r.GetBottom() - e - k}};
        SolidBrush b{Color(RowFill)}, edge{Color(RowEdge)}; g->FillPolygon(&b, in, 14);
        GraphicsPath rest(FillModeAlternate); rest.AddRectangle(r); rest.AddPolygon(in, 14); g->FillPath(&edge, &rest);
        rule(x, y, w, 0x60FFFFFF);
    }
    void glow(float x, float y, float w) { // the line of light behind the selected entry
        for (int i = 9; i >= 0; i--) { const float h = 1 + float(i) * 1.9f; const BYTE a = BYTE(i ? 34 - i * 2 : 235); shade({x * s, (y - h / 2) * s, w * s, std::max(1.f, h * s)}, ARGB(a) << 24 | 0x2F66FF, 0x002F66FF, true); }
        shade({x * s, (y - .5f) * s, w * .5f * s, hair()}, 0xC0A8D4FF, 0x00A8D4FF, true);
    }
    void hand(float x, float y) { // x: finger tip
        const float k = s; auto p = [&](float a, float b) { return PointF((x + a) * k, (y + b) * k); };
        GraphicsPath h; h.StartFigure();
        h.AddBezier(p(0, -2.6f), p(1.6f, -2.4f), p(1.6f, .4f), p(0, .6f)); h.AddLine(p(0, .6f), p(-7, 1)); // finger
        h.AddBezier(p(-7, 1), p(-5, 3), p(-7, 4.4f), p(-9, 4)); h.AddBezier(p(-9, 4), p(-8, 6.4f), p(-11, 7.4f), p(-12.6f, 6.6f)); // folded fingers
        h.AddBezier(p(-12.6f, 6.6f), p(-14, 8.4f), p(-17, 8), p(-18, 6.4f)); h.AddBezier(p(-18, 6.4f), p(-21, 6.6f), p(-25, 5), p(-26, 2.6f)); // cuff
        h.AddBezier(p(-26, 2.6f), p(-26.6f, 0), p(-25, -3.6f), p(-22, -4.4f)); h.AddBezier(p(-22, -4.4f), p(-17, -7.6f), p(-12, -7), p(-9, -4.4f)); // back of the hand
        h.AddLine(p(-9, -4.4f), p(0, -2.6f)); h.CloseFigure();
        Matrix m; m.Translate(1.6f * k, 2 * k); std::unique_ptr<GraphicsPath> shadow(h.Clone()); shadow->Transform(&m);
        SolidBrush dark{Color(0x90000000)}, white{Color(0xFFF6F6FA)}; g->FillPath(&dark, shadow.get()); g->FillPath(&white, &h);
        Pen fold{Color(0x90606478), .8f * k}; g->DrawBezier(&fold, p(-8, 1), p(-10, .6f), p(-12, .8f), p(-13, 2)); g->DrawBezier(&fold, p(-21, -4), p(-22.5f, -1), p(-22.5f, 3), p(-20.5f, 5.6f));
    }
    void dialog(float x, float y, float w, float h) {
        shade(box(x, y, w, h), 0xF41A2856, 0xF4344580); const auto r = box(x, y, w, h); fill({r.X, r.Y, r.Width, 3 * s}, 0x807C88B8); fill({r.X, r.GetBottom() - 3 * s, r.Width, 3 * s}, 0x807C88B8);
        for (float d : {0.f, 3.f}) { rule(x, y, 0, 0); fill(box(x + d, y, 1, h), 0xB0A8B0D0); fill(box(x + w - 1 - d, y, 1, h), 0xB0A8B0D0); }
        for (int i = 0; i < 4; i++) frame(box(i & 1 ? x + w - 14 : x + 4, i & 2 ? y + h - 14 : y + 4, 10, 10), 0xD0A8B0D0);
    }
    void panel(float x, float y, float w, float h, const char* title) { // as the Stats box: title over a double arrow
        shade(box(x, y, w, h), 0xC80C1026, 0xD0232F66); frame(box(x, y, w, h), 0x90868CA8);
        text(title, x, y + 15, w, Menu, 12.5f, Gold, Centre); arrows(x + 16, y + 26, w - 32);
    }
    void arrows(float x, float y, float w) {
        rule(x, y, w, 0xC0C8CCDC); SolidBrush b{Color(0xE0C8CCDC)};
        for (float d : {1.f, -1.f}) { const float e = d > 0 ? x : x + w; const PointF t[] = {{(e - 3 * d) * s, (y + .5f) * s}, {(e + 6 * d) * s, (y - 2.5f) * s}, {(e + 6 * d) * s, (y + 3.5f) * s}}; g->FillPolygon(&b, t, 3); }
    }
    void keycap(float& x, float y, const char* key, const char* what, bool round) { // grows leftwards
        x -= width(what, Menu, 12.5f); text(what, x, y, 200, Menu, 12.5f, White); const float w = std::max(18.f, width(key, Menu, 11) + 9); x -= w + 7;
        const auto r = box(x, y - 9, w, 18); if (round) { SolidBrush b{Color(0xFF3A3E4C)}; Pen p{Color(0xFFAEB2C0), hair()}; g->FillEllipse(&b, r); g->DrawEllipse(&p, r); } else { shade(r, 0xFF6A6C74, 0xFF34363E); frame(r, 0xFF90929C); }
        text(key, x, y, w, Menu, 11, White, Centre); x -= 16;
    }
    void tick(float x, float y, ARGB c) { Pen p{Color(c), 1.7f * s}; const PointF q[] = {{(x - 4) * s, y * s}, {(x - 1) * s, (y + 3.5f) * s}, {(x + 5) * s, (y - 4) * s}}; g->DrawLines(&p, q, 3); }
    void disc(float x, float y, float r, ARGB c) { SolidBrush b{Color(c)}; g->FillEllipse(&b, (x - r) * s, (y - r) * s, r * 2 * s, r * 2 * s); }
    void ring(float x, float y, float r, ARGB c, float w) { Pen p{Color(c), w * s}; g->DrawEllipse(&p, (x - r) * s, (y - r) * s, r * 2 * s, r * 2 * s); }
    // The party plate: a glass disc in an open band. full: how much of the band is lit, 0 to 1.
    void plate(float x, float y, bool active, float full, ARGB light) {
        disc(x, y, 65, active ? 0x90263A86 : 0x60182450);
        Pen fine{Color(active ? 0x40B8C4F0 : 0x24B8C4F0), .8f * s};
        for (int i = 0; i < 12; i++) { // rosette
            const float a = float(i) * 0.5235988f, cx = x + std::cos(a) * 32, cy = y + std::sin(a) * 32; g->DrawEllipse(&fine, (cx - 31) * s, (cy - 31) * s, 62 * s, 62 * s);
        }
        const RectF r((x - 70) * s, (y - 70) * s, 140 * s, 140 * s); Pen edge{Color(active ? 0xFF7FB6BC : 0xA0607888), 7 * s}, dark{Color(0xFF0C1220), 5 * s}, lit{Color(light), 5 * s};
        g->DrawArc(&edge, r, -90, 270); g->DrawArc(&dark, r, -89, 268); if (full > 0) g->DrawArc(&lit, r, -89, 268 * full);
    }
    // Up is the way the player's character faces.
    void dial(float x, float y, float r, bool live, float bearing, float metres, ARGB c) {
        const bool big = r > 30; disc(x, y, r, 0xA00A0E22); ring(x, y, r, 0xE0C8CCDC, big ? 1.6f : 1.2f);
        if (big) { ring(x, y, r - 5, 0x60C8CCDC, .8f); for (int i = 0; i < 24; i++) { const float a = float(i) * 0.2617994f, q = i % 6 ? 4.f : 9.f; line(x + std::cos(a) * r, y + std::sin(a) * r, x + std::cos(a) * (r - q), y + std::sin(a) * (r - q), 0xB0C8CCDC, .9f); } }
        const float k = r / 24;
        const PointF me[] = {{x * s, (y - 5 * k) * s}, {(x + 4 * k) * s, (y + 5 * k) * s}, {x * s, (y + 2.6f * k) * s}, {(x - 4 * k) * s, (y + 5 * k) * s}};
        SolidBrush white{Color(live ? White : Off)}; g->FillPolygon(&white, me, 4);
        if (!live) return;
        const float a = bearing * 0.01745329252f, sx = std::sin(a), cy = -std::cos(a);
        if (metres < 1.5f) { ring(x, y, r * 0.55f, c, 1.4f); return; }
        // Near friends sit inside the ring, far ones on its edge as an arrow.
        if (metres < 15) { const float d = r * (0.38f + 0.4f * metres / 15); disc(x + sx * d, y + cy * d, std::max(2.2f, 3.2f * k), c); return; }
        const float tip = r + 2 * k, foot = r - 10 * k, half = 5.5f * k;
        const PointF arrow[] = {{(x + sx * tip) * s, (y + cy * tip) * s}, {(x + sx * foot - cy * half) * s, (y + cy * foot + sx * half) * s},
                                {(x + sx * (foot + 3 * k)) * s, (y + cy * (foot + 3 * k)) * s}, {(x + sx * foot + cy * half) * s, (y + cy * foot - sx * half) * s}};
        SolidBrush b{Color(c)}; g->FillPolygon(&b, arrow, 4);
    }
};
inline ARGB toneColour(Tone t) { return t == Tone::Good ? Teal : t == Tone::Busy ? Amber : t == Tone::Problem ? Red : White; }

// A top-most window whose every pixel carries its own transparency.
class Sheet {
    HDC dc_{}; HBITMAP bmp_{}; HGDIOBJ old_{}; void* bits_{}; int w_{}, h_{};
public:
    void free() { if (dc_) { SelectObject(dc_, old_); DeleteObject(bmp_); DeleteDC(dc_); } dc_ = nullptr; w_ = h_ = 0; }
    template <class Paint> bool show(HWND window, POINT at, int w, int h, Paint paint) {
        if (w < 1 || h < 1) return false;
        if (w != w_ || h != h_) {
            free(); BITMAPINFO info{}; info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            dc_ = CreateCompatibleDC(nullptr); bmp_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
            if (!bmp_) { DeleteDC(dc_); dc_ = nullptr; return false; }
            old_ = SelectObject(dc_, bmp_); w_ = w; h_ = h;
        }
        { Bitmap image(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits_)); Graphics g(&image); g.Clear(Color(0)); paint(g); g.Flush(FlushIntentionSync); }
        GdiFlush(); SIZE size{w, h}; POINT from{0, 0}; BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        return UpdateLayeredWindow(window, nullptr, &at, &size, dc_, &from, 0, &blend, ULW_ALPHA) != 0;
    }
};
} // namespace ui
} // namespace lt
