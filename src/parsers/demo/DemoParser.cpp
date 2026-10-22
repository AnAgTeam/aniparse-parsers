/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/content/Catalog.hpp"
#include "aniparse/parsers/demo/DemoParser.hpp"
#include "aniparse/parsers/demo/DemoCatalogGetter.hpp"

namespace aniparse::parsers::demo {

ParserInfo DemoParser::info() const {
	return {
	    .name             = "Асагао (демо)",
	    .primary_language = "ru",
	};
}

std::string DemoParser::identifier() const {
	return "Demo";
}

std::vector<CatalogScope> DemoParser::scope_descriptors() const {
	return { CatalogScope{
	    .id = "main",
	    .name = info().name,
	    .kinds = catalog_kinds::manga,
	    .capabilities = {
	        .reading = true,
	        .watching = false,
	        .flags = compatibilities_flags::supports_suggestions,
	    },
	} };
}

void DemoParser::emplace_domains(EmplaceDomainsContext& context) const {
	context.add_domain("asagao.demo");
}

GetterSuggestionResult DemoParser::suggest_getter(const ParsedUrl& /*url*/) const {
	// Every URL under the demo domain addresses a manga — it is the only category
	// this source has.
	return GetterSuggestionResult{ .type = GetterSuggestionType::Manga, .scope_id = "main" };
}

std::unique_ptr<CatalogRootGetter> DemoParser::make_catalog_getter(CatalogScope scope) const {
	return std::make_unique<DemoCatalogGetter>(std::move(scope));
}

} // namespace aniparse::parsers::demo
