/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/PaginationRequest.hpp"
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/parsers/demo/DemoCatalogGetter.hpp"
#include "aniparse/parsers/demo/DemoMangaGetter.hpp"
#include "aniparse/parsers/demo/DemoData.hpp"

#include <algorithm>
#include <charconv>
#include <string>
#include <variant>
#include <vector>

namespace aniparse::parsers::demo {
namespace {

std::unique_ptr<MangaGetter> getter_for(const DemoTitle& t) {
	return std::make_unique<DemoMangaGetter>(t.id, demo_preview(t));
}

/// Every distinct tag across the catalog, in first-seen order — the demo's tag
/// vocabulary, used both for the tag filter's options and for suggestions.
std::vector<std::string> all_tags() {
	std::vector<std::string> tags;
	for (const auto& t : catalog()) {
		for (const auto& tag : t.tags) {
			if (std::find(tags.begin(), tags.end(), tag) == tags.end()) {
				tags.push_back(tag);
			}
		}
	}
	return tags;
}

bool has_tag(const DemoTitle& t, const std::string& tag) {
	return std::find(t.tags.begin(), t.tags.end(), tag) != t.tags.end();
}

bool has_character(const DemoTitle& t, const std::string& name) {
	return std::find(t.characters.begin(), t.characters.end(), name) != t.characters.end();
}

/// Every distinct character across the catalog — the corpus suggest() completes
/// for the open-vocabulary character axis (which is NOT enumerated in the support
/// table, so it is discovered only through suggestions).
std::vector<std::string> all_characters() {
	std::vector<std::string> names;
	for (const auto& t : catalog()) {
		for (const auto& name : t.characters) {
			if (std::find(names.begin(), names.end(), name) == names.end()) {
				names.push_back(name);
			}
		}
	}
	return names;
}

/// Order a working set by the requested sort key (a proxy where the demo has no
/// real metric for it). No sort requested = catalog order.
void sort_titles(std::vector<const DemoTitle*>& items, const std::optional<SortOrder>& sort) {
	if (!sort) {
		return;
	}
	const bool asc = sort->ascending;
	auto by = [&](auto proj) {
		std::stable_sort(items.begin(), items.end(),
		    [&](const DemoTitle* a, const DemoTitle* b) {
			    return asc ? proj(*a) < proj(*b) : proj(*b) < proj(*a);
		    });
	};
	if (sort->key == sort_keys::rating || sort->key == sort_keys::popularity) {
		by([](const DemoTitle& t) { return t.rating; });
	} else if (sort->key == sort_keys::release_time) {
		by([](const DemoTitle& t) { return t.year; });
	} else if (sort->key == sort_keys::title) {
		by([](const DemoTitle& t) { return t.title; });
	}
}

/// Sort + page a working set into ready getters. Pagination is uniform with
/// Local data supports direct offsets and explicit continuation.
PageResults<CatalogEntry> page_of(
    std::vector<const DemoTitle*> items, const GetFilters& filters) {
    const auto validated_offset = offset_from(filters).value();
	sort_titles(items, filters.sort);
	PageResults<CatalogEntry> out;
	for (pageoff i = validated_offset; i < static_cast<pageoff>(items.size()); ++i) {
		if (out.results.size() >= filters.limit) {
			break;
		}
		out.results.push_back(getter_for(*items[static_cast<std::size_t>(i)]));
	}
	out.total_count = items.size();
    finish_offset(out, validated_offset, out.results.size(), static_cast<std::size_t>(validated_offset) + out.results.size() < items.size());
	return out;
}

/// Case-sensitive substring — enough for the demo's Cyrillic catalog.
bool contains(std::string_view haystack, std::string_view needle) {
	return needle.empty() || haystack.find(needle) != std::string_view::npos;
}

} // namespace

RequestTask<SearchCapabilities> DemoCatalogGetter::load_search_capabilities_for(
    RequestContext /*context*/) const {
	const SortDescriptor both{ .ascending = true, .descending = true };
	SupportedSorts sorts;
	sorts.emplace(std::string(sort_keys::popularity), both);
	sorts.emplace(std::string(sort_keys::rating), both);
	sorts.emplace(std::string(sort_keys::release_time), both);
	sorts.emplace(std::string(sort_keys::title), both);

	SupportedSearchFilters filters;
	// Title free-text.
	filters.emplace(std::string(search_keys::title), SearchFilterInfo{.name = "Название", .capabilities = TextCapabilities{}});
	// Tags as an ENUMERATED selection, exclusion supported by the axis: a
	// tag can be required or forbidden. Each key equals a Tag::ref, so a tag tapped
	// on a card round-trips straight back into a query.
	SelectionCapabilities tags{.supports_exclusion = true};
	for (const auto& tag : all_tags()) {
		tags.options.emplace(tag, SelectionOption{ .name = tag });
	}
	filters.emplace(std::string(search_keys::tag), SearchFilterInfo{.capabilities = std::move(tags)});
	// Publication status — an enumerated selection, no exclusion.
	SelectionCapabilities status;
	status.options.emplace(std::string(aired_status_ongoing),  SelectionOption{ .name = "Онгоинг",  .supports_exclusion = false });
	status.options.emplace(std::string(aired_status_released), SelectionOption{ .name = "Завершён", .supports_exclusion = false });
	filters.emplace(std::string(search_keys::status), SearchFilterInfo{.capabilities = std::move(status)});
	// An OPEN-VOCABULARY selection: explicitly open, with no enumerated tokens
	// here — a consumer discovers them through suggest() with this kind, and the
	// chosen token round-trips back into the query. @see suggest
	filters.emplace(std::string(search_keys::character), SearchFilterInfo{.capabilities = SelectionCapabilities{.open_vocabulary = true}});
	// Two ranges, one CLOSED and one OPEN: chapter count is bounded [1, 30] (the
	// interval declares its own limits), while year is unbounded (an empty interval —
	// any value accepted).
	filters.emplace(std::string(search_keys::pages),
	                SearchFilterInfo{.capabilities = IntIntervalCapabilities{ .min = 1, .max = 30 }});
	filters.emplace(std::string(search_keys::year), SearchFilterInfo{.capabilities = IntIntervalCapabilities{}});

	co_return SearchCapabilities{
	    .supported_filters          = std::move(filters),
	    .supported_sorts            = std::move(sorts),
	    .capabilities            = capabilities_flags::supports_suggestions
	                                | capabilities_flags::supports_pagination_uniqueness,
	    .supported_suggestion_kinds = { std::string(search_keys::title),
	                                    std::string(search_keys::tag),
	                                    std::string(search_keys::character) },
	};
}

CatalogLatestCapabilities DemoCatalogGetter::latest_capabilities_for() const noexcept {
	CatalogLatestCapabilities out;
	const SortDescriptor both{ .ascending = true, .descending = true };
	out.supported_sorts.emplace(std::string(sort_keys::popularity), both);
	out.supported_sorts.emplace(std::string(sort_keys::rating), both);
	out.supported_sorts.emplace(std::string(sort_keys::release_time), both);
	out.supported_sorts.emplace(std::string(sort_keys::title), both);
	out.capabilities = capabilities_flags::supports_pagination_uniqueness;
	return out;
}

RequestTask<PageResults<CatalogEntry>> DemoCatalogGetter::latest_items(
    RequestContext /*context*/, GetFilters filters) const {
	std::vector<const DemoTitle*> items;
	for (const auto& t : catalog()) {
		items.push_back(&t);
	}
	co_return page_of(std::move(items), filters);
}

RequestTask<PageResults<CatalogEntry>> DemoCatalogGetter::search_items(
    RequestContext /*context*/, SearchRequestQuery query, GetFilters filters) const {
	// Pull the structured filters we understand out of the query.
	std::string title_needle = query.query;
	if (auto it = query.filters.find(std::string(search_keys::title)); it != query.filters.end()) {
		if (const auto* tq = std::get_if<TextQuery>(&it->second); tq && !tq->text.empty()) {
			title_needle = tq->text;
		}
	}
	auto selection = [&](std::string_view key) -> const SelectionValue* {
		auto it = query.filters.find(std::string(key));
		return it != query.filters.end() ? std::get_if<SelectionValue>(&it->second) : nullptr;
	};
	auto interval = [&](std::string_view key) -> const IntInterval* {
		auto it = query.filters.find(std::string(key));
		return it != query.filters.end() ? std::get_if<IntInterval>(&it->second) : nullptr;
	};
	const SelectionValue* tag_sel       = selection(search_keys::tag);
	const SelectionValue* status_sel    = selection(search_keys::status);
	const SelectionValue* character_sel = selection(search_keys::character);
	const IntInterval*   year          = interval(search_keys::year);
	const IntInterval*   pages         = interval(search_keys::pages);

	auto in_range = [](const IntInterval* iv, long value) {
		return !iv || ((!iv->from || value >= *iv->from) && (!iv->to || value <= *iv->to));
	};

	std::vector<const DemoTitle*> items;
	for (const auto& t : catalog()) {
		if (!contains(t.title, title_needle)) {
			continue;
		}
		// Tags: options come in two flavours — required (exclusive == false) and
		// forbidden (exclusive == true). A title must carry at least one required tag
		// (when any are named) and none of the forbidden ones.
		if (tag_sel && !tag_sel->empty()) {
            const bool forbidden = std::any_of(tag_sel->excluded.begin(), tag_sel->excluded.end(),
                [&](const auto& token) { return has_tag(t, token); });
            const bool included = tag_sel->included.empty() || std::any_of(
                tag_sel->included.begin(), tag_sel->included.end(),
                [&](const auto& token) { return has_tag(t, token); });
            if (forbidden || !included) continue;
        }
		// Characters: an open-vocabulary include — any selected character matches.
		if (character_sel && !character_sel->empty()) {
			bool any = false;
			for (const auto& token : character_sel->included) {
				if (has_character(t, token)) { any = true; break; }
			}
			if (!any) {
				continue;
			}
		}
		if (status_sel && !status_sel->empty()) {
			const std::string want(t.ongoing ? aired_status_ongoing : aired_status_released);
			if (std::find(status_sel->included.begin(), status_sel->included.end(), want) == status_sel->included.end()) {
				continue;
			}
		}
		if (!in_range(year, t.year) ||
		    !in_range(pages, static_cast<long>(t.chapters.size()))) {
			continue;
		}
		items.push_back(&t);
	}
	co_return page_of(std::move(items), filters);
}

RequestTask<std::vector<SearchSuggestion>> DemoCatalogGetter::suggest_items(
    RequestContext /*context*/, std::string partial,
    std::optional<std::string> kind) const {
	const bool want_titles     = !kind || *kind == search_keys::title;
	const bool want_tags       = !kind || *kind == search_keys::tag;
	const bool want_characters = !kind || *kind == search_keys::character;
	std::vector<SearchSuggestion> out;

	if (want_titles) {
		for (const auto& t : catalog()) {
			if (contains(t.title, partial)) {
				out.push_back(SearchSuggestion{
				    .value    = t.title,
				    .label    = t.title,
				    .category = std::string(search_keys::title),
				});
			}
		}
	}
	if (want_tags) {
		for (const auto& tag : all_tags()) {
			if (contains(tag, partial)) {
				out.push_back(SearchSuggestion{
				    .value    = tag,
				    .label    = tag,
				    .category = std::string(search_keys::tag),
				});
			}
		}
	}
	// The open-vocabulary axis: its options exist only here, not in load_search_capabilities.
	if (want_characters) {
		for (const auto& name : all_characters()) {
			if (contains(name, partial)) {
				out.push_back(SearchSuggestion{
				    .value    = name,
				    .label    = name,
				    .category = std::string(search_keys::character),
				});
			}
		}
	}
	co_return out;
}

RequestTask<CatalogEntry> DemoCatalogGetter::restore_entry(
    SerializedGetterData data, MediaKind /*kind*/) const {
	int id = 0;
	const auto* first = data.url.data();
	const auto* last  = first + data.url.size();
	auto [ptr, ec] = std::from_chars(first, last, id);
	if (ec != std::errc{} || ptr != last || !find_by_id(id)) {
		co_return make_request_error(RequestErrorCode::InvalidArguments,
		                              "not a demo identity: " + data.url);
	}
	co_return std::make_unique<DemoMangaGetter>(id);
}

} // namespace aniparse::parsers::demo
