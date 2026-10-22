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
 * @brief AniList (anilist.co) — a public GraphQL metadata source.
 *
 * A showcase parser: search and info map cleanly onto the manga model,
 * driven by AniList's open GraphQL API (no auth for reads). AniList does not
 * host chapter content, so the reading path (chapters / pages) stays
 * unimplemented — this is a metadata parser by design.
 */
class AniListParser : public Parser {
public:

	ParserInfo info() const override;
	std::string identifier() const override;
	/**
	 * @copydoc aniparse::Parser::suggest_catalog
	 */
	std::optional<std::string> suggest_catalog(const ParsedUrl& url) const override;
	void emplace_domains(EmplaceDomainsSink& sink) const override;

	/**
	 * @copydoc Parser::catalogs
	 */
	std::vector<CatalogInfo> catalog_descriptors() const override;
protected:
    /**
     * @copydoc Parser::make_profile_impl
     */
    std::unique_ptr<ParserProfile> make_profile_impl(ProfileInfo info) const override;

	/**
	 * @copydoc Parser::make_catalog_getter_impl
	 */
	std::unique_ptr<CatalogRootGetter> make_catalog_getter_impl(CatalogInfo catalog) const override;
};

} // namespace aniparse::parsers
