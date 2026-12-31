#include "game/ui_panel.h"

#include "game/chart.h"

#include <utility>

namespace circuit::game {

void UiPanel::fill(glm::vec2 from, glm::vec2 to, const TextColor& color) {
    elements.push_back({Element::Kind::kFill, from, to, 0.0F, {}, color, {}});
}

void UiPanel::line(glm::vec2 from, glm::vec2 to, float width, const TextColor& color) {
    elements.push_back({Element::Kind::kLine, from, to, width, {}, color, {}});
}

void UiPanel::text(glm::vec2 from, float capital, std::string_view text, const TextColor& color) {
    elements.push_back({Element::Kind::kText, from, from, capital, slashed(text), color, {}});
}

void UiPanel::text_right(glm::vec2 right_top, float capital, std::string_view text, const TextColor& color) {
    this->text(right_top - glm::vec2(text_width_px(text, capital), 0.0F), capital, text, color);
}

void UiPanel::text_centred(glm::vec2 middle, float capital, std::string_view text, const TextColor& color) {
    this->text(middle - glm::vec2(text_width_px(text, capital), capital) / 2.0F, capital, text, color);
}

void UiPanel::picture(glm::vec2 from, std::shared_ptr<const core::Image> image) {
    elements.push_back({Element::Kind::kPicture, from, from, 0.0F, {}, {}, std::move(image)});
}

core::Image paint(const UiPanel& panel) {
    TextCanvas canvas(panel.size_px);
    for (const UiPanel::Element& element : panel.elements) {
        switch (element.kind) {
        case UiPanel::Element::Kind::kFill:
            canvas.fill(element.from, element.to, element.color);
            break;
        case UiPanel::Element::Kind::kLine:
            canvas.line(element.from, element.to, element.size, element.color);
            break;
        case UiPanel::Element::Kind::kText:
            canvas.write(element.from, element.size, element.text, element.color);
            break;
        case UiPanel::Element::Kind::kPicture:
            canvas.copy(*element.picture, glm::ivec2(element.from));
            break;
        }
    }
    return canvas.image();
}

} // namespace circuit::game
