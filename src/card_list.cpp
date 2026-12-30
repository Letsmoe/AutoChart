#include "card_list.hpp"

#include "paths.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include "HMUI/TableView.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "UnityEngine/RectTransform.hpp"

namespace autochart {
namespace {

constexpr Box imageBox{13, 23.5f, 14, 14};
constexpr Box titleLineBox{45.5f, 27.5f, 45, 8};
constexpr Box subtitleLineBox{45.5f, 22, 45, 6};
constexpr Box detailLineBox{45.5f, 17.8f, 45, 6};
constexpr float titleLineFontSize = 5;
constexpr float detailLineFontSize = 3.2f;

constexpr Box listBox{37, -8, 64, 44};
// BSML makes the arrows above and below the list this high, which leaves too little for the rows.
constexpr float givenArrowHeight = 8;
constexpr float arrowHeight = 5;

HMUI::CurvedTextMeshPro* addLine(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color) {
    auto* line = addText(root, fontSize, box, color);
    line->set_richText(false);
    line->set_alignment(TMPro::TextAlignmentOptions::Left);
    return line;
}

void shrinkArrow(UnityEngine::Transform* column, int child) {
    column->GetChild(child).cast<UnityEngine::RectTransform>()->set_sizeDelta({arrowHeight, arrowHeight});
}

}

void CardHeader::build(UnityEngine::Transform* root) {
    image = addImage(root, loadSprite(paths::defaultCover), imageBox, activeColor);
    titleText = addLine(root, titleLineFontSize, titleLineBox, activeColor);
    subtitleText = addLine(root, artistFontSize, subtitleLineBox, cyanColor);
    detailText = addLine(root, detailLineFontSize, detailLineBox, mutedColor);
}

void CardHeader::show(const std::filesystem::path& cover, const std::string& title, const std::string& subtitle,
                      const std::string& detail) {
    image->set_sprite(loadSprite(cover));
    titleText->set_text(title);
    subtitleText->set_text(subtitle);
    detailText->set_text(detail);
}

void CardList::build(UnityEngine::Transform* root, const std::function<void(int)>& onPressed) {
    const float freedHeight = 2 * (givenArrowHeight - arrowHeight);
    list = BSML::Lite::CreateScrollableList(root, {listBox.width, listBox.height + freedHeight}, onPressed);
    UnityW<UnityEngine::Transform> column = list->get_transform()->get_parent();
    place(column.cast<UnityEngine::RectTransform>(), listBox);
    shrinkArrow(column.ptr(), 0);
    shrinkArrow(column.ptr(), column->get_childCount() - 1);
    shownOwner.clear();
    shownRows.clear();
}

void CardList::show(const std::string& owner, const std::vector<CardRow>& rows) {
    const bool isSameOwner = owner == shownOwner;
    if (!isSameOwner || rows != shownRows) {
        auto cells = ListW<BSML::CustomCellInfo*>::New();
        for (const CardRow& row : rows) {
            cells->Add(BSML::CustomCellInfo::construct(row.title, row.detail, loadSprite(row.cover)));
        }
        list->data = cells;
        shownOwner = owner;
        shownRows = rows;
        if (isSameOwner) {
            list->tableView->ReloadDataKeepingPosition();
        } else {
            list->tableView->ReloadData();
        }
    }
    // A pressed row opens another card and is not selected on the way back.
    list->tableView->ClearSelection();
}

}
