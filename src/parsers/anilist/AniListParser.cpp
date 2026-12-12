/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/parsers/anilist/AniListParser.hpp"
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"

namespace aniparse::parsers {

std::optional<std::string> AniListParser::suggest_catalog(const ParsedUrl& url) const {
    return (url.path().starts_with("/manga/") || url.path().starts_with("/anime/"))
        && anilist::extract_media_id(url.path()) ? std::optional<std::string>{"main"} : std::nullopt;
}

void anilist::AniListProfile::configure(ParserConfig& config) const {
	config.headers.set("Content-Type", "application/json");
	config.headers.set("Accept", "application/json");
}

std::span<const std::string_view> anilist::api_hosts() {
    return AniListProfile::declaration.mirrors;
}

} // namespace aniparse::parsers
