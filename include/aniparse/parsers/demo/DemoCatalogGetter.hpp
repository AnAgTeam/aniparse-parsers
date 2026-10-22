/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/content/Catalog.hpp"
#include "aniparse/manga/Manga.hpp"

namespace aniparse::parsers::demo {

/**
 * @brief The root of the demo manga library: browse, search and open by url or
 * serialized identity, all over the static catalog. @see DemoData
 */
class DemoCatalogGetter : public CatalogRootGetter {
public:
	using CatalogRootGetter::CatalogRootGetter;
protected:

	/**
	 * @copydoc aniparse::CatalogRootGetter::search_support_for
	 */
	NetworkRequestTask<SearchCompatibilities> search_support_for(RequestorContext context) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::latest_items
	 */
	NetworkRequestTask<PageResults<CatalogEntry>> latest_items(
	    RequestorContext context,
	    GetFilters filters) const override;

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
	 * @copydoc aniparse::CatalogRootGetter::suggest_items
	 */
	NetworkRequestTask<std::vector<SearchSuggestion>> suggest_items(
	    RequestorContext context,
	    std::string partial,
	    std::optional<std::string> kind) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::restore_entry
	 */
	NetworkRequestTask<CatalogEntry> restore_entry(
	    SerializedGetterData data, MediaKind kind) const override;
};

} // namespace aniparse::parsers::demo
