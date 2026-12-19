#pragma once
#include <algorithm>
#include "d/d_com_inf_game.h"
#include "m_Do/m_Do_graphic.h"
#include "JSystem/J2DGraph/J2DOrthoGraph.h"

namespace remaster::hud {
// Native panes leave their own matrices/scissor active. Custom overlays must
// establish projection and clean 2D GX state BEFORE drawing, then restore the game's current port.
class DrawContext {
    J2DGrafContext* previous_;
    J2DOrthoGraph port_;
    float minX_ = 0.0f;
    float minY_ = 0.0f;
    float width_ = FB_WIDTH;
    float height_ = FB_HEIGHT;
public:
    explicit DrawContext(bool menu = false)
        : previous_(dComIfGp_getCurrentGrafPort()),
          port_(0, 0, FB_WIDTH, FB_HEIGHT, -1, 1) {
        if (menu) {
            // Fit a 608 x 448 sheet without stretching on wide/tall displays.
            const float h = std::max(1.0f, mDoGph_gInf_c::getHeightF());
            const float ratio = mDoGph_gInf_c::getWidthF() / h;
            width_ = std::max(608.0f, 448.0f * ratio);
            height_ = width_ / std::max(0.01f, ratio);
            minX_ = (608.0f - width_) * 0.5f;
            minY_ = (448.0f - height_) * 0.5f;
            port_.setOrtho(minX_, minY_, width_, height_, -1, 1);
        } else {
            minX_ = mDoGph_gInf_c::getMinXF();
            minY_ = mDoGph_gInf_c::getMinYF();
            width_ = mDoGph_gInf_c::getWidthF();
            height_ = mDoGph_gInf_c::getHeightF();
            port_.setOrtho(minX_, minY_, width_, height_, -1, 1);
        }
        port_.setPort();
        port_.setup2D();
    }
    ~DrawContext() {
        if (previous_) {
            previous_->setPort();
            previous_->setup2D();
        }
    }
    J2DOrthoGraph& port() { return port_; }
    float min_x() const { return minX_; }
    float min_y() const { return minY_; }
    float width() const { return width_; }
    float height() const { return height_; }
    DrawContext(const DrawContext&) = delete;
    DrawContext& operator=(const DrawContext&) = delete;
};
}
