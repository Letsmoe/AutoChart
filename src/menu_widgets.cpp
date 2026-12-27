#include "menu_widgets.hpp"

#include "main.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"
#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/Components/Backgroundable.hpp"
#include "bsml/shared/BSML/Tags/TextSegmentedControlTag.hpp"
#include "bsml/shared/Helpers/utilities.hpp"
#include "custom-types/shared/delegate.hpp"

#include "HMUI/SegmentedControl.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Texture2D.hpp"

#include <algorithm>
#include <map>

namespace autochart {
namespace {

constexpr UnityEngine::Color trackColor{1, 1, 1, 0.12f};

struct SegmentsTag : BSML::TextSegmentedControlTag {
    using BSML::TextSegmentedControlTag::CreateObject;
};

}

// Sprites are kept for as long as the game runs: the list is rebuilt often and decoding a cover is slow.
UnityEngine::Sprite* loadSprite(const std::filesystem::path& image) {
    static std::map<std::filesystem::path, safe_ptr<UnityEngine::Sprite*>> sprites;
    const auto known = sprites.find(image);
    if (known != sprites.end()) {
        return known->second.ptr();
    }
    UnityEngine::Sprite* sprite = BSML::Lite::FileToSprite(image.string());
    if (!sprite) {
        return nullptr;
    }
    sprite->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    sprite->get_texture()->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    sprites[image] = sprite;
    return sprite;
}

// Containers from BSML stretch with their parent, which would add the parent's size to theirs.
void place(UnityEngine::RectTransform* element, const Box& box) {
    element->set_anchorMin({0.5f, 0.5f});
    element->set_anchorMax({0.5f, 0.5f});
    element->set_pivot({0.5f, 0.5f});
    element->set_anchoredPosition({box.x, box.y});
    element->set_sizeDelta({box.width, box.height});
}

void place(UnityEngine::UI::Button* button, const Box& box) {
    place(button->get_transform().cast<UnityEngine::RectTransform>(), box);
}

HMUI::CurvedTextMeshPro* addText(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color) {
    auto* label = BSML::Lite::CreateText(root, "", TMPro::FontStyles::Normal, fontSize);
    place(label->get_rectTransform(), box);
    label->set_color(color);
    label->set_alignment(TMPro::TextAlignmentOptions::Center);
    label->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
    return label;
}

HMUI::ImageView* addImage(UnityEngine::Transform* root, UnityEngine::Sprite* sprite, const Box& box, UnityEngine::Color color) {
    auto* image = BSML::Lite::CreateImage(root, sprite);
    place(image->get_rectTransform(), box);
    image->set_color(color);
    return image;
}

void addClickableText(UnityEngine::Transform* root, const std::string& text, float fontSize, const Box& box,
                      const std::function<void()>& onClick) {
    auto* label = BSML::Lite::CreateClickableText(root, text, TMPro::FontStyles::Normal, fontSize, onClick);
    place(label->get_rectTransform(), box);
    label->set_alignment(TMPro::TextAlignmentOptions::Center);
    label->set_overflowMode(TMPro::TextOverflowModes::Overflow);
}

UnityEngine::UI::Button* addMainButton(UnityEngine::Transform* root, const std::string& text, const std::function<void()>& onClick) {
    const UnityEngine::Vector2 position{actionBox.x, actionBox.y};
    const UnityEngine::Vector2 size{actionBox.width, actionBox.height};
    auto* button = BSML::Lite::CreateUIButton(root, text, "PlayButton", position, size, onClick);
    place(button, actionBox);
    BSML::Lite::SetButtonTextSize(button, 5.5f);
    return button;
}

void addSmallButton(UnityEngine::Transform* root, const std::string& text, const Box& box, const std::function<void()>& onClick) {
    place(BSML::Lite::CreateUIButton(root, text, {box.x, box.y}, {box.width, box.height}, onClick), box);
}

UnityEngine::GameObject* addPart(UnityEngine::Transform* root, const char* name) {
    auto part = UnityEngine::GameObject::New_ctor(name);
    part->get_transform()->SetParent(root, false);
    place(part->AddComponent<UnityEngine::RectTransform*>(), {0, 0, 0, 0});
    return part;
}

void addBackground(UnityEngine::Transform* root, const Box& box) {
    auto background = UnityEngine::GameObject::New_ctor("AutoChartBackground");
    background->get_transform()->SetParent(root, false);
    place(background->AddComponent<UnityEngine::RectTransform*>(), box);
    background->AddComponent<BSML::Backgroundable*>()->ApplyBackground("round-rect-panel");
}

void setSegments(HMUI::TextSegmentedControl* control, const std::vector<std::string_view>& names, int selected) {
    auto texts = ListW<StringW>::New();
    for (std::string_view name : names) {
        texts->Add(name);
    }
    control->SetTexts(*reinterpret_cast<System::Collections::Generic::List_1<StringW>*>(texts.convert()), nullptr);
    control->SelectCellWithNumber(selected);
}

HMUI::TextSegmentedControl* addSegments(UnityEngine::Transform* root, const std::vector<std::string_view>& names, int selected,
                                        const Box& box, const std::function<void(int)>& onSelected) {
    auto object = SegmentsTag{}.CreateObject(root);
    auto control = object->GetComponent<HMUI::TextSegmentedControl*>();
    place(object->get_transform().cast<UnityEngine::RectTransform>(), box);
    setSegments(control, names, selected);
    control->add_didSelectCellEvent(custom_types::MakeDelegate<System::Action_2<UnityW<HMUI::SegmentedControl>, int>*>(
        std::function<void(UnityW<HMUI::SegmentedControl>, int)>(
            [onSelected](UnityW<HMUI::SegmentedControl>, int index) { onSelected(index); })));
    return control;
}

void ProgressBar::show(float fraction) {
    const float width = box.width * std::clamp(fraction, 0.0f, 1.0f);
    const float left = box.x - box.width / 2;
    place(fill->get_rectTransform(), {left + width / 2, box.y, width, box.height});
}

ProgressBar addProgressBar(UnityEngine::Transform* root, const Box& box) {
    UnityEngine::Sprite* whitePixel = BSML::Utilities::ImageResources::GetWhitePixel();
    addImage(root, whitePixel, box, trackColor);
    HMUI::ImageView* fill = addImage(root, whitePixel, box, activeColor);
    fill->set_gradient(true);
    fill->set_color0(pinkColor);
    fill->set_color1(cyanColor);
    return {box, fill};
}

}
