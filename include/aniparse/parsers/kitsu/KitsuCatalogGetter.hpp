/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/content/Catalog.hpp"
#include "aniparse/manga/Manga.hpp"

namespace aniparse::parsers {

/**
 * @brief Root manga getter for Kitsu: search, latest, and URL routing over the
 * JSON:API /manga collection. Stateless — one instance serves every request.
 */
class KitsuCatalogGetter : public CatalogRootGetter {
public:
	using CatalogRootGetter::CatalogRootGetter;
protected:

	/**
	 * @copydoc aniparse::CatalogRootGetter::search_support_for
	 */
	NetworkRequestTask<SearchCompatibilities> search_support_for(RequestorContext context) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::latest_support_for
	 */
	CatalogLatestSupport latest_support_for() const noexcept override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::search_items
	 */
	NetworkRequestTask<PageResults<CatalogEntry>> search_items(
	    RequestorContext context,
	    SearchRequestQuery query,
	    GetFilters filters) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::latest_items
	 */
	NetworkRequestTask<PageResults<CatalogEntry>> latest_items(
	    RequestorContext context,
	    GetFilters filters) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::parse_entry_url
	 */
	NetworkRequestTask<CatalogEntry> parse_entry_url(
	    RequestorContext context,
	    ParsedUrl url) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::restore_entry
	 */
	NetworkRequestTask<CatalogEntry> restore_entry(
	    SerializedGetterData data, MediaKind kind) const override;
};

} // namespace aniparse::parsers
