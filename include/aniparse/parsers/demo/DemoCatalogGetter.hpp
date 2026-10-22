/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/manga/MangaGetter.hpp"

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
	 * @copydoc aniparse::CatalogRootGetter::load_search_capabilities_for
	 */
	RequestTask<SearchCapabilities> load_search_capabilities_for(RequestContext context) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::latest_items
	 */
	RequestTask<PageResults<CatalogEntry>> latest_items(
	    RequestContext context,
	    GetFilters filters) const override;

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
	 * @copydoc aniparse::CatalogRootGetter::suggest_items
	 */
	RequestTask<std::vector<SearchSuggestion>> suggest_items(
	    RequestContext context,
	    std::string partial,
	    std::optional<std::string> kind) const override;

	/**
	 * @copydoc aniparse::CatalogRootGetter::restore_entry
	 */
	RequestTask<CatalogEntry> restore_entry(
	    SerializedGetterData data, MediaKind kind) const override;
};

} // namespace aniparse::parsers::demo
