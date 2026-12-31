// GDI+ helpers for the lobby and the in-game panel. Colours follow FFXV's own
// party bars: slate blue glass, white text and thin light lines.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
// gdiplus.h expects min and max in its own namespace.
namespace Gdiplus { using std::min; using std::max; }
#include <objidl.h>
#include <gdiplus.h>
#include <memory>

namespace lt {
namespace ui {
using namespace Gdiplus;
constexpr ARGB White = 0xFFF4F7FB, Soft = 0xFFB7C6DA, Faint = 0xFF8497B2, Line = 0x50C8DAF0, Glass = 0xB0304468, Field = 0xFF18243A,
               Deep = 0xFF0E1726, Deep2 = 0xFF17233A, Good = 0xFF8FE3D2, Busy = 0xFFF1D9A6, Problem = 0xFFFF9F92, Accent = 0xFFDCE9FA;
constexpr COLORREF FieldRef = RGB(0x18, 0x24, 0x3A), TextRef = RGB(0xF4, 0xF7, 0xFB);
enum Face { Light, Normal, Strong, Code, Faces };
enum Align { Left, Centre, Right };

class Canvas {
    std::unique_ptr<FontFamily> families_[Faces]; bool ready_{}; ULONG_PTR token_{};
    std::unique_ptr<FontFamily> family(std::initializer_list<const wchar_t*> names, bool code) {
        for (const wchar_t* n : names) { auto f = std::make_unique<FontFamily>(n); if (f->IsAvailable()) return f; }
        return std::unique_ptr<FontFamily>((code ? FontFamily::GenericMonospace() : FontFamily::GenericSansSerif())->Clone());
    }
public:
    Graphics* g{}; float s = 1;
    bool start() {
        GdiplusStartupInput in;
        if (GdiplusStartup(&token_, &in, nullptr) != Ok) return false;
        families_[Light] = family({L"Segoe UI Light", L"Segoe UI", L"Open Sans Light", L"Open Sans"}, false);
        families_[Normal] = family({L"Segoe UI", L"Open Sans"}, false);
        families_[Strong] = family({L"Segoe UI Semibold", L"Segoe UI", L"Open Sans Semibold", L"Open Sans"}, false);
        families_[Code] = family({L"Consolas"}, true);
        return ready_ = true;
    }
    void begin(Graphics& to, float scale) {
        g = &to; s = scale; to.SetSmoothingMode(SmoothingModeAntiAlias); to.SetTextRenderingHint(TextRenderingHintAntiAlias); to.SetPixelOffsetMode(PixelOffsetModeHalf);
    }
    static RectF rf(const RECT& r) { return {REAL(r.left), REAL(r.top), REAL(r.right - r.left), REAL(r.bottom - r.top)}; }
    RectF box(float x, float y, float w, float h) const { return {x * s, y * s, w * s, h * s}; }
    void fill(RectF r, ARGB c) { SolidBrush b{Color(c)}; g->FillRectangle(&b, r); }
    void shade(RectF r, ARGB a, ARGB b, bool across = false) {
        LinearGradientBrush brush(RectF(r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2), Color(a), Color(b), across ? LinearGradientModeHorizontal : LinearGradientModeVertical);
        g->FillRectangle(&brush, r);
    }
    void frame(RectF r, ARGB c, float width = 1) { const float w = std::round(std::max(1.f, width * s)); Pen p{Color(c), w}; g->DrawRectangle(&p, r.X + w / 2, r.Y + w / 2, r.Width - w, r.Height - w); }
    void rule(float x, float y, float w, ARGB c) { fill({x * s, std::round(y * s), w * s, std::max(1.f, std::round(s))}, c); }
    void text(const wchar_t* t, RectF r, Face f, float size, ARGB c, Align a = Left, bool wrap = false, bool middle = true) {
        Font font(families_[f].get(), size * s, FontStyleRegular, UnitPixel); SolidBrush b{Color(c)};
        StringFormat how(StringFormat::GenericTypographic());
        how.SetFormatFlags(wrap ? 0 : StringFormatFlagsNoWrap); how.SetTrimming(StringTrimmingEllipsisCharacter);
        how.SetAlignment(a == Left ? StringAlignmentNear : a == Centre ? StringAlignmentCenter : StringAlignmentFar);
        how.SetLineAlignment(middle ? StringAlignmentCenter : StringAlignmentNear);
        g->DrawString(t, -1, &font, r, &how, &b);
    }
    void text(const char* t, RectF r, Face f, float size, ARGB c, Align a = Left, bool wrap = false, bool middle = true) {
        wchar_t w[256]; if (!MultiByteToWideChar(CP_UTF8, 0, t, -1, w, 256)) w[0] = 0; w[255] = 0; text(w, r, f, size, c, a, wrap, middle);
    }
    float width(const wchar_t* t, Face f, float size) {
        Font font(families_[f].get(), size * s, FontStyleRegular, UnitPixel); RectF r;
        g->MeasureString(t, -1, &font, PointF(0, 0), StringFormat::GenericTypographic(), &r); return r.Width / s;
    }
    void disc(float x, float y, float r, ARGB c) { SolidBrush b{Color(c)}; g->FillEllipse(&b, (x - r) * s, (y - r) * s, r * 2 * s, r * 2 * s); }
    void ring(float x, float y, float r, ARGB c, float w) { Pen p{Color(c), w * s}; g->DrawEllipse(&p, (x - r) * s, (y - r) * s, r * 2 * s, r * 2 * s); }
    void tick(float x, float y, ARGB c) { Pen p{Color(c), 1.8f * s}; const PointF q[] = {{(x - 4) * s, y * s}, {(x - 1) * s, (y + 3.5f) * s}, {(x + 5) * s, (y - 4) * s}}; g->DrawLines(&p, q, 3); }
    void cross(float x, float y, ARGB c) { Pen p{Color(c), 1.4f * s}; for (float d : {-5.f, 5.f}) g->DrawLine(&p, (x - 5) * s, (y - d) * s, (x + 5) * s, (y + d) * s); }
    // Up is the way the player's character faces.
    void dial(float x, float y, float r, bool live, float bearing, float metres, ARGB c) {
        disc(x, y, r, 0x90101A2C); ring(x, y, r, 0xB0DCE6F2, r > 30 ? 1.6f : 1.2f);
        const float k = r / 24;
        const PointF me[] = {{x * s, (y - 5 * k) * s}, {(x + 4 * k) * s, (y + 5 * k) * s}, {x * s, (y + 2.6f * k) * s}, {(x - 4 * k) * s, (y + 5 * k) * s}};
        SolidBrush white{Color(live ? White : Faint)}; g->FillPolygon(&white, me, 4);
        if (!live) return;
        const float a = bearing * 0.01745329252f, sx = std::sin(a), cy = -std::cos(a);
        if (metres < 1.5f) { ring(x, y, r * 0.55f, c, 1.4f); return; }
        // Near friends sit inside the ring, far ones on its edge as an arrow.
        if (metres < 15) { const float d = r * (0.38f + 0.4f * metres / 15); disc(x + sx * d, y + cy * d, std::max(2.4f, 3.2f * k), c); return; }
        const float tip = r + 1 * k, foot = r - 10 * k, half = 5.5f * k;
        const PointF arrow[] = {{(x + sx * tip) * s, (y + cy * tip) * s}, {(x + sx * foot - cy * half) * s, (y + cy * foot + sx * half) * s},
                                {(x + sx * (foot + 3 * k)) * s, (y + cy * (foot + 3 * k)) * s}, {(x + sx * foot + cy * half) * s, (y + cy * foot - sx * half) * s}};
        SolidBrush b{Color(c)}; g->FillPolygon(&b, arrow, 4);
    }
    void bars(float x, float y, int n, ARGB c) { // y: baseline
        for (int i = 0; i < 4; i++) { const float h = 4 + 3 * float(i); fill({(x + 5 * float(i)) * s, (y - h) * s, 3 * s, h * s}, i < n ? c : 0x40FFFFFF); }
    }
};
inline ARGB toneColour(Tone t) { return t == Tone::Good ? Good : t == Tone::Busy ? Busy : t == Tone::Problem ? Problem : White; }
} // namespace ui
} // namespace lt
