#include "game/symbols.h"

#include <array>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <vector>

namespace circuit::game {
namespace {

/// Draws in a square from -1 to 1, right and down.
class Pen {
public:
    Pen(TextCanvas& canvas, glm::vec2 middle, float size, const TextColor& color)
        : canvas_(&canvas), middle_(middle), half_(size / 2.0F), color_(color) {}

    void path(std::initializer_list<glm::vec2> points, float width = 0.17F) const {
        const glm::vec2* last = nullptr;
        for (const glm::vec2& point : points) {
            if (last != nullptr) {
                canvas_->line(at(*last), at(point), width * half_, color_);
            }
            last = &point;
        }
    }
    /// Any shape, and its mirror image on the left if it is one half of something.
    void shape(std::initializer_list<glm::vec2> points, bool mirrored = false) const {
        std::vector<glm::vec2> corners;
        for (const glm::vec2& point : points) {
            corners.push_back(at(point));
        }
        canvas_->shape(corners, color_);
        if (mirrored) {
            for (glm::vec2& corner : corners) {
                corner.x = 2.0F * middle_.x - corner.x;
            }
            canvas_->shape(corners, color_);
        }
    }
    void ring(glm::vec2 centre, float radius, float width = 0.17F) const {
        canvas_->circle(at(centre), radius * half_, width * half_, color_);
    }
    void dot(glm::vec2 centre, float radius) const { canvas_->disc(at(centre), radius * half_, color_); }

private:
    glm::vec2 at(glm::vec2 point) const { return middle_ + point * half_; }
    TextCanvas* canvas_;
    glm::vec2 middle_;
    float half_;
    TextColor color_;
};

/// Head and shoulders.
void person(const Pen& pen, glm::vec2 middle, float size) {
    pen.dot(middle + size * glm::vec2(0.0F, -0.42F), 0.36F * size);
    pen.shape({middle + size * glm::vec2(-0.68F, 0.80F), middle + size * glm::vec2(-0.60F, 0.38F),
               middle + size * glm::vec2(-0.34F, 0.14F), middle + size * glm::vec2(0.34F, 0.14F),
               middle + size * glm::vec2(0.60F, 0.38F), middle + size * glm::vec2(0.68F, 0.80F)});
}

} // namespace

void draw(TextCanvas& canvas, Symbol symbol, glm::vec2 middle_px, float size_px, const TextColor& color) {
    const Pen pen(canvas, middle_px, size_px, color);
    switch (symbol) {
    case Symbol::kMap: // A needle in the ground.
        pen.ring({0.0F, -0.30F}, 0.52F, 0.20F);
        pen.dot({0.0F, -0.30F}, 0.17F);
        pen.shape({{-0.46F, 0.02F}, {0.46F, 0.02F}, {0.0F, 0.92F}});
        break;
    case Symbol::kAircraft: // From above.
        pen.shape({{0.0F, -1.0F},
                   {0.11F, -0.62F},
                   {0.14F, -0.22F},
                   {0.88F, 0.36F},
                   {0.88F, 0.52F},
                   {0.17F, 0.44F},
                   {0.17F, 0.58F},
                   {0.44F, 0.82F},
                   {0.44F, 0.96F},
                   {0.0F, 0.88F}},
                  true);
        break;
    case Symbol::kPilot:
        person(pen, {0.0F, 0.0F}, 1.0F);
        break;
    case Symbol::kSetup: // Three sliders.
        for (const glm::vec2 knob : {glm::vec2(0.35F, -0.62F), {-0.38F, 0.0F}, {0.12F, 0.62F}}) {
            pen.path({{-0.85F, knob.y}, {0.85F, knob.y}}, 0.13F);
            pen.dot(knob, 0.23F);
        }
        break;
    case Symbol::kFriends:
        person(pen, {-0.38F, 0.10F}, 0.86F);
        person(pen, {0.56F, -0.02F}, 0.64F);
        break;
    case Symbol::kTakeOff:
        pen.shape({{-0.62F, -0.80F}, {0.80F, 0.0F}, {-0.62F, 0.80F}, {-0.30F, 0.0F}});
        break;
    case Symbol::kReady:
        pen.path({{-0.62F, 0.05F}, {-0.18F, 0.50F}, {0.66F, -0.48F}}, 0.24F);
        break;
    case Symbol::kWarning:
        pen.path({{0.0F, -0.78F}, {0.84F, 0.68F}, {-0.84F, 0.68F}, {0.0F, -0.78F}});
        pen.path({{0.0F, -0.24F}, {0.0F, 0.18F}}, 0.19F);
        pen.dot({0.0F, 0.43F}, 0.11F);
        break;
    case Symbol::kCopy:
        pen.path({{-0.25F, -0.40F}, {0.72F, -0.40F}, {0.72F, 0.80F}, {-0.25F, 0.80F}, {-0.25F, -0.40F}});
        pen.path({{-0.50F, 0.42F}, {-0.72F, 0.42F}, {-0.72F, -0.80F}, {0.25F, -0.80F}, {0.25F, -0.64F}});
        break;
    case Symbol::kLeave:
        pen.path({{0.05F, -0.72F}, {-0.70F, -0.72F}, {-0.70F, 0.72F}, {0.05F, 0.72F}});
        pen.path({{-0.25F, 0.0F}, {0.78F, 0.0F}});
        pen.path({{0.42F, -0.38F}, {0.80F, 0.0F}, {0.42F, 0.38F}});
        break;
    case Symbol::kBack:
        pen.path({{0.28F, -0.56F}, {-0.28F, 0.0F}, {0.28F, 0.56F}}, 0.22F);
        break;
    case Symbol::kOnward:
        pen.path({{-0.28F, -0.56F}, {0.28F, 0.0F}, {-0.28F, 0.56F}}, 0.22F);
        break;
    }
}

} // namespace circuit::game
