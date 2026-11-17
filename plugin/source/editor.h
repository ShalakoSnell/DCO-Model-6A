// DCO Model 6A VST3 plugin: the vintage panel, drawn in code with VSTGUI (no bitmaps).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/vstgui.h"

#include <string>
#include <vector>

namespace dco6a {

class LedDisplayView;

class Editor : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener {
public:
    Editor(Steinberg::Vst::EditController* controller, double* zoomStore);

    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
    void PLUGIN_API close() override;
    // The frame's size follows its zoom (applyZoom); the host's onSize only records the new rect.
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect* newSize) override {
        return Steinberg::Vst::EditorView::onSize(newSize);
    }

    // IControlListener
    void valueChanged(VSTGUI::CControl* control) override;

    static constexpr VSTGUI::CCoord kWidth = 1440;
    static constexpr VSTGUI::CCoord kHeight = 810;
    static constexpr double kZooms[4] = {1.0, 1.25, 1.5, 2.0};

private:
    // Layout helpers (editor.cpp)
    struct Column {
        VSTGUI::CCoord width;
        int kind;              // see editor.cpp
        int param;
        const char* caption;
        std::vector<std::string> labels;
        int param2 = -1;       // second parameter for two-toggle columns
        const char* label2 = "";
    };
    VSTGUI::CCoord addSection(VSTGUI::CCoord x, VSTGUI::CCoord y, const char* title, const VSTGUI::CColor& accent,
                              const std::vector<Column>& columns, VSTGUI::CCoord height);
    void addColumn(const Column& c, VSTGUI::CCoord x, VSTGUI::CCoord top, const VSTGUI::CColor& accent);
    void addCaption(const VSTGUI::CRect& r, const char* text);
    VSTGUI::COptionMenu* addParamMenu(const VSTGUI::CRect& r, int param, const std::vector<std::string>& names);
    void buildModMatrix(VSTGUI::CCoord x, VSTGUI::CCoord y);
    void track(VSTGUI::CControl* c);
    void refreshFromController();
    void loadPreset(int index);
    void updateDisplay();
    void applyZoom(double zoom);

    std::vector<VSTGUI::CControl*> controls_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    LedDisplayView* display_ = nullptr;
    std::string patchName_ = "INIT";
    std::string presetNumber_ = "USR";
    bool edited_ = false;
    double* zoomStore_ = nullptr; // owned by the controller, saved with the project
};

} // namespace dco6a
