#include "CatalogLoader.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "CardCatalog.hpp"
#include "CardPtLayout.hpp"
#include "Config.hpp"
#include "HttpClient.hpp"
#include "PakVfs.hpp"

namespace cw {

namespace {

using nlohmann::json;
namespace fs = std::filesystem;

bool fetchAllFromApi(json& all, std::string& error) {
    all = json::array();
    std::string url = config::kApiCardsFirstPageUrl;
    int expectedTotal = -1;

    for (int page = 0; page < config::kMaxPages; ++page) {
        std::string httpError;
        const auto body = httpGet(url, httpError);
        if (!body) { error = "GET " + url + ": " + httpError; return false; }

        ApiPage parsed;
        try {
            parsed = parseApiPage(*body);
        } catch (const std::exception& e) {
            error = "página " + std::to_string(page) + ": " + e.what();
            return false;
        }
        if (expectedTotal < 0) expectedTotal = parsed.total;
        for (auto& rec : parsed.data) all.push_back(std::move(rec));
        if (static_cast<int>(all.size()) > config::kMaxCatalogCards) { error = "catálogo maior que o limite de sanidade"; return false; }

        if (parsed.next.empty()) {
            if (static_cast<int>(all.size()) != expectedTotal) {
                error = "recebi " + std::to_string(all.size()) + " cartas, a API informa " + std::to_string(expectedTotal);
                return false;
            }
            return true;
        }
        if (parsed.next.rfind(config::kApiAllowedUrlPrefix, 0) != 0) {
            error = "recusei seguir uma URL fora do host da API: " + parsed.next;
            return false;
        }
        url = parsed.next;
    }
    error = "páginas demais";
    return false;
}

bool readText(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

void writeText(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (out) out << text;
}

bool readSignedCache(const fs::path& dir, json& all, std::string& error, bool& tampered) {
    std::string content, sig;
    if (!vfs::readAsset(config::kCacheFileName, content) && !readText(dir / config::kCacheFileName, content)) {
        error = "sem cache em " + (dir / config::kCacheFileName).string();
        return false;
    }
    if ((!vfs::readAsset(config::kCacheSignatureFileName, sig) && !readText(dir / config::kCacheSignatureFileName, sig)) || sig != contentSignature(content)) {
        tampered = true;
        error = "o cache de cartas foi alterado ou não tem assinatura válida, recusado";
        return false;
    }
    try {
        all = json::parse(content);
    } catch (const json::parse_error& e) {
        error = std::string("o cache não é um JSON válido: ") + e.what();
        return false;
    }
    if (!all.is_array()) { error = "o cache não é uma lista JSON"; return false; }
    return true;
}

CatalogResult finish(const json& all, const fs::path& dir, std::string source, std::vector<std::string> warnings) {
    ParseOutcome parsed = parseCardArray(all);
    CatalogResult r;
    r.cards = std::move(parsed.cards);
    r.source = std::move(source);
    r.warnings = std::move(warnings);
    for (auto& e : parsed.errors) r.warnings.push_back(std::move(e));
    r.abilityStats = attachAbilities(r.cards);

    std::string text;
    if (vfs::readAsset(config::kTranslationFileName, text) || readText(dir / config::kTranslationFileName, text)) {
        try {
            r.translationStats = applyTranslations(r.cards, json::parse(text));
        } catch (const std::exception& e) {
            r.warnings.push_back(std::string("pt_br.json inválido, cartas ficam em inglês: ") + e.what());
        }
    } else {
        r.warnings.push_back("pt_br.json não encontrado, cartas ficam em inglês");
    }

    std::string layoutText;
    if (vfs::readAsset("card_pt_layout.json", layoutText) || readText(dir / "card_pt_layout.json", layoutText)) {
        PtLayoutRegistry reg;
        std::string layoutErr;
        if (reg.parseJson(layoutText, layoutErr)) {
            PtLayoutRegistry::setGlobal(std::move(reg));
        } else {
            r.warnings.push_back(layoutErr);
        }
    }
    return r;
}

} // namespace

std::optional<CatalogResult> loadCatalog(const fs::path& dataDir, std::string& error) {
    std::error_code ec;
    fs::create_directories(dataDir, ec);

    json all;
    // The catalog packed in data.pak matches the artwork packed with it. The site renamed every
    // image in Dec/2026 (generated/medium/Name.png -> regular/<uuid>.png), so a fresh API catalog
    // points at files the pak does not have and every card would have to be downloaded again.
    {
        std::string content, sig;
        if (vfs::readPakOnly(config::kCacheFileName, content) &&
            vfs::readPakOnly(config::kCacheSignatureFileName, sig) && sig == contentSignature(content)) {
            try {
                all = json::parse(content);
                if (all.is_array() && !all.empty()) return finish(all, dataDir, "pacote", {});
            } catch (const json::parse_error&) {}
        }
    }

    std::string apiError;
    if (fetchAllFromApi(all, apiError)) {
        const std::string dumped = all.dump();
        writeText(dataDir / config::kCacheFileName, dumped);
        writeText(dataDir / config::kCacheSignatureFileName, contentSignature(dumped));
        return finish(all, dataDir, "api", {});
    }

    std::string cacheError;
    bool tampered = false;
    if (readSignedCache(dataDir, all, cacheError, tampered)) {
        return finish(all, dataDir, "cache", {"sem conexão com a API (" + apiError + "), usando o cache assinado"});
    }
    error = "API: " + apiError + " | cache: " + cacheError;
    return std::nullopt;
}

} // namespace cw
