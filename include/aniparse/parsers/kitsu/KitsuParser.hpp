/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/source/Parser.hpp"

namespace aniparse::parsers {

/**
 * @brief Kitsu (kitsu.io) — a public JSON:API metadata source.
 *
 * A showcase parser alongside AniList, exercising the library's JSON:API
 * shape (offset pagination, sideloaded relationships). Metadata only: Kitsu
 * hosts no chapter content, so the reading path stays unimplemented.
 */
class KitsuParser : public Parser {
public:

	ParserInfo info() const override;
	std::string identifier() const override;
	/**
	 * @copydoc aniparse::Parser::suggest_getter
	 */
	GetterSuggestionResult suggest_getter(const ParsedUrl& url) const override;
	void emplace_domains(EmplaceDomainsContext& context) const override;

	/**
	 * @copydoc Parser::scopes
	 */
	std::vector<CatalogInfo> scope_descriptors() const override;
protected:
    /**
     * @copydoc Parser::make_profile
     */
    std::unique_ptr<ParserProfile> make_profile(ProfileInfo info) const override;

	/**
	 * @copydoc Parser::make_catalog_getter
	 */
	std::unique_ptr<CatalogRootGetter> make_catalog_getter(CatalogInfo scope) const override;
};

} // namespace aniparse::parsers
