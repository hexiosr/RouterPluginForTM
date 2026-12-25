// OptionsDlg.cpp - 设置对话框（液态玻璃风格，纯 Win32 + GDI+ 自绘）
#include "pch.h"
#include "OptionsDlg.h"
#include "DisplayConfig.h"

#include <windowsx.h>
#include <objidl.h>
#include <propidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace {

enum : UINT {
    IDC_SWITCH_UNIT = 1001,
    IDC_SEG_UNIT = 1002,
    IDC_SEG_DECIMALS = 1003,
    IDC_EDIT_SAMPLE = 1004,
    IDC_BTN_OK = 1005,
    IDC_BTN_APPLY = 1006,
    IDC_BTN_CANCEL = 1007,
    IDC_BTN_RESET = 1008,
    IDC_BTN_CLOSE = 1009,
    IDC_SEG_THEME = 1010,
};

constexpr UINT_PTR kSwitchAnimTimer = 1;
constexpr UINT_PTR kApplyFeedbackTimer = 2;
constexpr UINT_PTR kSegAnimTimer = 3;
constexpr UINT kApplyFeedbackMs = 1600;
constexpr const wchar_t* kSwitchClass = L"RouterTotalGlassSwitch";
constexpr const wchar_t* kSegmentClass = L"RouterTotalGlassSegment";
constexpr const wchar_t* kDlgClass = L"RouterTotalOptDlgGlass";
constexpr DWORD kDlgStyle = WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN;

// ---- 缩放 / 主题 ----
int g_dpi = 96;
int S(int v) { return MulDiv(v, g_dpi, 96); }
int Max2(int a, int b) { return a > b ? a : b; }
int Min2(int a, int b) { return a < b ? a : b; }

bool g_dark_ui = false;

bool SystemPrefersDarkTheme()
{
    DWORD val = 1, cb = sizeof(val);
    LONG r = RegGetValueW(HKEY_CURRENT_USER,
                          L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                          L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &cb);
    return r == ERROR_SUCCESS && val == 0;
}

bool ResolveDarkUi(int mode)
{
    if (mode == 1) return false;
    if (mode == 2) return true;
    return SystemPrefersDarkTheme();
}

inline COLORREF InkColor() { return g_dark_ui ? RGB(255, 255, 255) : RGB(15, 23, 42); }
inline COLORREF Ink2Color() { return g_dark_ui ? RGB(235, 241, 250) : RGB(51, 65, 85); }
inline COLORREF MutedColor() { return g_dark_ui ? RGB(190, 201, 218) : RGB(100, 116, 139); }
inline COLORREF SegMutedColor() { return g_dark_ui ? RGB(168, 178, 196) : RGB(100, 116, 139); }
inline COLORREF AccentColor() { return g_dark_ui ? RGB(96, 165, 250) : RGB(37, 99, 235); }
inline COLORREF InputBorderColor() { return g_dark_ui ? RGB(58, 75, 104) : RGB(221, 224, 241); }
inline COLORREF FieldFillColor() { return g_dark_ui ? RGB(36, 44, 64) : RGB(246, 248, 255); }

struct UiLayout
{
    int w = 0, h = 0, margin = 0;

    int title_area_h = 0;
    int title_x = 0, title_y = 0, title_w = 0, title_h = 0;
    int tag_x = 0, tag_y = 0, tag_w = 0, tag_h = 0;
    int close_x = 0, close_y = 0, close_size = 0;

    int card_x = 0, card_y = 0, card_w = 0, card_h = 0;
    int sec_x = 0, sec_y = 0, sec_w = 0, sec_h = 0;
    int sub_x = 0, sub_y = 0, sub_w = 0, sub_h = 0;

    int row_y[5] = {}, row_h = 0;
    int label_x = 0, label_w = 0;

    int switch_x = 0, switch_y = 0, switch_w = 0, switch_h = 0;
    int unit_x = 0, unit_y = 0, unit_w = 0, unit_h = 0;
    int dec_x = 0, dec_y = 0, dec_w = 0, dec_h = 0;
    int theme_x = 0, theme_y = 0, theme_w = 0, theme_h = 0;

    int field_x = 0, field_y = 0, field_w = 0, field_h = 0;
    int edit_x = 0, edit_y = 0, edit_w = 0, edit_h = 0;
    int ms_x = 0, ms_y = 0, ms_w = 0, ms_h = 0;

    int footer_y = 0, footer_h = 0;
    int btn_reset_x = 0, btn_reset_w = 0;
    int btn_apply_x = 0, btn_apply_w = 0;
    int btn_cancel_x = 0, btn_cancel_w = 0;
    int btn_ok_x = 0, btn_ok_w = 0;
};
UiLayout g_lay;

struct DlgState
{
    bool result = false;
    bool closed = false;

    bool showUnit = true;
    int unitMode = 0;
    int decimals = 2;
    int sampleMs = 1000;
    int themeMode = 0;

    HWND hDlg = nullptr;
    HWND hSwitchUnit = nullptr;
    HWND hSegUnit = nullptr;
    HWND hSegDecimals = nullptr;
    HWND hSegTheme = nullptr;
    HWND hEditSample = nullptr;
    HWND hBtnOk = nullptr;
    HWND hBtnApply = nullptr;
    HWND hBtnCancel = nullptr;
    HWND hBtnReset = nullptr;
    HWND hBtnClose = nullptr;

    int segHover[3] = { -1, -1, -1 };
};
DlgState* g_state = nullptr;

// 分段选择的液态玻璃透镜状态：按住时鼓起，拖动时跟手折射，松手后吸附到最近项。
struct SegUi
{
    float pos = 0.0f;              // 胶囊中心所在的槽位（0..count-1，可连续）
    float swell = 0.0f;            // 透镜鼓起程度 0..1.1
    bool lensActive = false;
    bool pressed = false;
    bool dragging = false;
    bool moved = false;
    bool keyboardFocus = false;
    int downX = 0;
    float pointerX = -1.0f;
    bool animActive = false;
    bool animSettle = true;
    bool animOvershoot = false;
    float animFromPos = 0.0f, animToPos = 0.0f;
    float animFromSwell = 0.0f, animToSwell = 0.0f, animPeak = 0.0f;
    int animMs = 0;
    ULONGLONG animStart = 0;
};
SegUi g_segUi[3];

HFONT g_font_base = nullptr;
HFONT g_font_small = nullptr;
HFONT g_font_section = nullptr;
HFONT g_font_list = nullptr;
HFONT g_font_title = nullptr;

WNDPROC g_origBtnProc = nullptr;
HWND g_hover_btn = nullptr;
bool g_applied = false;
float g_switchPos = 0.0f;
float g_switchTarget = 0.0f;
float g_switchVel = 0.0f;
ULONGLONG g_switchAnimLast = 0;
bool g_switchPressed = false;
bool g_switchDragging = false;
int g_switchDownX = 0;

HBRUSH g_field_brush = nullptr;
COLORREF g_field_brush_color = 0;

// 深浅两套整窗极光背景都缓存：拖动时子控件只做裁剪展示；点击切换深浅时
// 直接换用另一张缓存，不再重新铺满 780×732 的渐变/光团。
struct BackdropCache
{
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    int w = 0, h = 0;
};
BackdropCache g_backdrop[2]; // [0] 浅色，[1] 深色
void ResetBackdropCache();

// 主题切换时先盖住旧画面的客户区快照，等新主题整窗画完再一次性撤掉，
// 避免父窗口文字和各个自绘按钮先后换色时出现一帧白/黑闪烁。
HBITMAP g_theme_snap = nullptr;
int g_theme_snap_w = 0, g_theme_snap_h = 0;
HWND g_theme_overlay = nullptr;

HBRUSH FieldBgBrush()
{
    const COLORREF c = FieldFillColor();
    if (!g_field_brush || g_field_brush_color != c)
    {
        if (g_field_brush)
            DeleteObject(g_field_brush);
        g_field_brush = CreateSolidBrush(c);
        g_field_brush_color = c;
    }
    return g_field_brush;
}

void DestroyUiResources()
{
    ResetBackdropCache();
    if (g_field_brush) { DeleteObject(g_field_brush); g_field_brush = nullptr; }
    g_field_brush_color = 0;
    auto del = [](HFONT& f) { if (f) { DeleteObject(f); f = nullptr; } };
    del(g_font_base); del(g_font_small); del(g_font_section); del(g_font_list); del(g_font_title);
}

// ---- 基础 GDI / GDI+ ----
int MeasureText(HDC hdc, HFONT font, const wchar_t* s, int* out_h = nullptr)
{
    HGDIOBJ old = SelectObject(hdc, font);
    SIZE sz{};
    GetTextExtentPoint32W(hdc, s, (int)wcslen(s), &sz);
    SelectObject(hdc, old);
    if (out_h) *out_h = sz.cy;
    return sz.cx;
}

void DrawTextIn(HDC dc, HFONT font, COLORREF color, int x, int y, int w, int h,
                const wchar_t* text, UINT flags)
{
    if (!text || w <= 0 || h <= 0) return;
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT rc{ x, y, x + w, y + h };
    DrawTextW(dc, text, -1, &rc, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

ULONG_PTR GdiplusToken()
{
    static ULONG_PTR token = 0;
    static bool ok = [] {
        Gdiplus::GdiplusStartupInput input;
        return Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
    }();
    return ok ? token : 0;
}

Gdiplus::Color Gp(COLORREF c, BYTE a = 255)
{
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float rad)
{
    float d = rad * 2.0f;
    d = (std::min)(d, (std::min)(r.Width, r.Height));
    if (d <= 0.0f) { path.AddRectangle(r); return; }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r,
                   const Gdiplus::Color& c)
{
    Gdiplus::SolidBrush b(c);
    Gdiplus::GraphicsPath p;
    AddRoundRect(p, Gdiplus::RectF(x, y, w, h), r);
    g.FillPath(&b, &p);
}

void StrokeRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r,
                     const Gdiplus::Pen& pen)
{
    Gdiplus::GraphicsPath p;
    AddRoundRect(p, Gdiplus::RectF(x, y, w, h), r);
    g.DrawPath(&pen, &p);
}

void FillGlassBlob(Gdiplus::Graphics& g, float cx, float cy, float rx, float ry,
                   const Gdiplus::Color& c)
{
    Gdiplus::GraphicsPath path;
    path.AddEllipse(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
    Gdiplus::PathGradientBrush br(&path);
    br.SetCenterPoint(Gdiplus::PointF(cx, cy));
    br.SetCenterColor(c);
    Gdiplus::Color edge(0, c.GetR(), c.GetG(), c.GetB());
    int cnt = 1;
    br.SetSurroundColors(&edge, &cnt);
    g.FillPath(&br, &path);
}

void DrawCard(Gdiplus::Graphics& g, int x, int y, int w, int h, int radius, bool shadow)
{
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, Gdiplus::RectF((float)x, (float)y, (float)w, (float)h), (float)radius);
    const bool dk = g_dark_ui;
    if (shadow)
    {
        const Gdiplus::Color s1 = dk ? Gdiplus::Color(24, 0, 0, 0) : Gdiplus::Color(8, 26, 38, 78);
        const Gdiplus::Color s2 = dk ? Gdiplus::Color(32, 0, 0, 0) : Gdiplus::Color(12, 26, 38, 78);
        const Gdiplus::Color s3 = dk ? Gdiplus::Color(38, 0, 0, 0) : Gdiplus::Color(12, 26, 38, 78);
        FillRoundRect(g, (float)x - S(2), (float)y + S(8), (float)w + S(4), (float)h + S(2),
                      (float)radius + S(2), s1);
        FillRoundRect(g, (float)x - S(1), (float)y + S(4), (float)w + S(2), (float)h + S(1),
                      (float)radius + S(1), s2);
        FillRoundRect(g, (float)x, (float)y + S(2), (float)w, (float)h,
                      (float)radius, s3);
    }
    Gdiplus::LinearGradientBrush fill(
        Gdiplus::RectF((float)x, (float)y, (float)w, (float)h),
        dk ? Gdiplus::Color(150, 30, 40, 70) : Gdiplus::Color(132, 255, 255, 255),
        dk ? Gdiplus::Color(108, 18, 26, 48) : Gdiplus::Color(70, 255, 255, 255), 90.0f);
    g.FillPath(&fill, &path);

    g.SetClip(&path);
    Gdiplus::LinearGradientBrush gloss_br(
        Gdiplus::RectF((float)x, (float)y, (float)w, (float)h * 0.48f),
        dk ? Gdiplus::Color(34, 255, 255, 255) : Gdiplus::Color(88, 255, 255, 255),
        Gdiplus::Color(0, 255, 255, 255), 90.0f);
    g.FillRectangle(&gloss_br, (float)x, (float)y, (float)w, (float)h * 0.48f);
    const float shade_y = (float)y + (float)h * 0.72f;
    Gdiplus::LinearGradientBrush shade_br(
        Gdiplus::RectF((float)x, shade_y, (float)w, (float)h * 0.28f),
        Gdiplus::Color(0, 18, 34, 72),
        dk ? Gdiplus::Color(48, 0, 0, 0) : Gdiplus::Color(22, 18, 34, 72), 90.0f);
    g.FillRectangle(&shade_br, (float)x, shade_y, (float)w, (float)h * 0.28f);
    g.ResetClip();

    Gdiplus::Pen light(dk ? Gdiplus::Color(126, 255, 255, 255) : Gdiplus::Color(242, 255, 255, 255), 1.4f);
    StrokeRoundRect(g, (float)x + 0.7f, (float)y + 0.7f,
                    (float)w - 1.4f, (float)h - 1.4f, (float)radius, light);
    {
        Gdiplus::LinearGradientBrush fringe(
            Gdiplus::RectF((float)x, (float)y, (float)w, (float)h),
            dk ? Gdiplus::Color(76, 92, 198, 255) : Gdiplus::Color(44, 82, 196, 255),
            dk ? Gdiplus::Color(62, 255, 122, 198) : Gdiplus::Color(34, 255, 122, 198), 35.0f);
        Gdiplus::Pen fpen(&fringe, 1.8f);
        StrokeRoundRect(g, (float)x + 1.9f, (float)y + 1.9f,
                        (float)w - 3.8f, (float)h - 3.8f, (float)radius - 1.4f, fpen);
    }
    Gdiplus::Pen cool(dk ? Gdiplus::Color(30, 150, 190, 255) : Gdiplus::Color(30, 84, 120, 190), 1.0f);
    StrokeRoundRect(g, (float)x + 1.4f, (float)y + 1.4f,
                    (float)w - 2.8f, (float)h - 2.8f, (float)radius - 1.0f, cool);
}

void DrawSubCard(Gdiplus::Graphics& g, int x, int y, int w, int h, int radius)
{
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, Gdiplus::RectF((float)x, (float)y, (float)w, (float)h), (float)radius);
    const bool dk = g_dark_ui;
    Gdiplus::LinearGradientBrush fill(
        Gdiplus::RectF((float)x, (float)y, (float)w, (float)h),
        dk ? Gdiplus::Color(42, 255, 255, 255) : Gdiplus::Color(68, 255, 255, 255),
        dk ? Gdiplus::Color(16, 255, 255, 255) : Gdiplus::Color(28, 255, 255, 255), 90.0f);
    g.FillPath(&fill, &path);

    g.SetClip(&path);
    Gdiplus::LinearGradientBrush gloss_br(
        Gdiplus::RectF((float)x, (float)y, (float)w, (float)h * 0.42f),
        dk ? Gdiplus::Color(22, 255, 255, 255) : Gdiplus::Color(44, 255, 255, 255),
        Gdiplus::Color(0, 255, 255, 255), 90.0f);
    g.FillRectangle(&gloss_br, (float)x, (float)y, (float)w, (float)h * 0.42f);
    const float shade_y = (float)y + (float)h * 0.74f;
    Gdiplus::LinearGradientBrush shade_br(
        Gdiplus::RectF((float)x, shade_y, (float)w, (float)h * 0.26f),
        Gdiplus::Color(0, 18, 34, 72),
        dk ? Gdiplus::Color(34, 0, 0, 0) : Gdiplus::Color(15, 18, 34, 72), 90.0f);
    g.FillRectangle(&shade_br, (float)x, shade_y, (float)w, (float)h * 0.26f);
    g.ResetClip();

    Gdiplus::Pen pen(dk ? Gdiplus::Color(84, 255, 255, 255) : Gdiplus::Color(198, 255, 255, 255), 1.1f);
    StrokeRoundRect(g, (float)x + 0.55f, (float)y + 0.55f, (float)w - 1.1f, (float)h - 1.1f,
                    (float)radius, pen);
    Gdiplus::Pen inner(dk ? Gdiplus::Color(42, 0, 0, 0) : Gdiplus::Color(25, 84, 120, 180), 1.0f);
    StrokeRoundRect(g, (float)x + 1.3f, (float)y + 1.3f, (float)w - 2.6f, (float)h - 2.6f,
                    (float)radius - 1.0f, inner);
}

void DrawFieldBox(HDC dc, int x, int y, int w, int h, bool focused)
{
    if (!GdiplusToken()) return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const float radius = (float)h * 0.5f;
    {
        Gdiplus::GraphicsPath fillp;
        AddRoundRect(fillp, Gdiplus::RectF((float)x + 0.55f, (float)y + 0.55f,
                                           (float)w - 1.1f, (float)h - 1.1f),
                     radius - 0.55f);
        Gdiplus::SolidBrush fill(Gp(FieldFillColor()));
        g.FillPath(&fill, &fillp);
    }
    if (focused)
    {
        Gdiplus::Pen glow(g_dark_ui ? Gdiplus::Color(76, 96, 165, 250)
                                    : Gdiplus::Color(58, 59, 130, 246), 3.0f);
        StrokeRoundRect(g, (float)x + 1.2f, (float)y + 1.2f,
                        (float)w - 2.4f, (float)h - 2.4f, radius - 1.2f, glow);
    }
    Gdiplus::Pen pen(focused ? Gp(AccentColor()) : Gp(InputBorderColor()), focused ? 1.5f : 1.1f);
    StrokeRoundRect(g, (float)x + 0.55f, (float)y + 0.55f,
                    (float)w - 1.1f, (float)h - 1.1f, radius - 0.55f, pen);
    Gdiplus::Pen gloss(g_dark_ui ? Gdiplus::Color(46, 255, 255, 255)
                                 : Gdiplus::Color(168, 255, 255, 255), 1.0f);
    StrokeRoundRect(g, (float)x + 1.65f, (float)y + 1.65f,
                    (float)w - 3.3f, (float)h - 3.3f, radius - 1.65f, gloss);
}

// 参考 PeripheralBattery 的 GlassSwitch：纯色胶囊轨道 + 纯白胶囊滑钮。
void DrawSwitch(HDC dc, int x, int y, int w, int h, bool on, float pos)
{
    if (!GdiplusToken()) return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const bool dk = g_dark_ui;

    float t = pos;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    auto mix = [](const Gdiplus::Color& a, const Gdiplus::Color& b, float k) -> Gdiplus::Color
    {
        auto ch = [k](BYTE va, BYTE vb) -> BYTE { return (BYTE)((float)va + ((float)vb - (float)va) * k + 0.5f); };
        return Gdiplus::Color(ch(a.GetA(), b.GetA()), ch(a.GetR(), b.GetR()),
                              ch(a.GetG(), b.GetG()), ch(a.GetB(), b.GetB()));
    };

    const float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    const float tr = fh * 0.5f;
    const Gdiplus::Color off_col = dk ? Gdiplus::Color(255, 78, 84, 100)
                                      : Gdiplus::Color(255, 214, 217, 222);
    const Gdiplus::Color on_col(255, 52, 120, 246);
    FillRoundRect(g, fx, fy, fw, fh, tr, mix(off_col, on_col, t));

    const float kw0 = fw * 0.591f;
    const float kh0 = fh * 0.85f;
    const float inset = fw * 0.033f;
    const float travel = fw - inset * 2.0f - kw0;
    const float kx = fx + inset + t * travel;
    const float ky = fy + (fh - kh0) * 0.5f;
    const float kr = kh0 * 0.5f;
    FillRoundRect(g, kx - 0.7f, ky + 1.2f, kw0 + 1.4f, kh0 + 1.0f, kr + 0.7f,
                  Gdiplus::Color(dk ? 26 : 18, 24, 34, 55));
    FillRoundRect(g, kx, ky + 1.0f, kw0, kh0, kr, Gdiplus::Color(dk ? 58 : 40, 24, 34, 55));
    FillRoundRect(g, kx, ky, kw0, kh0, kr, Gdiplus::Color(255, 255, 255, 255));
    (void)on;
}

// 深色 / 浅色极光底；ox,oy 是这块 HDC 左上角对应的对话框坐标。
// 子控件重绘时用 -父坐标 调用同一函数，就能得到和父窗口完全一致的玻璃底图。
void PaintDialogChrome(HDC dc, int w, int h, int ox, int oy)
{
    if (!GdiplusToken()) return;
    const UiLayout& L = g_lay;
    const float dw = (float)L.w, dh = (float)L.h;

    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

    if (dw <= 0.0f || dh <= 0.0f)
    {
        Gdiplus::SolidBrush bg(Gp(g_dark_ui ? RGB(8, 12, 24) : RGB(216, 236, 255)));
        g.FillRectangle(&bg, 0, 0, w, h);
        return;
    }

    const bool dk = g_dark_ui;
    Gdiplus::LinearGradientBrush bg(
        Gdiplus::PointF((float)ox, (float)oy),
        Gdiplus::PointF((float)ox + dw, (float)oy + dh),
        dk ? Gdiplus::Color(255, 8, 12, 24) : Gdiplus::Color(255, 216, 236, 255),
        dk ? Gdiplus::Color(255, 24, 16, 46) : Gdiplus::Color(255, 241, 229, 255));
    g.FillRectangle(&bg, 0, 0, w, h);

    if (dk)
    {
        FillGlassBlob(g, (float)ox + dw * 0.10f, (float)oy + dh * 0.06f,
                      dw * 0.50f, dh * 0.42f, Gdiplus::Color(172, 30, 92, 255));
        FillGlassBlob(g, (float)ox + dw * 0.94f, (float)oy + dh * 0.12f,
                      dw * 0.44f, dh * 0.38f, Gdiplus::Color(138, 128, 76, 255));
        FillGlassBlob(g, (float)ox + dw * 0.14f, (float)oy + dh * 0.96f,
                      dw * 0.54f, dh * 0.44f, Gdiplus::Color(122, 16, 186, 212));
        FillGlassBlob(g, (float)ox + dw * 0.90f, (float)oy + dh * 0.84f,
                      dw * 0.48f, dh * 0.42f, Gdiplus::Color(96, 236, 72, 142));
        FillGlassBlob(g, (float)ox + dw * 0.56f, (float)oy + dh * 0.02f,
                      dw * 0.34f, dh * 0.22f, Gdiplus::Color(48, 245, 176, 96));
        FillGlassBlob(g, (float)ox + dw * 0.50f, (float)oy + dh * 0.52f,
                      dw * 0.40f, dh * 0.34f, Gdiplus::Color(26, 120, 170, 255));
    }
    else
    {
        FillGlassBlob(g, (float)ox + dw * 0.10f, (float)oy + dh * 0.06f,
                      dw * 0.50f, dh * 0.42f, Gdiplus::Color(180, 68, 148, 255));
        FillGlassBlob(g, (float)ox + dw * 0.94f, (float)oy + dh * 0.12f,
                      dw * 0.44f, dh * 0.38f, Gdiplus::Color(148, 146, 122, 255));
        FillGlassBlob(g, (float)ox + dw * 0.14f, (float)oy + dh * 0.96f,
                      dw * 0.54f, dh * 0.44f, Gdiplus::Color(148, 42, 214, 214));
        FillGlassBlob(g, (float)ox + dw * 0.90f, (float)oy + dh * 0.84f,
                      dw * 0.48f, dh * 0.42f, Gdiplus::Color(112, 255, 126, 172));
        FillGlassBlob(g, (float)ox + dw * 0.56f, (float)oy + dh * 0.02f,
                      dw * 0.34f, dh * 0.22f, Gdiplus::Color(76, 255, 222, 160));
        FillGlassBlob(g, (float)ox + dw * 0.50f, (float)oy + dh * 0.52f,
                      dw * 0.40f, dh * 0.34f, Gdiplus::Color(42, 255, 255, 255));
    }

    if (L.title_area_h > 0)
    {
        Gdiplus::RectF th_rc((float)ox, (float)oy, dw, (float)L.title_area_h);
        Gdiplus::LinearGradientBrush th_hl(
            th_rc,
            g_dark_ui ? Gdiplus::Color(34, 255, 255, 255) : Gdiplus::Color(96, 255, 255, 255),
            Gdiplus::Color(0, 255, 255, 255), 90.0f);
        g.FillRectangle(&th_hl, th_rc);
    }

    DrawCard(g, ox + L.card_x, oy + L.card_y, L.card_w, L.card_h, S(18), true);
    DrawSubCard(g, ox + L.sub_x, oy + L.sub_y, L.sub_w, L.sub_h, S(16));
}

void ResetBackdropSlot(int idx)
{
    BackdropCache& c = g_backdrop[idx];
    if (c.dc)
    {
        if (c.old)
            SelectObject(c.dc, c.old);
        DeleteDC(c.dc);
        c.dc = nullptr;
    }
    c.old = nullptr;
    if (c.bmp)
    {
        DeleteObject(c.bmp);
        c.bmp = nullptr;
    }
    c.w = c.h = 0;
}

void ResetBackdropCache()
{
    ResetBackdropSlot(0);
    ResetBackdropSlot(1);
}

void EnsureBackdropCache(HDC ref, bool dark)
{
    BackdropCache& c = g_backdrop[dark ? 1 : 0];
    if (c.dc && c.w == g_lay.w && c.h == g_lay.h)
        return;
    ResetBackdropSlot(dark ? 1 : 0);
    if (g_lay.w <= 0 || g_lay.h <= 0)
        return;
    HDC dc = CreateCompatibleDC(ref);
    if (!dc)
        return;
    HBITMAP bmp = CreateCompatibleBitmap(ref, g_lay.w, g_lay.h);
    if (!bmp)
    {
        DeleteDC(dc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, bmp);
    const bool saved_dark = g_dark_ui;
    g_dark_ui = dark;
    PaintDialogChrome(dc, g_lay.w, g_lay.h, 0, 0);
    g_dark_ui = saved_dark;
    c.dc = dc;
    c.bmp = bmp;
    c.old = old;
    c.w = g_lay.w;
    c.h = g_lay.h;
}

void DrawApplyToast(HDC dc)
{
    if (!g_applied) return;
    const int d = S(18);
    const int text_w = MeasureText(dc, g_font_base, L"设置已应用");
    const int toast_w = d + S(8) + text_w;
    const int gap_left = g_lay.btn_reset_x + g_lay.btn_reset_w + S(14);
    const int gap_right = g_lay.btn_apply_x - S(14);
    int x = gap_left + (gap_right - gap_left - toast_w) / 2;
    if (x < gap_left) x = gap_left;
    const int y = g_lay.footer_y + (g_lay.footer_h - d) / 2;
    if (GdiplusToken())
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush circle(Gp(RGB(22, 163, 74)));
        g.FillEllipse(&circle, (float)x, (float)y, (float)d, (float)d);
        Gdiplus::Pen tick(Gdiplus::Color(255, 255, 255, 255), (Gdiplus::REAL)Max2(2, S(2)));
        tick.SetStartCap(Gdiplus::LineCapRound);
        tick.SetEndCap(Gdiplus::LineCapRound);
        Gdiplus::PointF pts[3] = {
            { (Gdiplus::REAL)(x + d * 0.26f), (Gdiplus::REAL)(y + d * 0.53f) },
            { (Gdiplus::REAL)(x + d * 0.43f), (Gdiplus::REAL)(y + d * 0.69f) },
            { (Gdiplus::REAL)(x + d * 0.75f), (Gdiplus::REAL)(y + d * 0.35f) }
        };
        g.DrawLines(&tick, pts, 3);
    }
    const COLORREF green = g_dark_ui ? RGB(134, 239, 172) : RGB(21, 128, 61);
    DrawTextIn(dc, g_font_base, green, x + d + S(8), g_lay.footer_y, text_w + S(4),
               g_lay.footer_h, L"设置已应用", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void PaintAll(HDC dc, int w, int h)
{
    DlgState* st = g_state;
    if (!st) return;
    const UiLayout& L = g_lay;
    EnsureBackdropCache(dc, g_dark_ui);
    const BackdropCache& backdrop = g_backdrop[g_dark_ui ? 1 : 0];
    if (backdrop.dc)
        BitBlt(dc, 0, 0, w, h, backdrop.dc, 0, 0, SRCCOPY);
    else
        PaintDialogChrome(dc, w, h, 0, 0);

    if (GdiplusToken())
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        for (int i = 1; i < 5; ++i)
        {
            Gdiplus::Pen sep(g_dark_ui ? Gdiplus::Color(18, 255, 255, 255)
                                       : Gdiplus::Color(28, 15, 23, 42), 1.0f);
            g.DrawLine(&sep, (float)L.label_x, (float)L.row_y[i],
                       (float)(L.sub_x + L.sub_w - S(16)), (float)L.row_y[i]);
        }
    }

    DrawTextIn(dc, g_font_title, InkColor(), L.title_x, L.title_y, L.title_w, L.title_h,
               L"路由器全网速率", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(dc, g_font_section, InkColor(), L.sec_x, L.sec_y, L.sec_w, L.sec_h,
               L"显示选项", DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const wchar_t* labels[5] = { L"显示单位", L"单位", L"小数位", L"采样间隔", L"外观" };
    const wchar_t* descs[5] = {
        L"在数值后显示单位符号",
        L"选择 MB/s 或 Mbps",
        L"速率与今日流量共用",
        L"200–5000 ms，越小刷新越快",
        L"跟随系统、浅色或深色"
    };
    for (int i = 0; i < 5; ++i)
    {
        DrawTextIn(dc, g_font_list, InkColor(), L.label_x, L.row_y[i] + S(6),
                   L.label_w, S(22), labels[i],
                   DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextIn(dc, g_font_small, MutedColor(), L.label_x, L.row_y[i] + S(29),
                   L.label_w, S(18), descs[i],
                   DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    DrawFieldBox(dc, L.field_x, L.field_y, L.field_w, L.field_h,
                 GetFocus() == st->hEditSample);
    DrawTextIn(dc, g_font_base, Ink2Color(), L.ms_x, L.ms_y, L.ms_w, L.ms_h, L"ms",
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawApplyToast(dc);
}

// 截取当前 HDC 已画好的像素（24bpp），供活动透镜做真实折射采样。
struct HdcSnapshot24
{
    int w = 0;
    int h = 0;
    int stride = 0;
    std::vector<BYTE> bits;
};

bool CaptureHdc24(HDC src, int x, int y, int w, int h, HdcSnapshot24& out)
{
    if (!src || w <= 0 || h <= 0)
        return false;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;
    HDC mem = CreateCompatibleDC(src);
    if (!mem)
        return false;
    void* pbits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem, &bmi, DIB_RGB_COLORS, &pbits, nullptr, 0);
    if (!bmp || !pbits)
    {
        if (bmp) DeleteObject(bmp);
        DeleteDC(mem);
        return false;
    }
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, w, h, src, x, y, SRCCOPY);
    SelectObject(mem, old);
    out.w = w;
    out.h = h;
    out.stride = ((w * 3 + 3) / 4) * 4;
    out.bits.resize((size_t)out.stride * (size_t)h);
    const BYTE* px = (const BYTE*)pbits;
    for (int row = 0; row < h; ++row)
        memcpy(out.bits.data() + (size_t)row * out.stride,
               px + (size_t)row * out.stride, (size_t)out.stride);
    DeleteObject(bmp);
    DeleteDC(mem);
    return true;
}

// 活动透镜：截取刚画好的轨道、文字和背景，按透镜中心放大折射进胶囊里，
// 再叠很轻的薄雾、指针光斑和柔和投影——这就是拖动时的液态玻璃效果。
void DrawGlassLens(Gdiplus::Graphics& g, const HdcSnapshot24& snap,
                   float x, float y, float w, float h, float r,
                   float swell, float pointer_local_x, bool dk)
{
    const float cx = x + w * 0.5f;
    const float cy = y + h * 0.5f;

    FillRoundRect(g, x + 1.0f, y + 5.0f, w - 2.0f, h, r,
                  Gdiplus::Color(dk ? 46 : 18, 0, 0, 0));
    FillRoundRect(g, x, y + 2.4f, w, h, r, Gdiplus::Color(dk ? 74 : 30, 0, 0, 0));
    FillRoundRect(g, x, y + 1.0f, w, h, r, Gdiplus::Color(dk ? 60 : 22, 15, 23, 42));

    Gdiplus::GraphicsPath lp;
    AddRoundRect(lp, Gdiplus::RectF(x, y, w, h), r);
    g.SetClip(&lp);

    if (snap.w > 0 && snap.h > 0)
    {
        Gdiplus::Bitmap shot(snap.w, snap.h, snap.stride, PixelFormat24bppRGB,
                             const_cast<BYTE*>(snap.bits.data()));
        const float grow = (std::max)(0.0f, (std::min)(1.10f, swell)) / 1.10f;
        const float mag = 1.07f + 0.08f * grow;
        const float sw = w / mag;
        const float sh = h / mag;
        float sx = cx - sw * 0.5f;
        float sy = cy - sh * 0.5f;
        if (sx < 0.0f) sx = 0.0f;
        if (sy < 0.0f) sy = 0.0f;
        if (sx + sw > (float)snap.w) sx = (float)snap.w - sw;
        if (sy + sh > (float)snap.h) sy = (float)snap.h - sh;
        if (sx < 0.0f) sx = 0.0f;
        if (sy < 0.0f) sy = 0.0f;
        g.DrawImage(&shot, Gdiplus::RectF(x, y, w, h), sx, sy, sw, sh, Gdiplus::UnitPixel);
    }

    {
        Gdiplus::SolidBrush mist(Gdiplus::Color(dk ? 22 : 14, 255, 255, 255));
        g.FillPath(&mist, &lp);
    }
    {
        const float radius = (std::max)(h * 0.72f, w * 0.14f);
        float px = pointer_local_x < 0.0f ? cx : pointer_local_x;
        if (px < x + w * 0.20f) px = x + w * 0.20f;
        if (px > x + w * 0.80f) px = x + w * 0.80f;
        Gdiplus::GraphicsPath halo;
        halo.AddEllipse(Gdiplus::RectF(px - radius, cy - radius * 0.62f,
                                       radius * 2.0f, radius * 1.24f));
        Gdiplus::PathGradientBrush pgb(&halo);
        pgb.SetCenterColor(Gdiplus::Color(dk ? 58 : 86, 255, 255, 255));
        Gdiplus::Color surround[1] = { Gdiplus::Color(0, 255, 255, 255) };
        INT surroundCount = 1;
        pgb.SetSurroundColors(surround, &surroundCount);
        g.FillPath(&pgb, &halo);
    }
    g.ResetClip();

    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
    {
        Gdiplus::Pen outer_shadow(Gdiplus::Color(dk ? 64 : 26, 0, 0, 0), 1.0f);
        g.DrawPath(&outer_shadow, &lp);
    }
}

// ---- 分段选择（单位 / 小数位 / 外观）自绘子窗口 ----
void ApplyDlgThemeMode(HWND hDlg, int mode);

int SegSlot(HWND h)
{
    const int id = GetDlgCtrlID(h);
    if (id == IDC_SEG_UNIT) return 0;
    if (id == IDC_SEG_DECIMALS) return 1;
    return 2;
}
int SegCountFor(int slot) { return slot == 0 ? 2 : 3; }
int SegSelected(DlgState* st, int slot)
{
    if (slot == 0) return st->unitMode;
    if (slot == 1) return st->decimals;
    return st->themeMode;
}
void SetSegSelected(DlgState* st, int slot, int v)
{
    if (slot == 0)
    {
        st->unitMode = v;
    }
    else if (slot == 1)
    {
        st->decimals = v;
    }
    else
    {
        st->themeMode = v;
        if (st->hDlg) ApplyDlgThemeMode(st->hDlg, v);
    }
}

int SegPadX() { return S(10); }
int SegPadY() { return S(10); }

struct SegGeom
{
    int tx = 0, ty = 0, tw = 0, th = 0;
    float inset = 0.0f, pw = 0.0f, ph = 0.0f;
};

SegGeom SegGeometry(HWND hwnd)
{
    RECT rc{};
    GetClientRect(hwnd, &rc);
    SegGeom g{};
    g.tx = SegPadX();
    g.ty = SegPadY();
    g.tw = rc.right - g.tx * 2;
    g.th = rc.bottom - g.ty * 2;
    if (g.tw < 2 || g.th < 2)
    {
        g.tw = 0;
        g.th = 0;
        return g;
    }
    const int count = SegCountFor(SegSlot(hwnd));
    g.inset = (float)S(3);
    g.pw = ((float)g.tw - g.inset * 2.0f) / (float)count;
    g.ph = (float)g.th - g.inset * 2.0f;
    return g;
}

int SegmentSlotAt(HWND hwnd, int x, int y)
{
    const SegGeom g = SegGeometry(hwnd);
    if (g.tw <= 0) return -1;
    if (x < g.tx || x >= g.tx + g.tw || y < g.ty || y >= g.ty + g.th)
        return -1;
    const int count = SegCountFor(SegSlot(hwnd));
    int idx = (int)std::floor(((float)x - (float)g.tx - g.inset) / g.pw);
    if (idx < 0) idx = 0;
    if (idx >= count) idx = count - 1;
    return idx;
}

int SegmentSlotFromX(HWND hwnd, int x)
{
    const SegGeom g = SegGeometry(hwnd);
    if (g.tw <= 0 || g.pw <= 0.0f) return 0;
    const int count = SegCountFor(SegSlot(hwnd));
    int idx = (int)std::floor(((float)x - (float)g.tx - g.inset) / g.pw);
    if (idx < 0) idx = 0;
    if (idx >= count) idx = count - 1;
    return idx;
}

float SegmentDragPos(HWND hwnd, int x)
{
    const SegGeom g = SegGeometry(hwnd);
    if (g.pw <= 0.0f) return 0.0f;
    const int count = SegCountFor(SegSlot(hwnd));
    float pos = ((float)x - (float)g.tx - g.inset) / g.pw - 0.5f;
    if (pos < 0.0f) pos = 0.0f;
    if (pos > (float)(count - 1)) pos = (float)(count - 1);
    return pos;
}

void StartSegAnimation(int slot, float toPos, float toSwell, float swellPeak,
                       int ms, bool settle, bool overshoot)
{
    if (!g_state) return;
    SegUi& ui = g_segUi[slot];
    ui.animActive = true;
    ui.animFromPos = ui.pos;
    ui.animToPos = toPos;
    ui.animFromSwell = ui.swell;
    ui.animToSwell = toSwell;
    ui.animPeak = swellPeak;
    ui.animSettle = settle;
    ui.animOvershoot = overshoot;
    ui.animMs = ms;
    ui.animStart = GetTickCount64();
    ui.lensActive = true;
    HWND ctl = slot == 0 ? g_state->hSegUnit : g_state->hSegDecimals;
    if (slot == 2) ctl = g_state->hSegTheme;
    if (ctl)
    {
        SetTimer(ctl, kSegAnimTimer, 12, nullptr);
        InvalidateRect(ctl, nullptr, FALSE);
    }
}

void SegSlideTo(int slot, int target)
{
    DlgState* st = g_state;
    if (!st) return;
    const int count = SegCountFor(slot);
    if (target < 0) target = 0;
    if (target >= count) target = count - 1;
    StartSegAnimation(slot, (float)target, 0.0f, 1.0f, 320, true, true);
    if (SegSelected(st, slot) != target)
        SetSegSelected(st, slot, target);
}

void SegFinishDrag(HWND hwnd, int x, bool canceled)
{
    DlgState* st = g_state;
    if (!st) return;
    const int slot = SegSlot(hwnd);
    const int target = canceled ? SegSelected(st, slot) : SegmentSlotFromX(hwnd, x);
    StartSegAnimation(slot, (float)target, 0.0f, 0.0f, 240, true, false);
    if (SegSelected(st, slot) != target)
        SetSegSelected(st, slot, target);
}

void PaintSegment(HDC dc, HWND hwnd)
{
    DlgState* st = g_state;
    if (!st) return;
    const int slot = SegSlot(hwnd);
    const int count = SegCountFor(slot);
    const int selected = SegSelected(st, slot);
    const SegUi& ui = g_segUi[slot];
    const SegGeom G = SegGeometry(hwnd);
    if (G.tw <= 0 || G.th <= 0)
        return;
    const int cw = G.tx * 2 + G.tw;
    const int ch = G.ty * 2 + G.th;
    const float r = (float)G.th * 0.5f;
    const bool dk = g_dark_ui;
    const bool focused = ui.keyboardFocus && GetFocus() == hwnd;
    const int hover = st->segHover[slot];
    const bool lensActive = ui.lensActive;

    const float swell = (std::max)(0.0f, (std::min)(1.10f, ui.swell));
    const float baseX = (float)G.tx + G.inset + G.pw * ui.pos;
    const float baseY = (float)G.ty + G.inset;
    const float lensW = G.pw * (1.0f + 0.12f * swell);
    const float lensH = G.ph * (1.0f + 0.35f * swell);
    const float lensX = baseX + G.pw * 0.5f - lensW * 0.5f;
    const float lensY = baseY + G.ph * 0.5f - lensH * 0.5f;

    if (GdiplusToken())
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        Gdiplus::GraphicsPath tp;
        AddRoundRect(tp, Gdiplus::RectF((float)G.tx, (float)G.ty, (float)G.tw, (float)G.th), r);
        Gdiplus::SolidBrush tb(dk ? Gdiplus::Color(24, 255, 255, 255)
                                  : Gdiplus::Color(18, 15, 23, 42));
        g.FillPath(&tb, &tp);
        Gdiplus::Pen edge(dk ? Gdiplus::Color(38, 255, 255, 255)
                             : Gdiplus::Color(28, 255, 255, 255), 1.0f);
        StrokeRoundRect(g, (float)G.tx + 0.6f, (float)G.ty + 0.6f,
                        (float)G.tw - 1.2f, (float)G.th - 1.2f,
                        (std::max)(0.0f, r - 0.6f), edge);

        if (!lensActive)
        {
            const float ph = G.ph;
            const float pr = ph * 0.5f;
            if (hover >= 0 && hover < count && hover != selected)
            {
                FillRoundRect(g, (float)G.tx + G.inset + G.pw * (float)hover,
                              (float)G.ty + G.inset, G.pw, ph, pr,
                              dk ? Gdiplus::Color(20, 255, 255, 255)
                                 : Gdiplus::Color(26, 15, 23, 42));
            }
            Gdiplus::Color pTop, pBot, pEdge;
            if (dk)
            {
                pTop = Gdiplus::Color(246, 76, 84, 102);
                pBot = Gdiplus::Color(236, 48, 55, 74);
                pEdge = Gdiplus::Color(46, 255, 255, 255);
            }
            else
            {
                pTop = Gdiplus::Color(255, 255, 255, 255);
                pBot = Gdiplus::Color(235, 228, 238, 251);
                pEdge = Gdiplus::Color(40, 84, 110, 150);
            }
            FillRoundRect(g, baseX - 0.5f, baseY + 1.4f, G.pw + 1.0f, ph, pr,
                          Gdiplus::Color(dk ? 32 : 18, 0, 0, 0));
            Gdiplus::LinearGradientBrush pill(Gdiplus::RectF(baseX, baseY, G.pw, ph),
                                              pTop, pBot, 90.0f);
            Gdiplus::GraphicsPath pp;
            AddRoundRect(pp, Gdiplus::RectF(baseX, baseY, G.pw, ph), pr);
            g.FillPath(&pill, &pp);
            Gdiplus::Pen pe(pEdge, 1.0f);
            StrokeRoundRect(g, baseX + 0.5f, baseY + 0.5f, G.pw - 1.0f, ph - 1.0f,
                            (std::max)(0.0f, pr - 0.5f), pe);
        }
    }

    const wchar_t* unitCaps[2] = { L"MB/s", L"Mbps" };
    const wchar_t* decCaps[3] = { L"0", L"1", L"2" };
    const wchar_t* themeCaps[3] = { L"跟随系统", L"浅色", L"深色" };
    const wchar_t* const* caps = slot == 0 ? unitCaps : (slot == 1 ? decCaps : themeCaps);
    HFONT segFont = slot == 2 ? g_font_base : g_font_section;
    for (int i = 0; i < count; ++i)
    {
        bool lit;
        if (lensActive)
        {
            const float slotCx = (float)G.tx + G.inset + G.pw * ((float)i + 0.5f);
            const int text_w = MeasureText(dc, segFont, caps[i]);
            const float l0 = slotCx - (float)text_w * 0.5f;
            const float l1 = slotCx + (float)text_w * 0.5f;
            const float overlap = (std::min)(lensX + lensW, l1) - (std::max)(lensX, l0);
            lit = overlap > (float)text_w * 0.45f;
        }
        else
        {
            lit = (i == selected) || (!ui.pressed && i == hover);
        }
        const COLORREF col = lit ? (dk ? RGB(255, 255, 255) : RGB(23, 23, 23))
                                 : SegMutedColor();
        DrawTextIn(dc, segFont, col,
                   (int)((float)G.tx + G.inset + G.pw * (float)i), G.ty,
                   (int)G.pw, G.th, caps[i],
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    if (lensActive && GdiplusToken())
    {
        HdcSnapshot24 snap;
        CaptureHdc24(dc, 0, 0, cw, ch, snap);
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        DrawGlassLens(g, snap, lensX, lensY, lensW, lensH, lensH * 0.5f,
                      swell, ui.dragging ? ui.pointerX : -1.0f, dk);
    }

    if (focused && GdiplusToken())
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Pen fp(Gp(AccentColor()), 1.4f);
        StrokeRoundRect(g, (float)G.tx + 1.0f, (float)G.ty + 1.0f,
                        (float)G.tw - 2.0f, (float)G.th - 2.0f,
                        (std::max)(0.0f, r - 1.0f), fp);
    }
}

void PaintControlInParent(HDC mem, HWND hwnd, int cw, int ch)
{
    POINT pt{ 0, 0 };
    MapWindowPoints(hwnd, GetParent(hwnd), &pt, 1);
    EnsureBackdropCache(mem, g_dark_ui);
    const BackdropCache& backdrop = g_backdrop[g_dark_ui ? 1 : 0];
    if (backdrop.dc)
        BitBlt(mem, 0, 0, cw, ch, backdrop.dc, pt.x, pt.y, SRCCOPY);
    else
        PaintDialogChrome(mem, cw, ch, -pt.x, -pt.y);
}

float SwitchPosFromX(HWND hwnd, int x)
{
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float fw = (float)rc.right;
    const float kw0 = fw * 0.591f;
    const float inset = fw * 0.033f;
    const float travel = fw - inset * 2.0f - kw0;
    if (travel <= 0.0f) return 0.0f;
    float t = ((float)x - inset - kw0 * 0.5f) / travel;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t;
}

LRESULT CALLBACK SwitchProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DlgState* st = g_state;
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        PaintControlInParent(mem, hwnd, rc.right, rc.bottom);
        DrawSwitch(mem, 0, 0, rc.right, rc.bottom, st && st->showUnit, g_switchPos);
        if (GetFocus() == hwnd && GdiplusToken())
        {
            Gdiplus::Graphics g(mem);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::Pen fp(Gp(AccentColor()), 1.4f);
            StrokeRoundRect(g, 0.7f, 0.7f, (float)rc.right - 1.4f, (float)rc.bottom - 1.4f,
                            (float)rc.bottom * 0.5f - 0.7f, fp);
        }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (st)
        {
            SetFocus(hwnd);
            SetCapture(hwnd);
            g_switchPressed = true;
            g_switchDragging = false;
            g_switchDownX = GET_X_LPARAM(lp);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (st && g_switchPressed)
        {
            const int x = GET_X_LPARAM(lp);
            if (!g_switchDragging && std::abs(x - g_switchDownX) >= S(4))
            {
                g_switchDragging = true;
                g_switchVel = 0.0f;
                g_switchAnimLast = 0;
                KillTimer(GetParent(hwnd), kSwitchAnimTimer);
            }
            if (g_switchDragging)
            {
                g_switchPos = SwitchPosFromX(hwnd, x);
                g_switchTarget = g_switchPos;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (st && g_switchPressed)
        {
            g_switchPressed = false;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (g_switchDragging)
                st->showUnit = g_switchPos >= 0.5f;
            else
                st->showUnit = !st->showUnit;
            g_switchDragging = false;
            g_switchTarget = st->showUnit ? 1.0f : 0.0f;
            SetTimer(GetParent(hwnd), kSwitchAnimTimer, 15, nullptr);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (g_switchPressed)
        {
            g_switchPressed = false;
            g_switchDragging = false;
            if (st)
            {
                g_switchTarget = st->showUnit ? 1.0f : 0.0f;
                g_switchVel = 0.0f;
                g_switchAnimLast = 0;
                SetTimer(GetParent(hwnd), kSwitchAnimTimer, 15, nullptr);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (st && (wp == VK_SPACE || wp == VK_RETURN))
        {
            st->showUnit = !st->showUnit;
            g_switchTarget = st->showUnit ? 1.0f : 0.0f;
            SetTimer(GetParent(hwnd), kSwitchAnimTimer, 15, nullptr);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK SegmentProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DlgState* st = g_state;
    const int slot = SegSlot(hwnd);
    SegUi& ui = g_segUi[slot];
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        PaintControlInParent(mem, hwnd, rc.right, rc.bottom);
        PaintSegment(mem, hwnd);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        if (!st) return 0;
        const int x = GET_X_LPARAM(lp);
        const int y = GET_Y_LPARAM(lp);
        ui.pointerX = (float)x;
        if (ui.pressed)
        {
            if (!ui.moved && std::abs(x - ui.downX) >= S(4))
            {
                ui.moved = true;
                ui.dragging = true;
                ui.lensActive = true;
                ui.animActive = false;
                ui.pos = SegmentDragPos(hwnd, x);
                ui.swell = 1.0f;
                st->segHover[slot] = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (ui.dragging)
            {
                ui.pos = SegmentDragPos(hwnd, x);
                ui.swell = 1.0f;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        const int hv = SegmentSlotAt(hwnd, x, y);
        if (st->segHover[slot] != hv)
        {
            st->segHover[slot] = hv;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st && !ui.pressed && st->segHover[slot] != -1)
        {
            st->segHover[slot] = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
    {
        if (!st) return 0;
        const int x = GET_X_LPARAM(lp);
        const int y = GET_Y_LPARAM(lp);
        const int hit = SegmentSlotAt(hwnd, x, y);
        if (hit < 0) return 0;
        SetFocus(hwnd);
        ui.keyboardFocus = false;
        SetCapture(hwnd);
        ui.pressed = true;
        ui.moved = false;
        ui.dragging = false;
        ui.downX = x;
        ui.pointerX = (float)x;
        st->segHover[slot] = hit;
        // 上一次滑行还没结束就再次点击时，不把透镜瞬间拉回当前选中项；
        // 让它保持当前位置/速度继续走，松手后再从当前位置滑向新目标。
        if (!ui.animActive)
        {
            ui.pos = (float)SegSelected(st, slot);
            ui.swell = 0.0f;
            if (hit == SegSelected(st, slot))
            {
                ui.lensActive = true;
                StartSegAnimation(slot, (float)hit, 1.0f, 0.0f, 130, false, false);
            }
            else
            {
                ui.lensActive = false;
            }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
    {
        if (!st || !ui.pressed) return 0;
        const int x = GET_X_LPARAM(lp);
        const bool wasDragging = ui.dragging;
        ui.pressed = false;
        ui.dragging = false;
        if (GetCapture() == hwnd) ReleaseCapture();
        if (wasDragging)
        {
            SegFinishDrag(hwnd, x, false);
            return 0;
        }
        const int target = SegmentSlotFromX(hwnd, x);
        if (target != SegSelected(st, slot))
        {
            StartSegAnimation(slot, (float)target, 0.0f, 1.0f, 320, true, true);
            SetSegSelected(st, slot, target);
        }
        else
        {
            if (ui.lensActive)
                StartSegAnimation(slot, (float)target, 0.0f, 0.0f, 150, true, false);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if ((HWND)lp != hwnd && (ui.pressed || ui.dragging))
        {
            const bool wasDragging = ui.dragging;
            ui.pressed = false;
            ui.dragging = false;
            if (wasDragging || ui.lensActive)
                StartSegAnimation(slot, (float)SegSelected(st, slot), 0.0f, 0.0f,
                                  150, true, false);
            else
                InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (st && (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_HOME || wp == VK_END))
        {
            const int count = SegCountFor(slot);
            int idx = SegSelected(st, slot);
            if (wp == VK_LEFT) --idx;
            else if (wp == VK_RIGHT) ++idx;
            else if (wp == VK_HOME) idx = 0;
            else idx = count - 1;
            if (idx < 0) idx = 0;
            if (idx >= count) idx = count - 1;
            ui.keyboardFocus = true;
            if (idx != SegSelected(st, slot))
            {
                StartSegAnimation(slot, (float)idx, 0.0f, 1.0f, 320, true, true);
                SetSegSelected(st, slot, idx);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_TIMER:
        if (wp != kSegAnimTimer) break;
        if (!ui.animActive)
        {
            KillTimer(hwnd, kSegAnimTimer);
            return 0;
        }
        {
            const double a = (double)(GetTickCount64() - ui.animStart) /
                             (double)(std::max)(1, ui.animMs);
            const float t = (float)(a < 0.0 ? 0.0 : (a > 1.0 ? 1.0 : a));
            float e;
            if (ui.animOvershoot)
            {
                const float c1 = 0.85f;
                const float c3 = c1 + 1.0f;
                const float u = t - 1.0f;
                e = 1.0f + c3 * u * u * u + c1 * u * u;
            }
            else
            {
                const float inv = 1.0f - t;
                e = 1.0f - inv * inv * inv;
            }
            ui.pos = ui.animFromPos + (ui.animToPos - ui.animFromPos) * e;
            float sw = ui.animFromSwell +
                       (ui.animToSwell - ui.animFromSwell) * t +
                       ui.animPeak * std::sin(3.14159265f * t);
            if (sw < 0.0f) sw = 0.0f;
            if (sw > 1.10f) sw = 1.10f;
            ui.swell = sw;
            if (t >= 1.0f)
            {
                ui.pos = ui.animToPos;
                ui.swell = ui.animToSwell;
                ui.animActive = false;
                if (ui.animSettle)
                {
                    ui.lensActive = false;
                    ui.swell = 0.0f;
                    ui.pos = (float)SegSelected(st, slot);
                }
                KillTimer(hwnd, kSegAnimTimer);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- 按钮 ----
void DrawGlassButton(const DRAWITEMSTRUCT* dis)
{
    const UINT id = dis->CtlID;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    const int cw = rc.right - rc.left;
    const int ch = rc.bottom - rc.top;
    if (cw < 2 || ch < 2) return;

    const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    const bool hover = (g_hover_btn == dis->hwndItem) && !disabled;
    const bool pressed = (dis->itemState & ODS_SELECTED) != 0;

    PaintControlInParent(hdc, dis->hwndItem, cw, ch);

    if (!GdiplusToken()) return;
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const bool dk = g_dark_ui;

    if (id == IDC_BTN_CLOSE)
    {
        const float x = (float)rc.left, y = (float)rc.top;
        if (hover || pressed)
        {
            Gdiplus::Color top = pressed ? Gdiplus::Color(246, 219, 83, 92)
                                         : Gdiplus::Color(232, 232, 80, 90);
            Gdiplus::Color bot = pressed ? Gdiplus::Color(236, 176, 44, 56)
                                         : Gdiplus::Color(216, 196, 54, 68);
            Gdiplus::LinearGradientBrush b(Gdiplus::RectF(x + 1.5f, y + 1.5f, (float)cw - 3.0f, (float)ch - 3.0f),
                                           top, bot, 90.0f);
            Gdiplus::GraphicsPath cp;
            AddRoundRect(cp, Gdiplus::RectF(x + 1.5f, y + 1.5f, (float)cw - 3.0f, (float)ch - 3.0f),
                         (float)cw * 0.5f - 1.5f);
            g.FillPath(&b, &cp);
        }
        Gdiplus::Color cc = (hover || pressed) ? Gdiplus::Color(255, 255, 255, 255)
            : (dk ? Gdiplus::Color(255, 226, 232, 240) : Gdiplus::Color(255, 51, 65, 85));
        Gdiplus::Pen pen(cc, (Gdiplus::REAL)Max2(1, S(2)));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        const float cx = x + (float)cw * 0.5f, cy = y + (float)ch * 0.5f;
        const float q = (float)S(5);
        g.DrawLine(&pen, cx - q, cy - q, cx + q, cy + q);
        g.DrawLine(&pen, cx - q, cy + q, cx + q, cy - q);
        return;
    }

    const bool primary = (id == IDC_BTN_OK);
    const bool apply = (id == IDC_BTN_APPLY);
    Gdiplus::Color cTop, cBot, cBorder, cRim, cGloss, cShadow;
    COLORREF text = RGB(255, 255, 255);
    if (disabled)
    {
        cTop = dk ? Gdiplus::Color(26, 255, 255, 255) : Gdiplus::Color(70, 255, 255, 255);
        cBot = dk ? Gdiplus::Color(14, 255, 255, 255) : Gdiplus::Color(38, 246, 250, 255);
        cBorder = dk ? Gdiplus::Color(38, 255, 255, 255) : Gdiplus::Color(40, 60, 60, 67);
        cRim = Gdiplus::Color(0, 255, 255, 255);
        cGloss = Gdiplus::Color(0, 255, 255, 255);
        cShadow = Gdiplus::Color(0, 0, 0, 0);
        text = RGB(148, 163, 184);
    }
    else if (primary)
    {
        cTop = pressed ? Gdiplus::Color(244, 36, 132, 250)
                       : (hover ? Gdiplus::Color(248, 78, 172, 255) : Gdiplus::Color(242, 52, 148, 255));
        cBot = pressed ? Gdiplus::Color(238, 0, 94, 216)
                       : (hover ? Gdiplus::Color(240, 8, 120, 242) : Gdiplus::Color(236, 0, 102, 226));
        cBorder = Gdiplus::Color(150, 255, 255, 255);
        cRim = Gdiplus::Color(118, 255, 255, 255);
        cGloss = Gdiplus::Color(88, 255, 255, 255);
        cShadow = Gdiplus::Color(hover ? 42 : 26, 0, 90, 220);
        text = RGB(255, 255, 255);
    }
    else if (apply)
    {
        if (g_applied)
        {
            cTop = hover ? Gdiplus::Color(244, 68, 220, 126) : Gdiplus::Color(240, 44, 204, 110);
            cBot = pressed ? Gdiplus::Color(238, 14, 150, 68) : Gdiplus::Color(234, 20, 165, 82);
            cBorder = Gdiplus::Color(145, 255, 255, 255);
            cRim = Gdiplus::Color(112, 255, 255, 255);
            cGloss = Gdiplus::Color(82, 255, 255, 255);
            cShadow = Gdiplus::Color(24, 0, 80, 34);
            text = RGB(255, 255, 255);
        }
        else
        {
            cTop = pressed ? Gdiplus::Color(232, 226, 232, 240)
                           : (hover ? Gdiplus::Color(250, 255, 255, 255) : Gdiplus::Color(240, 255, 255, 255));
            cBot = pressed ? Gdiplus::Color(220, 202, 212, 226)
                           : (hover ? Gdiplus::Color(232, 243, 248, 255) : Gdiplus::Color(214, 240, 247, 255));
            cBorder = Gdiplus::Color(90, 60, 60, 67);
            cRim = Gdiplus::Color(205, 255, 255, 255);
            cGloss = Gdiplus::Color(116, 255, 255, 255);
            cShadow = Gdiplus::Color(24, 30, 41, 82);
            text = RGB(23, 23, 23);
        }
    }
    else if (dk)
    {
        cTop = pressed ? Gdiplus::Color(74, 255, 255, 255)
                       : (hover ? Gdiplus::Color(56, 255, 255, 255) : Gdiplus::Color(38, 255, 255, 255));
        cBot = pressed ? Gdiplus::Color(42, 255, 255, 255)
                       : (hover ? Gdiplus::Color(30, 255, 255, 255) : Gdiplus::Color(18, 255, 255, 255));
        cBorder = Gdiplus::Color(hover ? 112 : 72, 255, 255, 255);
        cRim = Gdiplus::Color(hover ? 162 : 128, 255, 255, 255);
        cGloss = Gdiplus::Color(hover ? 58 : 42, 255, 255, 255);
        cShadow = Gdiplus::Color(34, 0, 0, 0);
        text = RGB(255, 255, 255);
    }
    else
    {
        cTop = pressed ? Gdiplus::Color(190, 255, 255, 255)
                       : (hover ? Gdiplus::Color(170, 255, 255, 255) : Gdiplus::Color(132, 255, 255, 255));
        cBot = pressed ? Gdiplus::Color(116, 242, 249, 255)
                       : (hover ? Gdiplus::Color(108, 243, 250, 255) : Gdiplus::Color(72, 242, 248, 255));
        cBorder = Gdiplus::Color(hover ? 92 : 52, 60, 60, 67);
        cRim = Gdiplus::Color(hover ? 230 : 186, 255, 255, 255);
        cGloss = Gdiplus::Color(hover ? 108 : 88, 255, 255, 255);
        cShadow = Gdiplus::Color(18, 20, 36, 78);
        text = RGB(23, 23, 23);
    }

    const float bx = (float)rc.left + 0.5f;
    const float by = (float)rc.top + 0.5f;
    const float bw = (float)cw - 1.0f;
    const float bh = (float)ch - 1.0f;
    const float br = bh * 0.5f;

    if (!disabled)
        FillRoundRect(g, bx, by + 1.0f, bw, bh, br, cShadow);

    const Gdiplus::RectF bodyRc(bx + 1.0f, by + 1.0f, bw - 2.0f, bh - 2.0f);
    const float bodyBr = (std::max)(0.0f, br - 1.0f);
    Gdiplus::GraphicsPath bp;
    AddRoundRect(bp, bodyRc, bodyBr);
    Gdiplus::LinearGradientBrush body(bodyRc, cTop, cBot, 90.0f);
    g.FillPath(&body, &bp);

    g.SetClip(&bp);
    Gdiplus::LinearGradientBrush gloss(Gdiplus::RectF(bodyRc.X, bodyRc.Y, bodyRc.Width, bodyRc.Height * 0.42f),
                                       cGloss, Gdiplus::Color(0, 255, 255, 255), 90.0f);
    g.FillRectangle(&gloss, bodyRc.X, bodyRc.Y, bodyRc.Width, bodyRc.Height * 0.42f);
    g.ResetClip();

    Gdiplus::Pen border(cBorder, 1.0f);
    StrokeRoundRect(g, bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, (std::max)(0.0f, br - 0.5f), border);
    Gdiplus::Pen rim(cRim, 1.1f);
    StrokeRoundRect(g, bx + 1.4f, by + 1.4f, bw - 2.8f, bh - 2.8f, (std::max)(0.0f, br - 1.4f), rim);

    if (GetFocus() == dis->hwndItem && !disabled)
    {
        Gdiplus::Pen fp(Gp(AccentColor()), 1.4f);
        StrokeRoundRect(g, bx + 1.2f, by + 1.2f, bw - 2.4f, bh - 2.4f,
                        (std::max)(0.0f, br - 1.2f), fp);
    }

    wchar_t caption[64] = {};
    GetWindowTextW(dis->hwndItem, caption, 64);
    DrawTextIn(hdc, g_font_section, text, rc.left, rc.top, cw, ch, caption,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

LRESULT CALLBACK BtnProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
        if (g_hover_btn != h)
        {
            g_hover_btn = h;
            InvalidateRect(h, nullptr, FALSE);
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, h, 0 };
            TrackMouseEvent(&tme);
        }
        break;
    case WM_MOUSELEAVE:
        if (g_hover_btn == h)
        {
            g_hover_btn = nullptr;
            InvalidateRect(h, nullptr, FALSE);
        }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, nullptr, FALSE);
        break;
    }
    return g_origBtnProc ? CallWindowProcW(g_origBtnProc, h, msg, wp, lp)
                         : DefWindowProcW(h, msg, wp, lp);
}

// ---- 状态读写 ----
void SaveFromDialog(DlgState* st)
{
    DisplayConfig cfg;
    cfg.showUnit = st->showUnit;
    cfg.unitMode = st->unitMode;
    cfg.decimals = st->decimals;
    cfg.themeMode = st->themeMode;
    wchar_t buf[16] = {};
    GetWindowTextW(st->hEditSample, buf, 16);
    int ms = buf[0] ? (int)wcstol(buf, nullptr, 10) : 1000;
    if (ms < 200) ms = 200;
    if (ms > 5000) ms = 5000;
    cfg.sampleMs = ms;
    ConfigManager::Instance().Save(cfg);
    st->sampleMs = ms;
    swprintf_s(buf, L"%d", ms);
    SetWindowTextW(st->hEditSample, buf);
}

void ClearApplyFeedback(HWND hWnd)
{
    if (!g_applied) return;
    g_applied = false;
    KillTimer(hWnd, kApplyFeedbackTimer);
    if (g_state && g_state->hBtnApply)
    {
        SetWindowTextW(g_state->hBtnApply, L"应用");
        InvalidateRect(g_state->hBtnApply, nullptr, FALSE);
    }
    InvalidateRect(hWnd, nullptr, FALSE);
}

void ShowApplyFeedback(HWND hWnd)
{
    g_applied = true;
    if (g_state && g_state->hBtnApply)
    {
        SetWindowTextW(g_state->hBtnApply, L"已应用");
        InvalidateRect(g_state->hBtnApply, nullptr, FALSE);
    }
    SetTimer(hWnd, kApplyFeedbackTimer, kApplyFeedbackMs, nullptr);
    InvalidateRect(hWnd, nullptr, FALSE);
}

void ResetDefaults(DlgState* st)
{
    st->showUnit = true;
    st->unitMode = 0;
    st->decimals = 2;
    st->sampleMs = 1000;
    st->themeMode = 0;
    if (st->hDlg) ApplyDlgThemeMode(st->hDlg, 0);
    SetWindowTextW(st->hEditSample, L"1000");
    g_switchPressed = false;
    g_switchDragging = false;
    g_switchTarget = 1.0f;
    g_switchVel = 0.0f;
    g_switchAnimLast = 0;
    SetTimer(GetParent(st->hSwitchUnit), kSwitchAnimTimer, 15, nullptr);
    InvalidateRect(st->hSwitchUnit, nullptr, FALSE);
    for (int slot = 0; slot < 3; ++slot)
    {
        SegUi& ui = g_segUi[slot];
        ui.pressed = false;
        ui.dragging = false;
        ui.moved = false;
        ui.keyboardFocus = false;
        st->segHover[slot] = -1;
        ui.lensActive = true;
        StartSegAnimation(slot, (float)SegSelected(st, slot), 0.0f, 1.0f, 320, true, true);
    }
}

void InitFonts()
{
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    bool got_ncm = false;
    if (HMODULE u32 = GetModuleHandleW(L"user32.dll"))
    {
        typedef BOOL(WINAPI * PFN_SPIFD)(UINT, UINT, void*, UINT, UINT);
        if (auto p = (PFN_SPIFD)GetProcAddress(u32, "SystemParametersInfoForDpi"))
            got_ncm = p(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, (UINT)g_dpi) != FALSE;
    }
    if (!got_ncm)
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);

    auto makeFont = [&](int px, int weight) -> HFONT
    {
        LOGFONTW lf = ncm.lfMessageFont;
        lf.lfHeight = -S(px);
        lf.lfWeight = weight;
        return CreateFontIndirectW(&lf);
    };
    g_font_base = makeFont(13, FW_NORMAL);
    g_font_small = makeFont(12, FW_NORMAL);
    g_font_section = makeFont(13, FW_SEMIBOLD);
    g_font_list = makeFont(14, FW_SEMIBOLD);
    g_font_title = makeFont(16, FW_SEMIBOLD);
}

void ComputeLayout()
{
    g_lay = UiLayout{};
    UiLayout& L = g_lay;
    L.w = S(520);
    L.margin = S(22);
    L.title_area_h = S(50);
    L.title_x = S(24);
    L.title_y = S(10);
    L.title_h = S(30);

    HDC hdc = GetDC(nullptr);
    L.title_w = MeasureText(hdc, g_font_title, L"路由器全网速率");
    L.tag_w = MeasureText(hdc, g_font_small, L"显示设置") + S(18);
    ReleaseDC(nullptr, hdc);

    L.tag_h = S(22);
    L.tag_x = L.title_x + L.title_w + S(10);
    L.tag_y = L.title_y + (L.title_h - L.tag_h) / 2;
    L.close_size = S(34);
    L.close_x = L.w - L.margin - L.close_size;
    L.close_y = S(8);

    L.card_x = L.margin;
    L.card_y = S(54);
    L.card_w = L.w - L.margin * 2;
    L.card_h = S(356);
    L.sec_x = L.card_x + S(22);
    L.sec_y = L.card_y + S(12);
    L.sec_w = L.card_w - S(44);
    L.sec_h = S(24);

    L.sub_x = L.card_x + S(14);
    L.sub_y = L.card_y + S(44);
    L.sub_w = L.card_w - S(28);
    L.sub_h = S(290);
    L.row_h = S(54);
    for (int i = 0; i < 5; ++i)
        L.row_y[i] = L.sub_y + S(10) + L.row_h * i;

    L.switch_w = S(46);
    L.switch_h = S(26);
    L.switch_x = L.sub_x + L.sub_w - S(16) - L.switch_w;
    L.switch_y = L.row_y[0] + (L.row_h - L.switch_h) / 2;

    L.unit_w = S(192);
    L.unit_h = S(34);
    L.unit_x = L.sub_x + L.sub_w - S(16) - L.unit_w;
    L.unit_y = L.row_y[1] + (L.row_h - L.unit_h) / 2;
    L.dec_w = L.unit_w;
    L.dec_h = L.unit_h;
    L.dec_x = L.unit_x;
    L.dec_y = L.row_y[2] + (L.row_h - L.dec_h) / 2;
    L.theme_w = S(220);
    L.theme_h = L.unit_h;
    L.theme_x = L.sub_x + L.sub_w - S(16) - L.theme_w;
    L.theme_y = L.row_y[4] + (L.row_h - L.theme_h) / 2;

    L.field_w = S(118);
    L.field_h = S(36);
    L.ms_w = S(30);
    const int ms_gap = S(8);
    L.field_x = L.sub_x + L.sub_w - S(16) - L.ms_w - ms_gap - L.field_w;
    L.field_y = L.row_y[3] + (L.row_h - L.field_h) / 2;
    L.ms_x = L.field_x + L.field_w + ms_gap;
    L.ms_y = L.field_y;
    L.ms_h = L.field_h;

    const int edit_inset = S(5);
    L.edit_x = L.field_x + edit_inset;
    // 单行 EDIT 的文字在控件顶部对齐，而外框是整高胶囊；把 EDIT 向下挪一点，
    // 让数字的视觉中心落在胶囊中心（而不是贴着上半边）。
    L.edit_y = L.field_y + edit_inset + S(4);
    L.edit_w = L.field_w - edit_inset * 2;
    L.edit_h = L.field_h - edit_inset * 2 - S(4);

    L.label_x = L.sub_x + S(16);
    L.label_w = L.unit_x - S(14) - L.label_x;

    L.footer_y = L.card_y + L.card_h + S(18);
    L.footer_h = S(38);
    L.btn_reset_w = S(94);
    L.btn_reset_x = L.margin;
    L.btn_ok_w = S(86);
    L.btn_cancel_w = S(76);
    L.btn_apply_w = S(76);
    L.btn_ok_x = L.w - L.margin - L.btn_ok_w;
    L.btn_cancel_x = L.btn_ok_x - S(8) - L.btn_cancel_w;
    L.btn_apply_x = L.btn_cancel_x - S(8) - L.btn_apply_w;
    L.h = L.footer_y + L.footer_h + S(22);
}

void CreateControls(HWND hWnd, DlgState* st)
{
    HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(hWnd, GWLP_HINSTANCE);

    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = SwitchProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.lpszClassName = kSwitchClass;
        RegisterClassExW(&wc);
    }
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = SegmentProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.lpszClassName = kSegmentClass;
        RegisterClassExW(&wc);
    }

    st->hSwitchUnit = CreateWindowExW(
        0, kSwitchClass, L"显示单位", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        g_lay.switch_x, g_lay.switch_y, g_lay.switch_w, g_lay.switch_h,
        hWnd, (HMENU)(UINT_PTR)IDC_SWITCH_UNIT, hInst, nullptr);
    st->hSegUnit = CreateWindowExW(
        0, kSegmentClass, L"单位", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        g_lay.unit_x - SegPadX(), g_lay.unit_y - SegPadY(),
        g_lay.unit_w + SegPadX() * 2, g_lay.unit_h + SegPadY() * 2,
        hWnd, (HMENU)(UINT_PTR)IDC_SEG_UNIT, hInst, nullptr);
    st->hSegDecimals = CreateWindowExW(
        0, kSegmentClass, L"小数位", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        g_lay.dec_x - SegPadX(), g_lay.dec_y - SegPadY(),
        g_lay.dec_w + SegPadX() * 2, g_lay.dec_h + SegPadY() * 2,
        hWnd, (HMENU)(UINT_PTR)IDC_SEG_DECIMALS, hInst, nullptr);
    st->hSegTheme = CreateWindowExW(
        0, kSegmentClass, L"外观", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        g_lay.theme_x - SegPadX(), g_lay.theme_y - SegPadY(),
        g_lay.theme_w + SegPadX() * 2, g_lay.theme_h + SegPadY() * 2,
        hWnd, (HMENU)(UINT_PTR)IDC_SEG_THEME, hInst, nullptr);

    wchar_t buf[16] = {};
    swprintf_s(buf, L"%d", st->sampleMs);
    st->hEditSample = CreateWindowExW(
        0, L"EDIT", buf,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_CENTER | ES_AUTOHSCROLL,
        g_lay.edit_x, g_lay.edit_y, g_lay.edit_w, g_lay.edit_h,
        hWnd, (HMENU)(UINT_PTR)IDC_EDIT_SAMPLE, hInst, nullptr);
    if (st->hEditSample)
    {
        SendMessageW(st->hEditSample, WM_SETFONT, (WPARAM)g_font_base, TRUE);
        SendMessageW(st->hEditSample, EM_SETLIMITTEXT, 4, 0);
        SendMessageW(st->hEditSample, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(S(4), S(4)));
    }

    auto mkButton = [&](UINT id, LPCWSTR text, int x, int y, int w, int h, bool tabstop) -> HWND
    {
        DWORD style = WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | (tabstop ? WS_TABSTOP : 0);
        HWND hw = CreateWindowExW(0, L"BUTTON", text, style, x, y, w, h, hWnd,
                                  (HMENU)(UINT_PTR)id, hInst, nullptr);
        if (hw)
        {
            SendMessageW(hw, WM_SETFONT, (WPARAM)g_font_section, TRUE);
            WNDPROC prev = (WNDPROC)SetWindowLongPtrW(hw, GWLP_WNDPROC, (LONG_PTR)BtnProc);
            if (!g_origBtnProc) g_origBtnProc = prev;
        }
        return hw;
    };

    st->hBtnReset = mkButton(IDC_BTN_RESET, L"恢复默认", g_lay.btn_reset_x, g_lay.footer_y,
                             g_lay.btn_reset_w, g_lay.footer_h, true);
    st->hBtnApply = mkButton(IDC_BTN_APPLY, L"应用", g_lay.btn_apply_x, g_lay.footer_y,
                             g_lay.btn_apply_w, g_lay.footer_h, true);
    st->hBtnCancel = mkButton(IDC_BTN_CANCEL, L"取消", g_lay.btn_cancel_x, g_lay.footer_y,
                              g_lay.btn_cancel_w, g_lay.footer_h, true);
    st->hBtnOk = mkButton(IDC_BTN_OK, L"确定", g_lay.btn_ok_x, g_lay.footer_y,
                          g_lay.btn_ok_w, g_lay.footer_h, true);
    st->hBtnClose = mkButton(IDC_BTN_CLOSE, L"关闭", g_lay.close_x, g_lay.close_y,
                             g_lay.close_size, g_lay.close_size, false);

    SetFocus(hWnd);
}

int QueryDpi(HWND hParent)
{
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32)
    {
        typedef UINT(WINAPI * PFN_GDFW)(HWND);
        if (auto p = (PFN_GDFW)GetProcAddress(u32, "GetDpiForWindow"))
        {
            if (hParent)
            {
                const UINT d = p(hParent);
                if (d) return (int)d;
            }
        }
        typedef UINT(WINAPI * PFN_GDFS)(void);
        if (auto ps = (PFN_GDFS)GetProcAddress(u32, "GetDpiForSystem"))
        {
            const UINT d = ps();
            if (d) return (int)d;
        }
    }
    HDC dc = GetDC(nullptr);
    const int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return d > 0 ? d : 96;
}

void ApplyDwmTheme(HWND hDlg)
{
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll"))
    {
        typedef HRESULT(__stdcall* PFN_DSA)(HWND, DWORD, const void*, DWORD);
        if (auto pDSA = (PFN_DSA)GetProcAddress(dwm, "DwmSetWindowAttribute"))
        {
            int pref = 2; // DWMWCP_ROUND
            pDSA(hDlg, 33, &pref, sizeof(pref));
            BOOL dark = g_dark_ui ? TRUE : FALSE;
            pDSA(hDlg, 20, &dark, sizeof(dark));
            constexpr DWORD kDwmColorNone = 0xFFFFFFFE;
            pDSA(hDlg, 34, &kDwmColorNone, sizeof(kDwmColorNone));
        }
        FreeLibrary(dwm);
    }
}

LRESULT CALLBACK ThemeSnapProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        if (g_theme_snap)
        {
            HDC mem = CreateCompatibleDC(dc);
            HGDIOBJ old = SelectObject(mem, g_theme_snap);
            BitBlt(dc, 0, 0, g_theme_snap_w, g_theme_snap_h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void EnsureThemeSnapOverlay(HWND hDlg)
{
    if (g_theme_overlay && IsWindow(g_theme_overlay))
        return;
    if (!hDlg)
        return;
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(hDlg, GWLP_HINSTANCE);
    if (!inst) inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ThemeSnapProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"RouterTotalGlassThemeSnap";
    RegisterClassExW(&wc);
    RECT cr{};
    GetClientRect(hDlg, &cr);
    POINT tl{};
    ClientToScreen(hDlg, &tl);
    g_theme_overlay = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"", WS_POPUP,
        tl.x, tl.y, cr.right - cr.left, cr.bottom - cr.top,
        hDlg, nullptr, inst, nullptr);
}

void ApplyDlgThemeMode(HWND hDlg, int mode)
{
    if (mode < 0) mode = 0;
    if (mode > 2) mode = 2;
    if (g_state) g_state->themeMode = mode;
    const bool dark = ResolveDarkUi(mode);
    if (dark == g_dark_ui) return;

    // 1. 先把旧主题的客户区（含子控件）抓成快照。
    HBITMAP snap = nullptr;
    int sw = 0, sh = 0;
    POINT tl{};
    if (hDlg && IsWindowVisible(hDlg))
    {
        RECT cr{};
        GetClientRect(hDlg, &cr);
        sw = cr.right - cr.left;
        sh = cr.bottom - cr.top;
        ClientToScreen(hDlg, &tl);
        if (sw > 0 && sh > 0)
        {
            HDC screen = GetDC(nullptr);
            if (screen)
            {
                HDC mem = CreateCompatibleDC(screen);
                if (mem)
                {
                    snap = CreateCompatibleBitmap(screen, sw, sh);
                    if (snap)
                    {
                        HGDIOBJ old = SelectObject(mem, snap);
                        if (!BitBlt(mem, 0, 0, sw, sh, screen, tl.x, tl.y, SRCCOPY))
                        {
                            SelectObject(mem, old);
                            DeleteObject(snap);
                            snap = nullptr;
                        }
                        else
                        {
                            SelectObject(mem, old);
                        }
                    }
                    DeleteDC(mem);
                }
                ReleaseDC(nullptr, screen);
            }
        }
    }

    // 2. 盖上快照后再切颜色，遮住各个子控件先后重绘的中间状态。
    HWND overlay = nullptr;
    if (snap && hDlg)
    {
        g_theme_snap = snap;
        g_theme_snap_w = sw;
        g_theme_snap_h = sh;
        EnsureThemeSnapOverlay(hDlg);
        overlay = g_theme_overlay;
        if (overlay)
        {
            SetWindowPos(overlay, HWND_TOP, tl.x, tl.y, sw, sh,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
            UpdateWindow(overlay);
        }
    }

    g_dark_ui = dark;
    if (g_field_brush)
    {
        DeleteObject(g_field_brush);
        g_field_brush = nullptr;
    }
    g_field_brush_color = 0;

    // 3. 新主题整窗同步重绘完，再一次性撤掉旧画面遮罩。
    if (hDlg)
        RedrawWindow(hDlg, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    ApplyDwmTheme(hDlg);
    if (overlay)
        ShowWindow(overlay, SW_HIDE);
    g_theme_snap = nullptr;
    g_theme_snap_w = g_theme_snap_h = 0;
    if (snap)
        DeleteObject(snap);

    // 主题重绘 + 快照遮罩会花掉几十毫秒。动画时钟从这里重新起算，
    // 否则第一次可见帧已经走掉一段，看起来像“跳过去”而不是滑过去。
    const ULONGLONG now = GetTickCount64();
    for (int i = 0; i < 3; ++i)
        if (g_segUi[i].animActive)
            g_segUi[i].animStart = now;
}

LRESULT CALLBACK DlgWndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DlgState* st = (DlgState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_CREATE:
    {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        st = (DlgState*)cs->lpCreateParams;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)st);
        g_state = st;
        st->hDlg = hWnd;
        g_applied = false;
        g_hover_btn = nullptr;
        g_switchPos = st->showUnit ? 1.0f : 0.0f;
        g_switchTarget = g_switchPos;
        g_switchVel = 0.0f;
        g_switchAnimLast = 0;
        g_switchPressed = false;
        g_switchDragging = false;
        g_switchDownX = 0;
        for (int i = 0; i < 3; ++i)
            g_segUi[i] = SegUi{};
        g_segUi[0].pos = (float)st->unitMode;
        g_segUi[1].pos = (float)st->decimals;
        g_segUi[2].pos = (float)st->themeMode;
        CreateControls(hWnd, st);
        // 深浅两套背景在窗口显示前就准备好，之后切换外观只需要换图。
        HDC hdc = GetDC(hWnd);
        if (hdc)
        {
            EnsureBackdropCache(hdc, false);
            EnsureBackdropCache(hdc, true);
            ReleaseDC(hWnd, hdc);
        }
        EnsureThemeSnapOverlay(hWnd);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc{};
        GetClientRect(hWnd, &rc);
        if (rc.right > 0 && rc.bottom > 0)
        {
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            HGDIOBJ old = SelectObject(mem, bmp);
            PaintAll(mem, rc.right, rc.bottom);
            BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
        }
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wp;
        SetTextColor(hdc, InkColor());
        SetBkColor(hdc, FieldFillColor());
        return (LRESULT)FieldBgBrush();
    }
    case WM_DRAWITEM:
    {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
        if (dis->CtlType == ODT_BUTTON)
        {
            DrawGlassButton(dis);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
    {
        const UINT id = LOWORD(wp);
        const UINT code = HIWORD(wp);
        if (id == IDC_EDIT_SAMPLE && (code == EN_SETFOCUS || code == EN_KILLFOCUS))
        {
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        if (!st) break;
        switch (id)
        {
        case IDOK:
        case IDC_BTN_OK:
            SaveFromDialog(st);
            st->result = true;
            st->closed = true;
            return 0;
        case IDCANCEL:
        case IDC_BTN_CANCEL:
        case IDC_BTN_CLOSE:
            st->closed = true;
            return 0;
        case IDC_BTN_APPLY:
            SaveFromDialog(st);
            st->result = true;
            ShowApplyFeedback(hWnd);
            return 0;
        case IDC_BTN_RESET:
            ClearApplyFeedback(hWnd);
            ResetDefaults(st);
            return 0;
        }
        break;
    }
    case WM_TIMER:
    {
        if (wp == kSwitchAnimTimer)
        {
            const ULONGLONG now = GetTickCount64();
            float dt = 0.012f;
            if (g_switchAnimLast != 0)
            {
                const float sec = (float)((double)(now - g_switchAnimLast) / 1000.0);
                if (sec > 0.002f)
                    dt = (std::min)(0.03f, sec);
            }
            g_switchAnimLast = now;
            if (g_switchDragging)
            {
                KillTimer(hWnd, kSwitchAnimTimer);
                g_switchAnimLast = 0;
            }
            else
            {
                const float k = 520.0f, c = 34.0f;
                g_switchVel += ((g_switchTarget - g_switchPos) * k - g_switchVel * c) * dt;
                g_switchPos += g_switchVel * dt;
                if (std::fabs(g_switchPos - g_switchTarget) < 0.001f &&
                    std::fabs(g_switchVel) < 0.01f)
                {
                    g_switchPos = g_switchTarget;
                    g_switchVel = 0.0f;
                    KillTimer(hWnd, kSwitchAnimTimer);
                    g_switchAnimLast = 0;
                }
            }
            if (st && st->hSwitchUnit)
                InvalidateRect(st->hSwitchUnit, nullptr, FALSE);
            return 0;
        }
        if (wp == kApplyFeedbackTimer)
        {
            ClearApplyFeedback(hWnd);
            return 0;
        }
        if (wp == kSegAnimTimer)
        {
            bool any = false;
            for (int slot = 0; slot < 3; ++slot)
            {
                SegUi& ui = g_segUi[slot];
                if (!ui.animActive) continue;
                any = true;
                const double a = (double)(GetTickCount64() - ui.animStart) /
                                 (double)(std::max)(1, ui.animMs);
                const float t = (float)(a < 0.0 ? 0.0 : (a > 1.0 ? 1.0 : a));
                float e;
                if (ui.animOvershoot)
                {
                    const float c1 = 0.85f;
                    const float c3 = c1 + 1.0f;
                    const float u = t - 1.0f;
                    e = 1.0f + c3 * u * u * u + c1 * u * u;
                }
                else
                {
                    const float inv = 1.0f - t;
                    e = 1.0f - inv * inv * inv;
                }
                ui.pos = ui.animFromPos + (ui.animToPos - ui.animFromPos) * e;
                float sw = ui.animFromSwell +
                           (ui.animToSwell - ui.animFromSwell) * t +
                           ui.animPeak * std::sin(3.14159265f * t);
                if (sw < 0.0f) sw = 0.0f;
                if (sw > 1.10f) sw = 1.10f;
                ui.swell = sw;
                if (t >= 1.0f)
                {
                    ui.pos = ui.animToPos;
                    ui.swell = ui.animToSwell;
                    ui.animActive = false;
                    if (ui.animSettle)
                    {
                        ui.lensActive = false;
                        ui.swell = 0.0f;
                        ui.pos = (float)SegSelected(st, slot);
                    }
                }
                if (st)
                {
                    HWND ctl = slot == 0 ? st->hSegUnit : st->hSegDecimals;
                    if (ctl) InvalidateRect(ctl, nullptr, FALSE);
                }
            }
            if (!any) KillTimer(hWnd, kSegAnimTimer);
            return 0;
        }
        break;
    }
    case WM_NCHITTEST:
    {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hWnd, &pt);
        if (pt.y >= 0 && pt.y < g_lay.title_area_h && pt.x >= 0 && pt.x < g_lay.w)
            return HTCAPTION;
        break;
    }
    case WM_LBUTTONDOWN:
        SetFocus(hWnd);
        return 0;
    case DM_GETDEFID:
        return MAKELRESULT(IDC_BTN_OK, DC_HASDEFID);
    case WM_SETTINGCHANGE:
    {
        // 只有“跟随系统”时才响应系统深浅色变化；手动选择的模式保持不变。
        if (st && st->themeMode == 0)
            ApplyDlgThemeMode(hWnd, 0);
        return 0;
    }
    case WM_CLOSE:
        if (st) st->closed = true;
        return 0;
    case WM_DESTROY:
        KillTimer(hWnd, kSwitchAnimTimer);
        KillTimer(hWnd, kApplyFeedbackTimer);
        KillTimer(hWnd, kSegAnimTimer);
        g_switchPressed = false;
        g_switchDragging = false;
        g_switchVel = 0.0f;
        g_switchAnimLast = 0;
        g_theme_overlay = nullptr;
        g_theme_snap = nullptr;
        g_theme_snap_w = g_theme_snap_h = 0;
        g_state = nullptr;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

ATOM RegisterDlgClass(HINSTANCE hInst)
{
    static ATOM atom = 0;
    if (atom == 0)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = DlgWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kDlgClass;
        wc.hIcon = LoadPluginIcon(GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
        wc.hIconSm = LoadPluginIcon(GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
        atom = RegisterClassExW(&wc);
    }
    return atom;
}

} // namespace

bool COptionsDlg::Show(HWND hParent)
{
    HINSTANCE hInst = hParent
        ? (HINSTANCE)GetWindowLongPtrW(hParent, GWLP_HINSTANCE)
        : GetModuleHandleW(nullptr);
    RegisterDlgClass(hInst);

    DlgState state;
    DisplayConfig cfg = ConfigManager::Instance().Get();
    state.showUnit = cfg.showUnit;
    state.unitMode = cfg.unitMode;
    state.decimals = cfg.decimals;
    state.sampleMs = cfg.sampleMs;
    state.themeMode = cfg.themeMode;

    g_dpi = QueryDpi(hParent);
    g_dark_ui = ResolveDarkUi(state.themeMode);
    g_state = &state;
    g_applied = false;
    g_hover_btn = nullptr;

    InitFonts();
    ComputeLayout();

    const int W = g_lay.w;
    const int H = g_lay.h;
    RECT wa{};
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromWindow(hParent ? hParent : GetForegroundWindow(),
                                     MONITOR_DEFAULTTONEAREST);
    if (mon && GetMonitorInfoW(mon, &mi))
        wa = mi.rcWork;
    else
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);

    int px = wa.left + (wa.right - wa.left - W) / 2;
    int py = wa.top + (wa.bottom - wa.top - H) / 2;
    if (hParent)
    {
        RECT rc{};
        if (GetWindowRect(hParent, &rc))
        {
            int cx = rc.left + (rc.right - rc.left - W) / 2;
            int cy = rc.top + (rc.bottom - rc.top - H) / 2;
            if (cx >= wa.left && cy >= wa.top && cx + W <= wa.right && cy + H <= wa.bottom)
            {
                px = cx;
                py = cy;
            }
        }
    }

    HWND hPrevForeground = GetForegroundWindow();
    HWND hDlg = CreateWindowExW(
        0, kDlgClass, L"路由器全网速率", kDlgStyle,
        px, py, W, H, hParent, nullptr, hInst, &state);
    if (!hDlg)
    {
        g_state = nullptr;
        DestroyUiResources();
        return false;
    }

    ApplyDwmTheme(hDlg);
    if (hParent) EnableWindow(hParent, FALSE);
    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);
    SetForegroundWindow(hDlg);

    MSG msg{};
    while (!state.closed && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsWindow(hDlg)) break;
        if (!IsDialogMessageW(hDlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (IsWindow(hDlg)) DestroyWindow(hDlg);
    g_state = nullptr;
    g_hover_btn = nullptr;
    g_applied = false;

    if (hParent) EnableWindow(hParent, TRUE);
    HWND hFocus = nullptr;
    if (hPrevForeground && IsWindow(hPrevForeground) && IsWindowVisible(hPrevForeground))
        hFocus = hPrevForeground;
    else if (hParent && IsWindow(hParent) && IsWindowVisible(hParent))
        hFocus = hParent;
    if (hFocus)
    {
        SetForegroundWindow(hFocus);
        SetFocus(hFocus);
    }

    DestroyUiResources();
    return state.result;
}
