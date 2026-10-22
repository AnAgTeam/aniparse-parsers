/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/source/Parser.hpp"

namespace aniparse::parsers::demo {

/**
 * @brief A built-in demo manga source with a small catalog of original,
 * fictional titles and their artwork embedded in the library.
 *
 * It exists so the public build is a complete, usable product on its own —
 * a working library, source browsing and a reader without any external source —
 * and so the reading path can be exercised offline in tests and screenshots. It
 * fetches nothing: its getters answer from the static catalog, and its images
 * are served from embedded bytes by the demo asset client. @see DemoData,
 * @see DemoAssetClient
 */
class DemoParser : public Parser {
public:
	ParserInfo info() const override;
	std::string identifier() const override;
	void emplace_domains(EmplaceDomainsContext& context) const override;
	/**
	 * @copydoc aniparse::Parser::suggest_getter
	 */
	GetterSuggestionResult suggest_getter(const ParsedUrl& url) const override;
	/**
	 * @copydoc Parser::scopes
	 */
	std::vector<CatalogInfo> scope_descriptors() const override;
protected:
	/**
	 * @copydoc Parser::make_catalog_getter
	 */
	std::unique_ptr<CatalogRootGetter> make_catalog_getter(CatalogInfo scope) const override;
};

} // namespace aniparse::parsers::demo
