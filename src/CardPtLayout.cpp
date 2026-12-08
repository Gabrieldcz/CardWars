#include "CardPtLayout.hpp"

#include <mutex>
#include <nlohmann/json.hpp>

namespace cw {

namespace {

using nlohmann::json;

bool readRect(const json& arr, PtRect& out) {
    if (!arr.is_array() || arr.size() != 4) return false;
    for (int i = 0; i < 4; ++i) {
        if (!arr[static_cast<std::size_t>(i)].is_number_integer()) return false;
    }
    out.x = arr[0].get<int>();
    out.y = arr[1].get<int>();
    out.w = arr[2].get<int>();
    out.h = arr[3].get<int>();
    return out.w > 0 && out.h > 0;
}

std::mutex g_layoutMutex;
std::shared_ptr<const PtLayoutRegistry> g_globalLayouts = std::make_shared<const PtLayoutRegistry>();

} // namespace

bool PtLayoutRegistry::parseJson(const std::string& jsonText, std::string& error) {
    json root;
    try {
        root = json::parse(jsonText);
    } catch (const std::exception& e) {
        error = std::string("card_pt_layout inválido: ") + e.what();
        return false;
    }
    if (!root.is_object() || !root.contains("cards") || !root["cards"].is_object()) {
        error = "card_pt_layout sem objeto 'cards'";
        return false;
    }

    std::unordered_map<int, PtCardLayout> parsed;
    parsed.reserve(root["cards"].size());
    for (const auto& [k, v] : root["cards"].items()) {
        if (!v.is_object()) continue;
        int cardId = -1;
        try {
            cardId = std::stoi(k);
        } catch (...) {
            continue;
        }
        if (cardId < 0) continue;

        PtCardLayout layout;
        layout.cardId = cardId;
        if (const auto it = v.find("tpl"); it != v.end() && it->is_string()) layout.tpl = it->get<std::string>();
        if (const auto it = v.find("light"); it != v.end() && it->is_boolean()) layout.lightRules = it->get<bool>();
        if (const auto it = v.find("baked"); it != v.end() && it->is_boolean()) layout.baked = it->get<bool>();
        if (const auto it = v.find("titleBox"); it != v.end()) layout.hasTitle = readRect(*it, layout.titleBox);
        if (const auto it = v.find("typeBox"); it != v.end()) layout.hasType = readRect(*it, layout.typeBox);
        if (const auto it = v.find("rulesBox"); it != v.end()) layout.hasRules = readRect(*it, layout.rulesBox);

        if (const auto pit = v.find("patches"); pit != v.end() && pit->is_array()) {
            for (const auto& p : *pit) {
                if (!p.is_object()) continue;
                PtPatchSub sub;
                // A field with the wrong type (e.g. "dx":"12") used to throw out of the loader thread and close the game.
                const auto num = [&p](const char* key) {
                    const auto f = p.find(key);
                    return f != p.end() && f->is_number() ? f->get<int>() : 0;
                };
                sub.dx = num("dx");
                sub.dy = num("dy");
                sub.w = num("w");
                sub.h = num("h");
                sub.sy = num("sy");
                if (sub.w > 0 && sub.h > 0) layout.patches.push_back(sub);
            }
        }
        parsed.emplace(cardId, std::move(layout));
    }

    byCard_ = std::move(parsed);
    return true;
}

const PtCardLayout* PtLayoutRegistry::findCard(int cardId) const {
    const auto it = byCard_.find(cardId);
    return it == byCard_.end() ? nullptr : &it->second;
}

std::shared_ptr<const PtLayoutRegistry> PtLayoutRegistry::global() {
    std::lock_guard<std::mutex> lock(g_layoutMutex);
    return g_globalLayouts;
}

void PtLayoutRegistry::setGlobal(PtLayoutRegistry reg) {
    auto next = std::make_shared<const PtLayoutRegistry>(std::move(reg));
    std::lock_guard<std::mutex> lock(g_layoutMutex);
    g_globalLayouts = std::move(next);
}

} // namespace cw
