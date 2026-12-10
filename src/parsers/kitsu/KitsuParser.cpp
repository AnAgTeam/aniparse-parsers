#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"

namespace aniparse::parsers {
std::optional<std::string> KitsuParser::suggest_catalog(const ParsedUrl& url) const {
    if (!kitsu::extract_ref(url.path())) return std::nullopt;
    if (url.path().starts_with("/manga/")) return "main";
    if (url.path().starts_with("/anime/")) return "anime";
    return std::nullopt;
}

void kitsu::KitsuProfile::configure(ParserConfig& config) const {
    config.headers.set("Accept", std::string(kitsu::media_type));
    config.headers.set("Content-Type", std::string(kitsu::media_type));
}
} // namespace aniparse::parsers
