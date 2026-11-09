/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include "aniparse/parsers/kitsu/KitsuCatalogGetter.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "aniparse/parsers/detail/ParserArtwork.hpp"

namespace aniparse::parsers {

ParserInfo KitsuParser::info() const {
	return {
	    .name             = "Kitsu",
	    .primary_language = "en",
	};
}

std::string KitsuParser::identifier() const {
	return "Kitsu";
}

std::optional<std::string> KitsuParser::suggest_catalog(const ParsedUrl& url) const {
    if (!kitsu::extract_ref(url.path())) return std::nullopt;
    if (url.path().starts_with("/manga/")) return "main";
    if (url.path().starts_with("/anime/")) return "anime";
    return std::nullopt;
}

std::vector<CatalogInfo> KitsuParser::catalog_descriptors() const {
    // Keep the existing manga catalog ID so stored source identities remain valid.
    return {
        CatalogInfo{.id = "main", .name = "Kitsu Manga", .kinds = catalog_kinds::manga,
                    .capabilities = {.reading = false, .watching = false},
                    .icon = detail::parser_artwork("kitsu/assets/icon.png")},
        CatalogInfo{.id = "anime", .name = "Kitsu Anime", .kinds = catalog_kinds::anime,
                    .capabilities = {.reading = false, .watching = false},
                    .icon = detail::parser_artwork("kitsu/assets/icon.png")},
    };
}

void KitsuParser::emplace_domains(EmplaceDomainsSink& sink) const {
	sink.add_domain("kitsu.io");
	sink.add_domain("kitsu.app");
}


namespace {
class KitsuProfile final : public ParserProfile {
public:
    KitsuProfile(ProfileInfo info)
        : ParserProfile(std::move(info)) {}
    void configure(ParserConfig& config) const override;
    std::span<const std::string_view> mirrors() const override;
    std::string canonical_base_url() const override { return "https://kitsu.app"; }
};
} // namespace

void KitsuProfile::configure(ParserConfig& config) const {
	config.headers.set("Accept", std::string(kitsu::media_type));
	config.headers.set("Content-Type", std::string(kitsu::media_type));
}

std::span<const std::string_view> KitsuProfile::mirrors() const {
	// RequestContext::base_url resolves these seeds against profile overrides.
	return kitsu::api_hosts();
}

std::unique_ptr<CatalogRootGetter> KitsuParser::make_catalog_getter_impl(CatalogInfo catalog) const {
	return std::make_unique<KitsuCatalogGetter>(std::move(catalog));
}

std::unique_ptr<ParserProfile> KitsuParser::make_profile_impl(ProfileInfo info) const {
    return std::make_unique<KitsuProfile>(std::move(info));
}

} // namespace aniparse::parsers
