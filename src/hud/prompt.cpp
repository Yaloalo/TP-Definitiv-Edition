#include "hud/prompt.hpp"
#include "hud/draw_context.hpp"
#include "hud/idle_fade.hpp"
#include "hud/style.hpp"
#include "core/hooks.hpp"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "d/d_msg_object.h"
#include "m_Do/m_Do_ext.h"
#include "JSystem/JUtility/JUTFont.h"
#include <algorithm>
#include <sstream>
#include <vector>

namespace remaster::hud {
namespace {
std::vector<std::string> g_prompts;

float text_width(JUTFont* font, std::string_view text, float size) {
    // JUTFont's draw boolean controls first-glyph spacing, NOT visibility.
    // Match drawChar_scale(..., true) advances without issuing any GX draw.
    float width = 0.0f;
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned code = static_cast<unsigned char>(text[i]);
        if (font->isLeadByte(code) && i + 1 < text.size()) {
            code = (code << 8) | static_cast<unsigned char>(text[++i]);
        }
        JUTFont::TWidth glyph{};
        font->getWidthEntry(code, &glyph);
        width += font->isFixed() ? font->getFixedWidth() : glyph.field_0x1;
    }
    return width * size / std::max(1, font->getCellWidth());
}

HookAction begin_prompts(ModContext*, void*, void*, void*) {
    g_prompts.clear();
    return HOOK_CONTINUE;
}

void draw_queued(ModContext*, void*, void*, void*) {
    if (g_prompts.empty()) return;
    if (dMsgObject_isTalkNowCheck() || dComIfGp_event_runCheck() || dMeter2Info_getWindowStatus() != 0) {
        g_prompts.clear();
        return;
    }
    auto* font = ui_font();
    if (!font) {
        g_prompts.clear();
        return;
    }
    DrawContext context;
    constexpr float kGlyphW = 13.0f;
    constexpr float kGlyphH = 16.0f;
    constexpr float kLineStep = 18.0f;
    const float maxBoxWidth = std::clamp(mDoGph_gInf_c::getSafeWidthF() - 280.0f, 220.0f, 400.0f);
    const float center = (mDoGph_gInf_c::getSafeMinXF() + mDoGph_gInf_c::getSafeMaxXF()) * 0.5f;
    std::vector<std::string> lines;
    float widestLine = 0.0f;
    for (const auto& prompt : g_prompts) {
        std::istringstream words(prompt);
        std::string word, line;
        while (words >> word) {
            const auto next = line.empty() ? word : line + " " + word;
            if (!line.empty() && text_width(font, next, kGlyphW) > maxBoxWidth) {
                widestLine = std::max(widestLine, text_width(font, line, kGlyphW));
                lines.push_back(line);
                line = word;
            } else {
                line = next;
            }
        }
        if (!line.empty()) {
            widestLine = std::max(widestLine, text_width(font, line, kGlyphW));
            lines.push_back(line);
        }
    }
    g_prompts.clear();
    if (lines.empty()) return;
    const u8 alpha = static_cast<u8>(std::clamp(idle_fade::opacity() * 255.0f, 0.0f, 255.0f));
    if (alpha == 0) return;
    const float boxW = std::clamp(widestLine + 28.0f, 140.0f, maxBoxWidth + 28.0f);
    const float boxH = static_cast<float>(lines.size()) * kLineStep + 10.0f;
    const float boxY = mDoGph_gInf_c::getSafeMaxYF() - 22.0f - boxH;
    draw_panel(center - boxW * 0.5f, boxY, boxW, boxH, alpha);
    float y = boxY + 18.0f;
    for (const auto& row : lines) {
        const float rowW = text_width(font, row, kGlyphW);
        draw_text(font, center - rowW * 0.5f, y, kGlyphW, kGlyphH, row.c_str(),
                  JUtility::TColor(240, 228, 190, alpha), true);
        y += kLineStep;
    }
}
}

void draw_prompt(std::string_view text) {
    if (!text.empty() && std::find(g_prompts.begin(), g_prompts.end(), text) == g_prompts.end()) {
        g_prompts.emplace_back(text);
    }
}

ModResult install_prompts() {
    HookOptions first = HOOK_OPTIONS_INIT, last = HOOK_OPTIONS_INIT;
    first.priority = 30000;
    last.priority = -30000;
    auto r = mods::hook::add_pre<hooks::Shared1>(begin_prompts, &first);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::Shared1>(draw_queued, &last);
    return r;
}
}
