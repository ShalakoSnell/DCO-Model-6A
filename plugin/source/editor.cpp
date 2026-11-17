// DCO Model 6A VST3 plugin: the vintage panel, drawn in code with VSTGUI (no bitmaps).
// Same look as the Mac app: charcoal panel, black plastic end caps, colour-coded sections,
// cream cap buttons with red LEDs, cream fader caps, red LED patch display, amber read-outs.
// Both pages of the Mac app are shown at once here: CORE on top, EXTRAS and the mod matrix below.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "editor.h"
#include "ids.h"
#include "dcoc.h"
#include "engine/Params.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace VSTGUI;
using namespace Steinberg;

namespace dco6a {

namespace {

// ---------------------------------------------------------------- palette and type

const CColor kChassis(29, 27, 25);
const CColor kFace(40, 37, 34);
const CColor kSection(45, 42, 38);
const CColor kRecess(19, 17, 16);
const CColor kCream(233, 224, 201);
const CColor kCapShade(196, 185, 160);
const CColor kInk(43, 36, 31);
const CColor kLabel(217, 207, 184);
const CColor kOrange(227, 115, 43);
const CColor kMustard(217, 163, 59);
const CColor kBrick(184, 61, 43);
const CColor kSteel(66, 115, 148);
const CColor kLedOn(255, 64, 41);
const CColor kLedOff(71, 18, 15);
const CColor kAmber(255, 173, 56);

constexpr int32_t kTagLoad = 9002;
// Layout grid: every button stack starts on the same top line and steps down by kPitch,
// so rows line up across sections; faders span the whole control height.
constexpr CCoord kPitch = 36;   // one button row (LED + cap + gap)
constexpr CCoord kRows = 5;     // tallest stack (osc 2 octave)
constexpr CCoord kCtrlH = kPitch * kRows; // 180
constexpr int32_t kTagSize = 9003;

#if defined(__APPLE__)
const char* const kSansFont = "Helvetica Neue";
const char* const kMonoFont = "Menlo";
#elif defined(_WIN32)
const char* const kSansFont = "Arial";
const char* const kMonoFont = "Consolas";
#else
const char* const kSansFont = "DejaVu Sans";
const char* const kMonoFont = "DejaVu Sans Mono";
#endif

SharedPointer<CFontDesc> sans(CCoord size, int32_t style = kBoldFace) {
    return makeOwned<CFontDesc>(kSansFont, size, style);
}
SharedPointer<CFontDesc> mono(CCoord size) { return makeOwned<CFontDesc>(kMonoFont, size, kBoldFace); }

int P(const char* name) {
    const int i = dco::paramFromName(name);
    return i; // every name below exists in Params.h; -1 would simply give an inert control
}

// ---------------------------------------------------------------- drawing helpers

void fillRound(CDrawContext* c, const CRect& r, CCoord radius, const CColor& color) {
    c->setFillColor(color);
    SharedPointer<CGraphicsPath> path = VSTGUI::owned(c->createRoundRectGraphicsPath(r, radius));
    if (path)
        c->drawGraphicsPath(path, CDrawContext::kPathFilled);
    else
        c->drawRect(r, kDrawFilled);
}

void strokeRound(CDrawContext* c, const CRect& r, CCoord radius, const CColor& color, CCoord width = 1) {
    c->setFrameColor(color);
    c->setLineWidth(width);
    SharedPointer<CGraphicsPath> path = VSTGUI::owned(c->createRoundRectGraphicsPath(r, radius));
    if (path)
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    else
        c->drawRect(r, kDrawStroked);
}

void fillRect(CDrawContext* c, const CRect& r, const CColor& color) {
    c->setFillColor(color);
    c->drawRect(r, kDrawFilled);
}

void text(CDrawContext* c, const char* s, const CRect& r, const CColor& color, const SharedPointer<CFontDesc>& font,
          CHoriTxtAlign align = kCenterText) {
    c->setFont(font);
    c->setFontColor(color);
    c->drawString(s, r, align, true);
}

// Letter-spaced text (ASCII), aligned left or centred in r.
void trackedText(CDrawContext* c, const char* s, const CRect& r, const CColor& color,
                 const SharedPointer<CFontDesc>& font, CCoord tracking, bool centre) {
    c->setFont(font);
    c->setFontColor(color);
    const size_t n = std::strlen(s);
    std::vector<CCoord> widths(n);
    CCoord total = 0;
    char one[2] = {0, 0};
    for (size_t i = 0; i < n; ++i) {
        one[0] = s[i];
        widths[i] = c->getStringWidth(one);
        total += widths[i] + (i + 1 < n ? tracking : 0);
    }
    CCoord x = centre ? r.left + (r.getWidth() - total) / 2 : r.left;
    for (size_t i = 0; i < n; ++i) {
        one[0] = s[i];
        c->drawString(one, CRect(x, r.top, x + widths[i] + 1, r.bottom), kLeftText, true);
        x += widths[i] + tracking;
    }
}

void drawLed(CDrawContext* c, const CPoint& centre, bool lit) {
    if (lit) {
        c->setFillColor(CColor(255, 64, 41, 60));
        c->drawEllipse(CRect(centre.x - 6, centre.y - 6, centre.x + 6, centre.y + 6), kDrawFilled);
    }
    c->setFillColor(lit ? kLedOn : kLedOff);
    c->drawEllipse(CRect(centre.x - 3, centre.y - 3, centre.x + 3, centre.y + 3), kDrawFilled);
}

void drawCap(CDrawContext* c, const CRect& r, const char* label, const CColor& cap) {
    CRect shadow = r;
    shadow.offset(0, 1.5);
    fillRound(c, shadow, 2.5, CColor(0, 0, 0, 150));
    fillRound(c, r, 2.5, cap);
    fillRect(c, CRect(r.left + 1, r.bottom - 2.5, r.right - 1, r.bottom), CColor(0, 0, 0, 55));
    text(c, label, r, kInk, sans(10));
}

double clamp01(double v) { return std::min(1.0, std::max(0.0, v)); }

// ---------------------------------------------------------------- decorative views

class BackgroundView : public CView {
public:
    explicit BackgroundView(const CRect& r) : CView(r) { setMouseEnabled(false); }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        fillRect(c, r, kFace);
        // Moulded black plastic end caps
        for (CCoord x : {r.left, r.right - 20}) {
            fillRect(c, CRect(x, r.top, x + 20, r.bottom), CColor(14, 14, 14));
            fillRect(c, CRect(x + 6, r.top, x + 12, r.bottom), CColor(36, 36, 36));
            fillRect(c, CRect(x + (x == r.left ? 19 : 0), r.top, x + (x == r.left ? 20 : 1), r.bottom), kRecess);
        }
        // Name plate
        text(c, "DCO", CRect(40, 14, 150, 58), kCream, sans(38, kBoldFace | kItalicFace), kLeftText);
        trackedText(c, "MODEL 6A", CRect(146, 28, 330, 52), kOrange, sans(17, kNormalFace), 6, false);
        fillRect(c, CRect(40, 62, 216, 65), kOrange);
        fillRect(c, CRect(40, 67, 216, 70), kMustard);
        fillRect(c, CRect(40, 72, 216, 75), kBrick);
        trackedText(c, "6-VOICE ANALOG-MODELLED POLYSYNTH", CRect(40, 80, 400, 94), CColor(217, 207, 184, 150),
                    sans(9), 2.6, false);
        // Captions for the header controls
        trackedText(c, "PATCH", CRect(410, 30, 470, 50), kLabel, sans(11), 2, false);
        trackedText(c, "SIZE", CRect(410, 73, 470, 93), kLabel, sans(11), 2, false);
        trackedText(c, "ENGINE", CRect(r.right - 250, 62, r.right - 40, 76), kLabel, sans(10), 1.5, true);
    }
};

class SectionView : public CView {
public:
    SectionView(const CRect& r, const char* title, const CColor& accent) : CView(r), title_(title), accent_(accent) {
        setMouseEnabled(false);
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        CRect r = getViewSize();
        fillRound(c, r, 3, kSection);
        strokeRound(c, r, 3, CColor(0, 0, 0, 170));
        CRect inner = r;
        inner.inset(1, 1);
        strokeRound(c, inner, 3, CColor(255, 255, 255, 12));
        fillRect(c, CRect(r.left + 10, r.top + 11, r.left + 20, r.top + 21), accent_);
        trackedText(c, title_.c_str(), CRect(r.left + 27, r.top + 7, r.right - 10, r.top + 25), kCream, sans(13, kBoldFace),
                    3, false);
        fillRect(c, CRect(r.left + 10, r.top + 30, r.right - 10, r.top + 32), accent_);
    }

private:
    std::string title_;
    CColor accent_;
};

class CaptionView : public CView {
public:
    CaptionView(const CRect& r, const char* s) : CView(r), text_(s) { setMouseEnabled(false); }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        trackedText(c, text_.c_str(), getViewSize(), kLabel, sans(10), 1.2, true);
    }

private:
    std::string text_;
};

class TextBlockView : public CView {
public:
    TextBlockView(const CRect& r, std::vector<std::string> lines) : CView(r), lines_(std::move(lines)) {
        setMouseEnabled(false);
    }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        CCoord y = r.top;
        for (const auto& line : lines_) {
            text(c, line.c_str(), CRect(r.left, y, r.right, y + 17), kLabel, sans(11.5, kNormalFace), kLeftText);
            y += 17;
        }
    }

private:
    std::vector<std::string> lines_;
};

} // namespace

// ---------------------------------------------------------------- LED patch display

class LedDisplayView : public CView {
public:
    LedDisplayView(const CRect& r, size_t chars) : CView(r), chars_(chars) { setMouseEnabled(false); }

    void setText(const std::string& s) {
        text_ = s;
        invalid();
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        fillRound(c, r, 3, CColor(20, 5, 4));
        strokeRound(c, r, 3, CColor(0, 0, 0), 2);
        CRect area = r;
        area.inset(10, 0);
        std::string shown = text_;
        for (auto& ch : shown) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (shown.size() > chars_) shown.resize(chars_);
        text(c, std::string(chars_, '8').c_str(), area, CColor(255, 64, 41, 18), mono(18), kLeftText);
        CRect glow = area;
        glow.offset(0, 0.5);
        text(c, shown.c_str(), glow, CColor(255, 64, 41, 90), mono(18), kLeftText);
        text(c, shown.c_str(), area, kLedOn, mono(18), kLeftText);
    }

private:
    size_t chars_;
    std::string text_;
};

namespace {

// ---------------------------------------------------------------- controls

// Vertical fader: drag anywhere (Shift = fine), double-click resets.
class Fader : public CControl {
public:
    Fader(const CRect& r, IControlListener* listener, int32_t tag, const CColor& accent, float def)
        : CControl(r, listener, tag), accent_(accent) {
        setMin(0.f);
        setMax(1.f);
        setDefaultValue(def);
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        const CCoord capH = 15, travel = r.getHeight() - capH;
        const CCoord cx = std::floor(r.left + r.getWidth() / 2) + 0.5;
        c->setLineWidth(1);
        for (int i = 0; i <= 10; ++i) {
            const CCoord y = std::floor(r.top + capH / 2 + travel * i / 10.0) + 0.5;
            const bool major = i % 5 == 0;
            c->setFrameColor(major ? CColor(233, 224, 201, 120) : CColor(233, 224, 201, 55));
            const CCoord len = major ? 8 : 5;
            c->drawLine(CPoint(cx - 5 - len, y), CPoint(cx - 5, y));
            c->drawLine(CPoint(cx + 5, y), CPoint(cx + 5 + len, y));
        }
        fillRound(c, CRect(cx - 2.5, r.top, cx + 2.5, r.bottom), 2, CColor(0, 0, 0));
        const CCoord y = r.top + (1.0 - getValueNormalized()) * travel;
        CRect cap(cx - 12, y, cx + 12, y + capH);
        CRect shadow = cap;
        shadow.offset(0, 2);
        fillRound(c, shadow, 2, CColor(0, 0, 0, 150));
        fillRound(c, cap, 2, kCream);
        fillRect(c, CRect(cap.left + 1, cap.top + capH / 2, cap.right - 1, cap.bottom - 1), kCapShade);
        fillRect(c, CRect(cap.left, cap.top + capH / 2 - 1, cap.right, cap.top + capH / 2 + 1), accent_);
        setDirty(false);
    }

    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        if (e.clickCount >= 2) {
            beginEdit();
            setValue(getDefaultValue());
            valueChanged();
            endEdit();
            invalid();
            e.consumed = true;
            return;
        }
        startY_ = e.mousePosition.y;
        startValue_ = getValueNormalized();
        dragging_ = true;
        beginEdit();
        e.consumed = true;
    }

    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!dragging_) return;
        const CCoord travel = getViewSize().getHeight() - 15;
        double delta = (startY_ - e.mousePosition.y) / travel;
        if (e.modifiers.has(ModifierKey::Shift)) delta *= 0.1;
        setValueNormalized(static_cast<float>(clamp01(startValue_ + delta)));
        valueChanged();
        invalid();
        e.consumed = true;
    }

    void onMouseUpEvent(MouseUpEvent& e) override {
        if (!dragging_) return;
        dragging_ = false;
        endEdit();
        e.consumed = true;
    }

    void onMouseCancelEvent(MouseCancelEvent& e) override {
        if (dragging_) {
            dragging_ = false;
            endEdit();
        }
        e.consumed = true;
    }

    CLASS_METHODS(Fader, CControl)

private:
    CColor accent_;
    CCoord startY_ = 0;
    double startValue_ = 0;
    bool dragging_ = false;
};

// A row or column of LED cap buttons choosing one position of a switch parameter.
// With one label it is an on/off toggle.
class LedChoice : public CControl {
public:
    LedChoice(const CRect& r, IControlListener* listener, int32_t tag, std::vector<std::string> labels, bool vertical,
              const CColor& cap = kCream)
        : CControl(r, listener, tag), labels_(std::move(labels)), vertical_(vertical), cap_(cap) {
        setMin(0.f);
        setMax(1.f);
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const int n = static_cast<int>(labels_.size());
        const bool toggle = n == 1;
        const int index = toggle ? 0 : static_cast<int>(std::lround(getValueNormalized() * (n - 1)));
        for (int i = 0; i < n; ++i) {
            const CRect cell = cellRect(i);
            const bool lit = toggle ? getValueNormalized() >= 0.5f : i == index;
            drawLed(c, CPoint(cell.left + cell.getWidth() / 2, cell.top + 4), lit);
            drawCap(c, CRect(cell.left + 2, cell.top + 10, cell.right - 2, cell.top + 28), labels_[i].c_str(), cap_);
        }
        setDirty(false);
    }

    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        const int n = static_cast<int>(labels_.size());
        for (int i = 0; i < n; ++i) {
            if (!cellRect(i).pointInside(e.mousePosition)) continue;
            float v;
            if (n == 1)
                v = getValueNormalized() >= 0.5f ? 0.f : 1.f;
            else
                v = static_cast<float>(i) / static_cast<float>(n - 1);
            beginEdit();
            setValueNormalized(v);
            valueChanged();
            endEdit();
            invalid();
            break;
        }
        e.consumed = true;
    }

    CLASS_METHODS(LedChoice, CControl)

private:
    CRect cellRect(int i) const {
        const CRect r = getViewSize();
        const int n = static_cast<int>(labels_.size());
        if (vertical_) {
            return CRect(r.left, r.top + kPitch * i, r.right, r.top + kPitch * i + 30);
        }
        const CCoord unit = r.getWidth() / n;
        return CRect(r.left + unit * i, r.top, r.left + unit * (i + 1), r.bottom);
    }

    std::vector<std::string> labels_;
    bool vertical_;
    CColor cap_;
};

// Chorus I and II: two orange buttons for one four-position parameter (off, I, II, I+II).
class ChorusControl : public CControl {
public:
    ChorusControl(const CRect& r, IControlListener* listener, int32_t tag) : CControl(r, listener, tag) {
        setMin(0.f);
        setMax(1.f);
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const int mode = static_cast<int>(std::lround(getValueNormalized() * 3));
        const bool lit[2] = {mode == 1 || mode == 3, mode == 2 || mode == 3};
        const char* names[2] = {"I", "II"};
        for (int i = 0; i < 2; ++i) {
            const CRect cell = cellRect(i);
            drawLed(c, CPoint(cell.left + cell.getWidth() / 2, cell.top + 4), lit[i]);
            drawCap(c, CRect(cell.left + 4, cell.top + 10, cell.right - 4, cell.top + 28), names[i], kOrange);
        }
        setDirty(false);
    }

    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        int mode = static_cast<int>(std::lround(getValueNormalized() * 3));
        bool one = mode == 1 || mode == 3, two = mode == 2 || mode == 3;
        if (cellRect(0).pointInside(e.mousePosition)) one = !one;
        else if (cellRect(1).pointInside(e.mousePosition)) two = !two;
        else { e.consumed = true; return; }
        mode = (one ? 1 : 0) + (two ? 2 : 0);
        beginEdit();
        setValueNormalized(mode / 3.f);
        valueChanged();
        endEdit();
        invalid();
        e.consumed = true;
    }

    CLASS_METHODS(ChorusControl, CControl)

private:
    CRect cellRect(int i) const {
        const CRect r = getViewSize();
        return CRect(r.left, r.top + kPitch * i, r.right, r.top + kPitch * i + 30);
    }
};

// + / LED number / − for a many-position switch (osc 2 semitones). Double-click the number to reset.
class Stepper : public CControl {
public:
    Stepper(const CRect& r, IControlListener* listener, int32_t tag, int steps, int offset, float defIndex)
        : CControl(r, listener, tag), steps_(steps), offset_(offset) {
        setMin(0.f);
        setMax(1.f);
        setDefaultValue(defIndex / float(steps - 1));
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        drawCap(c, plusRect(), "+", kCream);
        CRect box(r.left + 3, r.top + kPitch + 6, r.right - 3, r.top + kPitch + 32);
        fillRound(c, box, 3, CColor(20, 5, 4));
        strokeRound(c, box, 3, CColor(0, 0, 0), 2);
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%+d", index() - offset_);
        text(c, buf, box, kLedOn, mono(15));
        drawCap(c, minusRect(), "-", kCream);
        setDirty(false);
    }

    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        int i = index();
        if (plusRect().pointInside(e.mousePosition)) i = std::min(steps_ - 1, i + 1);
        else if (minusRect().pointInside(e.mousePosition)) i = std::max(0, i - 1);
        else if (e.clickCount >= 2) i = static_cast<int>(std::lround(getDefaultValue() * (steps_ - 1)));
        else { e.consumed = true; return; }
        beginEdit();
        setValueNormalized(i / float(steps_ - 1));
        valueChanged();
        endEdit();
        invalid();
        e.consumed = true;
    }

    CLASS_METHODS(Stepper, CControl)

private:
    int index() const { return static_cast<int>(std::lround(getValueNormalized() * (steps_ - 1))); }
    CRect plusRect() const {
        const CRect r = getViewSize();
        return CRect(r.left + 4, r.top + 10, r.right - 4, r.top + 28);
    }
    CRect minusRect() const {
        const CRect r = getViewSize();
        return CRect(r.left + 4, r.top + kPitch * 2 + 10, r.right - 4, r.top + kPitch * 2 + 28);
    }

    int steps_;
    int offset_;
};

// Bipolar horizontal amount slider for the mod matrix, with its value as a percentage.
// Drag (Shift = fine); double-click resets to 0.
class AmountSlider : public CControl {
public:
    AmountSlider(const CRect& r, IControlListener* listener, int32_t tag, const CColor& accent)
        : CControl(r, listener, tag), accent_(accent) {
        setMin(0.f);
        setMax(1.f);
        setDefaultValue(0.5f);
    }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect t = track();
        const CCoord cy = t.top + t.getHeight() / 2;
        fillRound(c, CRect(t.left, cy - 2, t.right, cy + 2), 2, CColor(0, 0, 0));
        const CCoord mid = t.left + t.getWidth() / 2;
        const CCoord x = t.left + getValueNormalized() * t.getWidth();
        fillRect(c, CRect(std::min(mid, x), cy - 1.5, std::max(mid, x), cy + 1.5), accent_);
        fillRect(c, CRect(mid - 0.5, cy - 6, mid + 0.5, cy + 6), CColor(233, 224, 201, 90));
        CRect knob(x - 6, cy - 8, x + 6, cy + 8);
        CRect shadow = knob;
        shadow.offset(0, 1.5);
        fillRound(c, shadow, 2, CColor(0, 0, 0, 150));
        fillRound(c, knob, 2, kCream);
        fillRect(c, CRect(x - 0.75, cy - 6, x + 0.75, cy + 6), accent_);
        char buf[12];
        std::snprintf(buf, sizeof(buf), "%+4.0f%%", (getValueNormalized() * 2.0 - 1.0) * 100.0);
        const CRect r = getViewSize();
        text(c, buf, CRect(t.right + 6, r.top, r.right, r.bottom), kAmber, mono(11), kRightText);
        setDirty(false);
    }

    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        if (e.clickCount >= 2) {
            beginEdit();
            setValueNormalized(0.5f);
            valueChanged();
            endEdit();
            invalid();
            e.consumed = true;
            return;
        }
        startX_ = e.mousePosition.x;
        startValue_ = getValueNormalized();
        dragging_ = true;
        beginEdit();
        e.consumed = true;
    }

    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!dragging_) return;
        double delta = (e.mousePosition.x - startX_) / track().getWidth();
        if (e.modifiers.has(ModifierKey::Shift)) delta *= 0.1;
        setValueNormalized(static_cast<float>(clamp01(startValue_ + delta)));
        valueChanged();
        invalid();
        e.consumed = true;
    }

    void onMouseUpEvent(MouseUpEvent& e) override {
        if (!dragging_) return;
        dragging_ = false;
        endEdit();
        e.consumed = true;
    }

    void onMouseCancelEvent(MouseCancelEvent& e) override {
        if (dragging_) {
            dragging_ = false;
            endEdit();
        }
        e.consumed = true;
    }

    CLASS_METHODS(AmountSlider, CControl)

private:
    CRect track() const {
        const CRect r = getViewSize();
        return CRect(r.left + 6, r.top, r.right - 56, r.bottom);
    }

    CColor accent_;
    CCoord startX_ = 0;
    double startValue_ = 0;
    bool dragging_ = false;
};

// Recessed amber face behind the LOAD menu (the menu itself is transparent on top of it).
class MenuFaceView : public CView {
public:
    MenuFaceView(const CRect& r, const char* s) : CView(r), text_(s) { setMouseEnabled(false); }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        fillRound(c, r, 3, kRecess);
        strokeRound(c, r, 3, CColor(0, 0, 0));
        CRect t = r;
        t.inset(10, 0);
        text(c, text_.c_str(), t, kAmber, mono(12), kLeftText);
        text(c, "v", t, kAmber, mono(10), kRightText);
    }

private:
    std::string text_;
};

std::vector<std::string> names(const char* const* list, int count) {
    return std::vector<std::string>(list, list + count);
}

enum ColumnKind { kColFader, kColSwitch, kColTogglePair, kColToggle, kColChorus, kColStepper, kColLfo2ShapeMode };

} // namespace

// ---------------------------------------------------------------- editor

Editor::Editor(Vst::EditController* controller, double* zoomStore)
    : VSTGUIEditor(controller), zoomStore_(zoomStore) {
    const double z = zoomStore_ ? *zoomStore_ : 1.0;
    ViewRect size(0, 0, static_cast<int32>(std::lround(kWidth * z)), static_cast<int32>(std::lround(kHeight * z)));
    setRect(size);
}

// Scales the whole panel (everything is vector-drawn, so it stays sharp at any size)
// and asks the host to resize the window to match.
void Editor::applyZoom(double zoom) {
    if (zoomStore_) *zoomStore_ = zoom;
    if (!frame) return;
    frame->setZoom(zoom);
    ViewRect r(0, 0, static_cast<int32>(std::lround(kWidth * zoom)), static_cast<int32>(std::lround(kHeight * zoom)));
    if (plugFrame)
        plugFrame->resizeView(this, &r);
    else
        setRect(r);
}

void Editor::track(CControl* c) {
    if (c && c->getTag() >= 0) controls_.push_back(c);
}

void Editor::addCaption(const CRect& r, const char* s) { frame->addView(new CaptionView(r, s)); }

COptionMenu* Editor::addParamMenu(const CRect& r, int param, const std::vector<std::string>& entries) {
    auto* menu = new COptionMenu(r, this, param);
    for (auto e : entries) {
        for (auto& ch : e) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        menu->addEntry(e.c_str());
    }
    menu->setMin(0.f);
    menu->setMax(static_cast<float>(entries.size() - 1));
    menu->setValue(menu->getMax()); // force the label to be built, then show the first entry
    menu->setValue(0.f);
    menu->setFont(mono(11).get());
    menu->setFontColor(kAmber);
    menu->setBackColor(kRecess);
    menu->setFrameColor(CColor(0, 0, 0));
    menu->setStyle(CParamDisplay::kRoundRectStyle);
    menu->setRoundRectRadius(3);
    menu->setHoriAlign(kLeftText);
    menu->setTextInset(CPoint(8, 0));
    frame->addView(menu);
    track(menu);
    return menu;
}

void Editor::addColumn(const Column& col, CCoord x, CCoord top, const CColor& accent) {
    const CCoord h = kCtrlH;
    const CRect area(x, top, x + col.width, top + h);
    const CRect caption(x - 4, top + h + 10, x + col.width + 4, top + h + 26);
    const float def = col.param >= 0 ? dco::kParams[col.param].def : 0.f;
    switch (col.kind) {
        case kColFader: {
            auto* f = new Fader(CRect(x + col.width / 2 - 15, top, x + col.width / 2 + 15, top + h), this, col.param,
                                accent, def);
            frame->addView(f);
            track(f);
            break;
        }
        case kColSwitch: {
            auto* s = new LedChoice(CRect(x + 2, top, x + col.width - 2, top + h), this, col.param, col.labels, true);
            frame->addView(s);
            track(s);
            break;
        }
        case kColToggle: {
            auto* t = new LedChoice(CRect(x + 2, top, x + col.width - 2, top + 30), this, col.param,
                                    {col.labels.empty() ? std::string("ON") : col.labels[0]}, true);
            frame->addView(t);
            track(t);
            break;
        }
        case kColTogglePair: {
            auto* a = new LedChoice(CRect(x + 2, top, x + col.width - 2, top + 30), this, col.param, col.labels, true);
            auto* b = new LedChoice(CRect(x + 2, top + kPitch, x + col.width - 2, top + kPitch + 30), this, col.param2,
                                    {std::string(col.label2)}, true);
            frame->addView(a);
            frame->addView(b);
            track(a);
            track(b);
            break;
        }
        case kColChorus: {
            auto* ch = new ChorusControl(CRect(x + 4, top, x + col.width - 4, top + h), this, col.param);
            frame->addView(ch);
            track(ch);
            break;
        }
        case kColStepper: {
            const int steps = dco::kParams[col.param].steps;
            auto* st = new Stepper(CRect(x + 2, top, x + col.width - 2, top + h), this, col.param, steps,
                                   (steps - 1) / 2, def);
            frame->addView(st);
            track(st);
            break;
        }
        case kColLfo2ShapeMode: {
            addParamMenu(CRect(x + 4, top + 8, x + col.width - 4, top + 30), col.param,
                         names(dco::kLfo2ShapeNames, dco::kNumLfo2Shapes));
            auto* mode = new LedChoice(CRect(x + 24, top + kPitch, x + col.width - 24, top + h), this, col.param2,
                                       {"GLOBAL", "VOICE", "V+KEY"}, true);
            frame->addView(mode);
            track(mode);
            break;
        }
        default: break;
    }
    (void)area;
    if (col.caption && *col.caption) addCaption(caption, col.caption);
}

CCoord Editor::addSection(CCoord x, CCoord y, const char* title, const CColor& accent, const std::vector<Column>& cols,
                          CCoord height) {
    CCoord w = 20;
    for (const auto& c : cols) w += c.width;
    frame->addView(new SectionView(CRect(x, y, x + w, y + height), title, accent));
    CCoord cx = x + 10;
    for (const auto& c : cols) {
        addColumn(c, cx, y + 42, accent);
        cx += c.width;
    }
    return x + w + 8;
}

void Editor::buildModMatrix(CCoord x, CCoord y) {
    const CCoord w = kWidth - 40 - x, h = 150;
    frame->addView(new SectionView(CRect(x, y, x + w, y + h), "MOD MATRIX", kSteel));
    const auto srcNames = names(dco::kModSrcNames, dco::kNumModSrc);
    const auto dstNames = names(dco::kModDstNames, dco::kNumModDst);
    const CCoord colW = (w - 20) / 2;
    for (int slot = 0; slot < 8; ++slot) {
        const CCoord cx = x + 14 + (slot / 4) * colW;
        const CCoord cy = y + 44 + (slot % 4) * 25;
        char num[4];
        std::snprintf(num, sizeof(num), "%d", slot + 1);
        frame->addView(new CaptionView(CRect(cx, cy, cx + 16, cy + 20), num));
        char name[16];
        std::snprintf(name, sizeof(name), "Mod%dSrc", slot + 1);
        addParamMenu(CRect(cx + 22, cy, cx + 152, cy + 20), P(name), srcNames);
        frame->addView(new CaptionView(CRect(cx + 154, cy, cx + 176, cy + 20), "->"));
        std::snprintf(name, sizeof(name), "Mod%dDst", slot + 1);
        addParamMenu(CRect(cx + 178, cy, cx + 318, cy + 20), P(name), dstNames);
        std::snprintf(name, sizeof(name), "Mod%dAmt", slot + 1);
        auto* amt = new AmountSlider(CRect(cx + 326, cy, cx + colW - 20, cy + 20), this, P(name), kSteel);
        frame->addView(amt);
        track(amt);
    }
}

bool PLUGIN_API Editor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, kWidth, kHeight), this);
    frame->setBackgroundColor(kChassis);
    frame->addView(new BackgroundView(CRect(0, 0, kWidth, kHeight)));

    // ---- Header: LED patch display, LOAD menu, engine switch
    display_ = new LedDisplayView(CRect(480, 24, 820, 58), 22);
    frame->addView(display_);

    frame->addView(new MenuFaceView(CRect(832, 27, 932, 55), "LOAD"));
    auto* load = new COptionMenu(CRect(832, 27, 932, 55), this, kTagLoad);
    for (int i = 0; i < dco_preset_count(); ++i) {
        char entry[64];
        std::snprintf(entry, sizeof(entry), "P%02d  %s", i + 1, dco_preset_name(i));
        load->addEntry(entry);
    }
    load->setStyle(CParamDisplay::kNoTextStyle);
    load->setTransparency(true);
    frame->addView(load);

    // UI size: 100 / 125 / 150 / 200 %
    const double zoom = zoomStore_ ? *zoomStore_ : 1.0;
    auto* size = new LedChoice(CRect(480, 64, 720, 100), this, kTagSize, {"100%", "125%", "150%", "200%"}, false);
    int zoomIndex = 0;
    for (int i = 0; i < 4; ++i)
        if (std::fabs(kZooms[i] - zoom) < 0.01) zoomIndex = i;
    size->setValueNormalized(zoomIndex / 3.f);
    frame->addView(size);

    auto* engine = new LedChoice(CRect(kWidth - 250, 20, kWidth - 40, 58), this, kParamQuality, {"BASIC", "ECO", "REAL"},
                                 false);
    frame->addView(engine);
    track(engine);

    // ---- CORE row
    const CCoord rowH = 42 + kCtrlH + 34; // title + grid + captions
    CCoord x = 40, y = 104;
    x = addSection(x, y, "LFO", kOrange,
                   {{40, kColFader, P("LfoRate"), "RATE", {}}, {40, kColFader, P("LfoDelay"), "DELAY", {}}}, rowH);
    x = addSection(x, y, "DCO", kOrange,
                   {{46, kColSwitch, P("DcoRange"), "RANGE", {"16'", "8'", "4'"}},
                    {40, kColFader, P("DcoLfo"), "LFO", {}},
                    {40, kColFader, P("DcoPwm"), "PWM", {}},
                    {62, kColSwitch, P("DcoPwmMode"), "PWM SRC", {"LFO", "MAN"}},
                    {52, kColTogglePair, P("DcoPulse"), "WAVE", {"PULSE"}, P("DcoSaw"), "SAW"},
                    {40, kColFader, P("DcoSub"), "SUB", {}},
                    {40, kColFader, P("DcoNoise"), "NOISE", {}}},
                   rowH);
    x = addSection(x, y, "HPF", kMustard, {{46, kColSwitch, P("Hpf"), "FREQ", {"0", "1", "2", "3"}}}, rowH);
    x = addSection(x, y, "VCF", kMustard,
                   {{40, kColFader, P("VcfFreq"), "FREQ", {}},
                    {40, kColFader, P("VcfRes"), "RES", {}},
                    {58, kColSwitch, P("VcfEnvPol"), "ENV +/-", {"+", "-"}},
                    {40, kColFader, P("VcfEnv"), "ENV", {}},
                    {40, kColFader, P("VcfLfo"), "LFO", {}},
                    {40, kColFader, P("VcfKybd"), "KYBD", {}}},
                   rowH);
    x = addSection(x, y, "VCA", kBrick,
                   {{50, kColSwitch, P("VcaMode"), "MODE", {"ENV", "GATE"}}, {44, kColFader, P("VcaLevel"), "LEVEL", {}}},
                   rowH);
    x = addSection(x, y, "ENV", kBrick,
                   {{40, kColFader, P("EnvA"), "A", {}},
                    {40, kColFader, P("EnvD"), "D", {}},
                    {40, kColFader, P("EnvS"), "S", {}},
                    {40, kColFader, P("EnvR"), "R", {}}},
                   rowH);
    x = addSection(x, y, "CHORUS", kSteel, {{70, kColChorus, P("Chorus"), "MODE", {}}}, rowH);
    x = addSection(x, y, "MASTER", kSteel,
                   {{50, kColFader, P("Analog"), "ANALOG", {}}, {56, kColFader, P("Volume"), "VOLUME", {}}}, rowH);

    // ---- EXTRAS row
    x = 40;
    y = 104 + rowH + 8;
    x = addSection(x, y, "OSC 2", kOrange,
                   {{50, kColSwitch, P("Osc2Wave"), "WAVE", {"OFF", "SAW", "PULSE", "TRI"}},
                    {44, kColSwitch, P("Osc2Octave"), "OCTAVE", {"-2", "-1", "0", "+1", "+2"}},
                    {46, kColStepper, P("Osc2Semi"), "SEMI", {}},
                    {40, kColFader, P("Osc2Fine"), "FINE", {}},
                    {40, kColFader, P("Osc2Pw"), "PW", {}},
                    {40, kColFader, P("Osc2Level"), "LEVEL", {}},
                    {46, kColToggle, P("Osc2Sync"), "SYNC", {"SYNC"}}},
                   rowH);
    x = addSection(x, y, "ENV 2", kBrick,
                   {{40, kColFader, P("Env2A"), "A", {}},
                    {40, kColFader, P("Env2D"), "D", {}},
                    {40, kColFader, P("Env2S"), "S", {}},
                    {40, kColFader, P("Env2R"), "R", {}},
                    {62, kColSwitch, P("VcfEnvSrc"), "VCF ENV", {"ENV1", "ENV2"}},
                    {62, kColSwitch, P("VcaEnvSrc"), "VCA ENV", {"ENV1", "ENV2"}}},
                   rowH);
    x = addSection(x, y, "LFO 2", kMustard,
                   {{126, kColLfo2ShapeMode, P("Lfo2Shape"), "SHAPE / MODE", {}, P("Lfo2Mode"), ""},
                    {40, kColFader, P("Lfo2Rate"), "RATE", {}},
                    {46, kColFader, P("Lfo2Delay"), "DELAY", {}}},
                   rowH);
    // How-it-works notes fill the rest of the row
    frame->addView(new SectionView(CRect(x, y, kWidth - 40, y + rowH), "MATRIX NOTES", kSteel));
    frame->addView(new TextBlockView(CRect(x + 12, y + 44, kWidth - 52, y + rowH - 8),
                                     {"Each slot sends a source to a destination.",
                                      "Amount sets how much and which way.",
                                      "Velocity, key and LFOs swing both ways;",
                                      "envelopes, mod wheel and aftertouch go 0 to 1.",
                                      "Full amount: pitch +/-24 semitones,",
                                      "cutoff +/-10 octaves, resonance +/-4, PWM +/-50%.",
                                      "Random gives each note its own fixed value.",
                                      "Double-click any control to reset it."}));

    // ---- Mod matrix
    buildModMatrix(40, y + rowH + 8);

    frame->open(parent, platformType);
    if (zoom != 1.0) frame->setZoom(zoom);
    updateDisplay();
    refreshFromController();
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { refreshFromController(); }, 40);
    return true;
}

void PLUGIN_API Editor::close() {
    if (timer_) {
        timer_->stop();
        timer_ = nullptr;
    }
    controls_.clear();
    display_ = nullptr;
    if (frame) {
        frame->close();
        frame = nullptr;
    }
}

void Editor::valueChanged(CControl* control) {
    const int32_t tag = control->getTag();
    if (tag == kTagSize) {
        const int i = static_cast<int>(std::lround(control->getValueNormalized() * 3));
        applyZoom(kZooms[std::clamp(i, 0, 3)]);
        return;
    }
    if (tag == kTagLoad) {
        if (auto* menu = dynamic_cast<COptionMenu*>(control)) loadPreset(menu->getCurrentIndex());
        return;
    }
    auto* ctl = getController();
    if (!ctl || tag < 0) return;
    const double v = control->getValueNormalized();
    ctl->setParamNormalized(static_cast<Vst::ParamID>(tag), v);
    ctl->performEdit(static_cast<Vst::ParamID>(tag), v);
    if (tag != static_cast<int32_t>(kParamQuality) && !edited_) {
        edited_ = true;
        updateDisplay();
    }
}

void Editor::loadPreset(int index) {
    auto* ctl = getController();
    if (!ctl || index < 0 || index >= dco_preset_count()) return;
    for (int i = 0; i < dco::kNumParams; ++i) {
        const auto& p = dco::kParams[i];
        const double plain = dco_preset_value(index, i);
        const double v = p.steps > 1 ? plain / double(p.steps - 1) : plain;
        const auto id = static_cast<Vst::ParamID>(i);
        ctl->beginEdit(id);
        ctl->setParamNormalized(id, v);
        ctl->performEdit(id, v);
        ctl->endEdit(id);
    }
    char number[8];
    std::snprintf(number, sizeof(number), "P%02d", index + 1);
    presetNumber_ = number;
    patchName_ = dco_preset_name(index);
    edited_ = false;
    updateDisplay();
    refreshFromController();
}

void Editor::updateDisplay() {
    if (display_) display_->setText(presetNumber_ + " " + patchName_ + (edited_ ? "*" : ""));
}

void Editor::refreshFromController() {
    auto* ctl = getController();
    if (!ctl) return;
    for (auto* c : controls_) {
        if (c->isEditing()) continue;
        const float v = static_cast<float>(ctl->getParamNormalized(static_cast<Vst::ParamID>(c->getTag())));
        if (std::fabs(v - c->getValueNormalized()) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
}

} // namespace dco6a
