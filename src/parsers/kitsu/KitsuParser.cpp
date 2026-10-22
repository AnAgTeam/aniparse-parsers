/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/content/Catalog.hpp"
#include "aniparse/parsers/kitsu/KitsuParser.hpp"
#include "aniparse/parsers/kitsu/KitsuCatalogGetter.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"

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

GetterSuggestionResult KitsuParser::suggest_getter(const ParsedUrl& url) const {
	// Kitsu serves /anime/ and /manga/ under one host; this parser handles manga.
	return url.path().find("/manga/") != std::string_view::npos
	           ? GetterSuggestionResult{ .type = GetterSuggestionType::Manga, .scope_id = "main" }
	           : GetterSuggestionResult{ .type = GetterSuggestionType::Unknown };
}

std::vector<CatalogScope> KitsuParser::scope_descriptors() const {
	return { CatalogScope{
	    .id = "main",
	    .name = info().name,
	    .kinds = catalog_kinds::manga,
	    .capabilities = {
	        .reading = false,
	        .watching = false,
	        .flags = {},
	    },
	} };
}

void KitsuParser::emplace_domains(EmplaceDomainsContext& context) const {
	context.add_domain("kitsu.io");
	context.add_domain("kitsu.app");
}


namespace {
class KitsuProfile final : public ParserProfile {
public:
    KitsuProfile(std::string parser_id, ProfileInfo info)
        : ParserProfile(std::move(parser_id), std::move(info)) {}
    void configure(ParserConfig& config) const override;
    std::span<const std::string_view> mirrors() const override;
};
} // namespace

void KitsuProfile::configure(ParserConfig& config) const {
	for (const auto& [name, value] : kitsu::api_headers()) {
		config.headers.set(name, value);
	}
}

std::span<const std::string_view> KitsuProfile::mirrors() const {
	// The JSON:API host(s), consumed by the getters via get_api_base() ->
	// RequestorContext::base_url, so a live catalog override can refresh them.
	return kitsu::api_hosts();
}

std::unique_ptr<CatalogRootGetter> KitsuParser::make_catalog_getter(CatalogScope scope) const {
	return std::make_unique<KitsuCatalogGetter>(std::move(scope));
}

std::unique_ptr<ParserProfile> KitsuParser::make_profile(ProfileInfo info) const {
    return std::make_unique<KitsuProfile>(identifier(), std::move(info));
}

} // namespace aniparse::parsers
