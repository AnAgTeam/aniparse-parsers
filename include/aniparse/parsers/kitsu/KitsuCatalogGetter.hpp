/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/manga/MangaGetter.hpp"

namespace aniparse::parsers {

/**
 * @brief Kitsu catalog search, latest listings and durable media routing.
 *
 * Each Kitsu catalog selects its own anime or manga collection.
 * Instances are immutable and support concurrent requests.
 */
class KitsuCatalogGetter : public CatalogRootGetter {
public:
	using CatalogRootGetter::CatalogRootGetter;
protected:

	/**
	 * @copydoc aniparse::CatalogRootGetter::load_search_capabilities_for
	 */
	RequestTask<SearchCapabilities> load_search_capabilities_for(RequestContext context) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::latest_capabilities_for
	 */
	CatalogLatestCapabilities latest_capabilities_for() const noexcept override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::search_items
	 */
	RequestTask<PageResults<CatalogEntry>> search_items(
	    RequestContext context,
	    SearchRequestQuery query,
	    GetFilters filters) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::latest_items
	 */
	RequestTask<PageResults<CatalogEntry>> latest_items(
	    RequestContext context,
	    GetFilters filters) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::parse_entry_url
	 */
	RequestTask<CatalogEntry> parse_entry_url(
	    RequestContext context,
	    ParsedUrl url) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::restore_entry
	 */
	RequestTask<CatalogEntry> restore_entry(
	    SerializedGetterData data, MediaKind kind) const override;
};

} // namespace aniparse::parsers
