/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/parsers/anilist/AniListParser.hpp"
#include "aniparse/parsers/anilist/AniListCatalogGetter.hpp"
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"
#include "aniparse/parsers/detail/ParserArtwork.hpp"

namespace aniparse::parsers {

ParserInfo AniListParser::info() const {
	return {
	    .name             = "AniList",
	    .primary_language = "en",
	};
}

std::string AniListParser::identifier() const {
	return "AniList";
}

std::optional<std::string> AniListParser::suggest_catalog(const ParsedUrl& url) const {
    return (url.path().starts_with("/manga/") || url.path().starts_with("/anime/"))
        && anilist::extract_media_id(url.path()) ? std::optional<std::string>{"main"} : std::nullopt;
}

std::vector<CatalogInfo> AniListParser::catalog_descriptors() const {
	return { CatalogInfo{
	    .id = "main",
	    .name = info().name,
	    .kinds = catalog_kinds::manga | catalog_kinds::anime,
	    .capabilities = {
	        .reading = false,
	        .watching = false,
	        .flags = {},
	    },
	    .icon = detail::parser_artwork("anilist/assets/icon.png"),
	} };
}

void AniListParser::emplace_domains(EmplaceDomainsSink& sink) const {
	sink.add_domain("anilist.co");
}


namespace {
class AniListProfile final : public ParserProfile {
public:
    AniListProfile(ProfileInfo info)
        : ParserProfile(std::move(info)) {}
    void configure(ParserConfig& config) const override;
    std::span<const std::string_view> mirrors() const override;
    std::string canonical_base_url() const override { return "https://anilist.co"; }
};
} // namespace

void AniListProfile::configure(ParserConfig& config) const {
	config.headers.set("Content-Type", "application/json");
	config.headers.set("Accept", "application/json");
}

std::span<const std::string_view> AniListProfile::mirrors() const {
	// RequestContext::base_url resolves these seeds against profile overrides.
	return anilist::api_hosts();
}

std::unique_ptr<CatalogRootGetter> AniListParser::make_catalog_getter_impl(CatalogInfo catalog) const {
	return std::make_unique<AniListCatalogGetter>(std::move(catalog));
}

std::unique_ptr<ParserProfile> AniListParser::make_profile_impl(ProfileInfo info) const {
    return std::make_unique<AniListProfile>(std::move(info));
}

} // namespace aniparse::parsers
