#include "game/ui_panel.h"

#include <utility>

namespace circuit::game {

void UiPanel::fill(glm::vec2 from, glm::vec2 to, const TextColor& color) {
    fill_round(from, to, 0.0F, color);
}

void UiPanel::fill_round(glm::vec2 from, glm::vec2 to, float radius, const TextColor& color) {
    Element& added = elements.emplace_back();
    added.kind = Element::Kind::kFill;
    added.from = from;
    added.to = to;
    added.size = radius;
    added.color = color;
}

void UiPanel::line(glm::vec2 from, glm::vec2 to, float width, const TextColor& color) {
    fill_round(from, to, width, color);
    elements.back().kind = Element::Kind::kLine;
}

void UiPanel::text(glm::vec2 from, float capital, std::string_view text, const TextColor& color,
                   Weight weight) {
    fill_round(from, from, capital, color);
    elements.back().kind = Element::Kind::kText;
    elements.back().text = text;
    elements.back().weight = weight;
}

void UiPanel::text_right(glm::vec2 right_top, float capital, std::string_view text, const TextColor& color,
                         Weight weight) {
    this->text(right_top - glm::vec2(print_width_px(text, capital, weight), 0.0F), capital, text, color,
               weight);
}

void UiPanel::text_centred(glm::vec2 middle, float capital, std::string_view text, const TextColor& color,
                           Weight weight) {
    this->text(middle - glm::vec2(print_width_px(text, capital, weight), capital) / 2.0F, capital, text,
               color, weight);
}

void UiPanel::symbol(glm::vec2 middle, float size, Symbol symbol, const TextColor& color) {
    fill_round(middle, middle, size, color);
    elements.back().kind = Element::Kind::kSymbol;
    elements.back().symbol = symbol;
}

void UiPanel::picture(glm::vec2 from, std::shared_ptr<const core::Image> image) {
    fill_round(from, from, 0.0F, {});
    elements.back().kind = Element::Kind::kPicture;
    elements.back().picture = std::move(image);
}

core::Image paint(const UiPanel& panel) {
    TextCanvas canvas(panel.size_px);
    for (const UiPanel::Element& element : panel.elements) {
        switch (element.kind) {
        case UiPanel::Element::Kind::kFill:
            if (element.size > 0.0F) {
                canvas.fill_round(element.from, element.to, element.size, element.color);
            } else {
                canvas.fill(element.from, element.to, element.color);
            }
            break;
        case UiPanel::Element::Kind::kLine:
            canvas.line(element.from, element.to, element.size, element.color);
            break;
        case UiPanel::Element::Kind::kText:
            canvas.print(element.from, element.size, element.text, element.color, element.weight);
            break;
        case UiPanel::Element::Kind::kPicture:
            canvas.copy(*element.picture, glm::ivec2(element.from));
            break;
        case UiPanel::Element::Kind::kSymbol:
            draw(canvas, element.symbol, element.from, element.size, element.color);
            break;
        }
    }
    return canvas.image();
}

} // namespace circuit::game
