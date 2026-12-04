#pragma once
// Layout rectangles and cleaned background patch metadata for localized original card rendering.
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cw {

struct PtRect {
    int x = 0, y = 0, w = 0, h = 0;
};

struct PtPatchSub {
    int dx = 0, dy = 0, w = 0, h = 0, sy = 0;
};

struct PtCardLayout {
    int cardId = -1;
    std::string tpl;   // "std", "hero", "teamwork", "landscape"
    bool lightRules = false;
    bool baked = false;
    bool hasTitle = false;
    PtRect titleBox{};
    bool hasType = false;
    PtRect typeBox{};
    bool hasRules = false;
    PtRect rulesBox{};
    std::vector<PtPatchSub> patches;
};

class PtLayoutRegistry {
public:
    bool parseJson(const std::string& jsonText, std::string& error);
    void clear() { byCard_.clear(); }
    bool empty() const { return byCard_.empty(); }
    std::size_t size() const { return byCard_.size(); }
    const PtCardLayout* findCard(int cardId) const;

    static std::shared_ptr<const PtLayoutRegistry> global();
    static void setGlobal(PtLayoutRegistry reg);

private:
    std::unordered_map<int, PtCardLayout> byCard_;
};

} // namespace cw
