/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/parsers/demo/DemoParser.hpp"
#include "aniparse/parsers/demo/DemoCatalogGetter.hpp"

namespace aniparse::parsers::demo {
namespace {
class DemoProfile final : public ParserProfile {
public:
    using ParserProfile::ParserProfile;
    std::string canonical_base_url() const override { return "https://asagao.demo"; }
};
}
std::unique_ptr<ParserProfile> DemoParser::make_profile_impl(ProfileInfo info) const {
    return std::make_unique<DemoProfile>(std::move(info));
}


ParserInfo DemoParser::info() const {
	return {
	    .name             = "Асагао (демо)",
	    .primary_language = "ru",
	};
}

std::string DemoParser::identifier() const {
	return "Demo";
}

std::vector<CatalogInfo> DemoParser::catalog_descriptors() const {
	return { CatalogInfo{
	    .id = "main",
	    .name = info().name,
	    .kinds = catalog_kinds::manga,
	    .capabilities = {
	        .reading = true,
	        .watching = false,
	        .flags = capabilities_flags::supports_suggestions,
	    },
	} };
}

void DemoParser::emplace_domains(EmplaceDomainsSink& sink) const {
	sink.add_domain("asagao.demo");
}

std::optional<std::string> DemoParser::suggest_catalog(const ParsedUrl& /*url*/) const {
	// Every URL under the demo domain addresses a manga — it is the only category
	// this source has.
	return std::optional<std::string>{"main"};
}

std::unique_ptr<CatalogRootGetter> DemoParser::make_catalog_getter_impl(CatalogInfo catalog) const {
	return std::make_unique<DemoCatalogGetter>(std::move(catalog));
}

} // namespace aniparse::parsers::demo
