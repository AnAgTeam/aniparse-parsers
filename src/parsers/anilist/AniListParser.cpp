/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/content/Catalog.hpp"
#include "aniparse/parsers/anilist/AniListParser.hpp"
#include "aniparse/parsers/anilist/AniListCatalogGetter.hpp"
#include "aniparse/parsers/anilist/detail/AniListApi.hpp"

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

GetterSuggestionResult AniListParser::suggest_getter(const ParsedUrl& url) const {
	// AniList serves both /anime/ and /manga/ under one host; this parser handles
	// the manga catalog, so only manga URLs are ours.
	return url.path().find("/manga/") != std::string_view::npos
	           ? GetterSuggestionResult{ .type = GetterSuggestionType::Manga, .scope_id = "main" }
	           : GetterSuggestionResult{ .type = GetterSuggestionType::Unknown };
}

std::vector<CatalogScope> AniListParser::scope_descriptors() const {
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

void AniListParser::emplace_domains(EmplaceDomainsContext& context) const {
	context.add_domain("anilist.co");
}


namespace {
class AniListProfile final : public ParserProfile {
public:
    AniListProfile(std::string parser_id, ProfileInfo info)
        : ParserProfile(std::move(parser_id), std::move(info)) {}
    void configure(ParserConfig& config) const override;
    std::span<const std::string_view> mirrors() const override;
};
} // namespace

void AniListProfile::configure(ParserConfig& config) const {
	// The GraphQL headers are constant; baking them into the config means every
	// request through the readied context carries them without per-call repeat.
	for (const auto& [name, value] : anilist::api_headers()) {
		config.headers.set(name, value);
	}
}

std::span<const std::string_view> AniListProfile::mirrors() const {
	// The GraphQL host, consumed by the getters via get_api_base() ->
	// RequestorContext::base_url, so a live catalog override can refresh it.
	return anilist::api_hosts();
}

std::unique_ptr<CatalogRootGetter> AniListParser::make_catalog_getter(CatalogScope scope) const {
	return std::make_unique<AniListCatalogGetter>(std::move(scope));
}

std::unique_ptr<ParserProfile> AniListParser::make_profile(ProfileInfo info) const {
    return std::make_unique<AniListProfile>(identifier(), std::move(info));
}

} // namespace aniparse::parsers
