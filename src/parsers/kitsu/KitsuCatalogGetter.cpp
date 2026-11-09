/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/parsers/kitsu/KitsuCatalogGetter.hpp"
#include "aniparse/parsers/kitsu/KitsuMangaGetter.hpp"
#include "aniparse/parsers/kitsu/KitsuAnimeGetter.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuApi.hpp"
#include "aniparse/runtime/DecodeResponse.hpp"
#include "aniparse/utility/Coroutines.hpp"
#include "aniparse/utility/Format.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <optional>

namespace aniparse::parsers {

namespace {
	/// Kitsu caps page[limit] at 20.
	constexpr pageoff max_page_limit = 20;

	/// Map an aniparse sort order to a Kitsu `sort` value (a `-` prefix means
	/// descending); nullopt if the key is unsupported.
	std::optional<std::string> kitsu_sort(const SortOrder& sort) {
		std::string_view field;
		if (sort.key == sort_keys::popularity)        field = "userCount";
		else if (sort.key == sort_keys::rating)       field = "averageRating";
		else if (sort.key == sort_keys::release_time) field = "startDate";
		else return std::nullopt;
		return sort.ascending ? std::string(field) : "-" + std::string(field);
	}

	/// The media sorts this getter maps onto Kitsu `sort` fields, both directions.
	SupportedSorts supported_media_sorts() {
		const SortDescriptor both{ .ascending = true, .descending = true };
		SupportedSorts sorts;
		sorts.emplace(std::string(sort_keys::popularity),   both);
		sorts.emplace(std::string(sort_keys::rating),       both);
		sorts.emplace(std::string(sort_keys::release_time), both);
		return sorts;
	}

	/// Parse a {"data":[manga,...]} collection into a page of media getters, each
	/// carrying its short-card preview so preview_info needs no extra fetch.
    Result<PageResults<CatalogEntry>> build_media_page(
        const boost::json::value& envelope, const GetFilters& filters, MediaKind kind) {
	    PageResults<CatalogEntry> results;
	    auto decoded = decode_response<kitsu::dto::Page>(envelope, "Invalid Kitsu collection");
	    if (!decoded)
		    return unexpected(std::move(decoded.error()));
	    for (const auto& resource : decoded->data) {
		    if (results.results.size() >= filters.limit)
			    break;
		    std::string ref = resource.id;
		    if (ref.empty())
			    return make_request_error(RequestErrorCode::UnexpectedResponse, "Missing Kitsu ID");
		    if (kind == MediaKind::Anime)
			    results.append(filters.from, std::make_unique<KitsuAnimeGetter>(std::move(ref), kitsu::anime_to_preview(resource)));
		    else
			    results.append(filters.from, std::make_unique<KitsuMangaGetter>(std::move(ref), kitsu::media_to_preview(resource)));
	    }
	    results.total_count = decoded->meta ? decoded->meta->count.value_or(0) : 0;
	    return results;
    }

    /// The tokens selected on an identity axis, comma-joined for a Kitsu filter[...]
    /// (its filters take a comma list, so a whole selection resolves in ONE request —
    /// which is what the identity keys promise). Empty when the caller did not use the
    /// key. Nullopt when a token is not a positive integer: every vocabulary Kitsu maps
    /// is numeric, and a token that is not one is a caller bug worth reporting, never a
    /// token to quietly drop (a dropped lookup returns a plausible wrong page).
    std::optional<std::string> selected_ids(const SearchFilters& filters, std::string_view key) {
		auto entry = filters.find(key);
		if (entry == filters.end()) {
			return std::string{};
		}
		const SelectionValue* selection = std::get_if<SelectionValue>(&entry->second);
		if (!selection) {
			return std::string{};
		}
		std::string joined;
		for (const auto& token : selection->included) {
			const bool numeric = !token.empty() && std::all_of(token.begin(), token.end(),
			    [](unsigned char c) { return std::isdigit(c) != 0; });
			if (!numeric) {
				return std::nullopt;
			}
			if (!joined.empty()) {
				joined += ',';
			}
			joined += token;
		}
		return joined;
	}

	/// Kitsu's spelling of a foreign vocabulary in /mappings (its externalSite), for
	/// the identity keys this source accepts. Empty for a key that is not one.
	std::string_view external_site(std::string_view key, MediaKind kind) {
		if (key == search_keys::mal_id)     return kind == MediaKind::Anime ? "myanimelist/anime" : "myanimelist/manga";
		if (key == search_keys::anilist_id) return kind == MediaKind::Anime ? "anilist/anime" : "anilist/manga";
		return {};
	}

	/// Parse a /mappings?include=item envelope into a page of getters. The mappings in
	/// "data" carry no metadata — the media they point at ride in "included".
    Result<PageResults<CatalogEntry>> build_mapped_page(
        const boost::json::value& envelope, const GetFilters& filters, MediaKind kind) {
	    PageResults<CatalogEntry> results;
	    auto decoded = decode_response<kitsu::dto::MappedPage>(envelope, "Invalid Kitsu mapping collection");
	    if (!decoded)
		    return unexpected(std::move(decoded.error()));
	    if (!decoded->included)
		    return results;
	    for (const auto& resource : *decoded->included) {
		    if (resource.type != (kind == MediaKind::Anime ? "anime" : "manga"))
			    continue;
		    if (results.results.size() >= filters.limit)
			    break;
		    std::string ref = resource.id;
		    if (ref.empty())
			    return make_request_error(RequestErrorCode::UnexpectedResponse, "Missing Kitsu ID");
		    if (kind == MediaKind::Anime)
			    results.append(filters.from, std::make_unique<KitsuAnimeGetter>(std::move(ref), kitsu::anime_to_preview(resource)));
		    else
			    results.append(filters.from, std::make_unique<KitsuMangaGetter>(std::move(ref), kitsu::media_to_preview(resource)));
	    }
	    results.total_count = results.results.size();
	    return results;
    }

    /// A media collection request with offset paging + sort applied.
    GetRequest list_request(const RequestContext& context, const GetFilters& filters,
	                        std::string_view default_sort, MediaKind kind) {
		GetRequest request = { .url = fmt::format("{}/{}", context.base_url(), kind == MediaKind::Anime ? "anime" : "manga") };
		const pageoff limit = clamp_limit(filters, max_page_limit, max_page_limit);
		request.url_params.add("page[limit]",  std::to_string(limit));
		request.url_params.add("page[offset]", std::to_string(filters.from));
		std::string sort{ default_sort };
		if (filters.sort) {
			if (std::optional<std::string> mapped = kitsu_sort(*filters.sort)) {
				sort = std::move(*mapped);
			}
		}
		request.url_params.add("sort", sort);
		return request;
	}
} // namespace

RequestTask<SearchCapabilities> KitsuCatalogGetter::load_search_capabilities_for(RequestContext) const {
	// Sorts are static. Categories are a large taxonomy (thousands of paged
	// entries); enumerating them as filter options is deferred — a real impl
	// would page + cache them (a source with an enumerable catalog would cache it).
	SupportedSearchFilters filters;
	// kitsu_id is the mandatory own-vocabulary lookup: Kitsu ids are what this source
	// hands out in other sources' ExternalIds, and a consumer holding one and no getter
	// has no other way back in. mal_id/anilist_id are the bonus — Kitsu maps both, so a
	// MAL id picked up anywhere else opens the item here (@see /mappings).
	// Open vocabularies: any token is a candidate id, resolved in one request.
	filters.emplace(std::string(search_keys::kitsu_id),   SearchFilterInfo{.capabilities = SelectionCapabilities{.open_vocabulary = true}});
	filters.emplace(std::string(search_keys::mal_id),     SearchFilterInfo{.capabilities = SelectionCapabilities{.open_vocabulary = true}});
	filters.emplace(std::string(search_keys::anilist_id), SearchFilterInfo{.capabilities = SelectionCapabilities{.open_vocabulary = true}});

	co_return SearchCapabilities{
	    .supported_filters = std::move(filters),
	    .supported_sorts   = supported_media_sorts(),
	};
}

CatalogLatestCapabilities KitsuCatalogGetter::latest_capabilities_for() const noexcept {
	return CatalogLatestCapabilities{};
}

RequestTask<PageResults<CatalogEntry>> KitsuCatalogGetter::search_items(
    RequestContext context, SearchRequestQuery query, GetFilters filters) const {
    if (filters.from < 0) co_return make_request_error(RequestErrorCode::InvalidArguments, "Negative media offset");
    const auto kind = info().kinds.has(catalog_kinds::anime) ? MediaKind::Anime : MediaKind::Manga;
	// Reject an unsupported filter/sort up front with a typed error, rather than
	// letting the API silently drop it. Kitsu's load_search_capabilities is cheap (static
	// sorts, no network), so this costs nothing extra.
	auto support = co_await load_search_capabilities(context);
	if (!support) {
		co_return unexpected(std::move(support.error()));
	}
	if (auto errors = validate_query(*support, query, filters); !errors.empty()) {
		co_return make_request_error(RequestErrorCode::InvalidArguments,
		                              describe_search_query_errors(errors));
	}

	// An identity key is a lookup, not a filter: the token names the item outright, so
	// it decides the request rather than narrowing one. Kitsu's own ids address the selected collection
	// directly; a foreign vocabulary goes through /mappings, which resolves the whole
	// selection in one call and sideloads the media it points at.
	for (const std::string_view key : { search_keys::kitsu_id, search_keys::mal_id, search_keys::anilist_id }) {
		std::optional<std::string> ids = selected_ids(query.filters, key);
		if (!ids) {
			co_return make_request_error(RequestErrorCode::InvalidArguments,
			                              fmt::format("{} accepts numeric ids only", key));
		}
		if (ids->empty()) {
			continue;
		}

		const std::string_view site = external_site(key, kind);
		if (site.empty()) { // kitsu_id — our own vocabulary
			GetRequest own = { .url = fmt::format("{}/{}", context.base_url(), kind == MediaKind::Anime ? "anime" : "manga") };
			own.url_params.add("filter[id]", *ids);
            own.url_params.add("page[offset]", std::to_string(filters.from));
			own.url_params.add("page[limit]", std::to_string(clamp_limit(filters, max_page_limit, max_page_limit)));
			auto looked_up = co_await context.request_json(own);
			if (!looked_up) {
				co_return unexpected(std::move(looked_up.error()));
			}
			co_return build_media_page(*looked_up, filters, kind);
		}

		GetRequest mapped = { .url = fmt::format("{}/mappings", context.base_url()) };
		mapped.url_params.add("filter[externalSite]", std::string(site));
		mapped.url_params.add("filter[externalId]", *ids);
		mapped.url_params.add("include", "item");
        mapped.url_params.add("page[offset]", std::to_string(filters.from));
		mapped.url_params.add("page[limit]", std::to_string(clamp_limit(filters, max_page_limit, max_page_limit)));
		auto looked_up = co_await context.request_json(mapped);
		if (!looked_up) {
			co_return unexpected(std::move(looked_up.error()));
		}
		co_return build_mapped_page(*looked_up, filters, kind);
	}

	GetRequest request = list_request(context, filters, "-userCount", kind);
	if (!query.query.empty()) {
		request.url_params.add("filter[text]", query.query);
	}

	auto json_result = co_await context.request_json(request);
	if (!json_result) {
		co_return unexpected(std::move(json_result.error()));
	}
	co_return build_media_page(*json_result, filters, kind);
}

RequestTask<PageResults<CatalogEntry>> KitsuCatalogGetter::latest_items(
    RequestContext context, GetFilters filters) const {
    if (filters.from < 0) co_return make_request_error(RequestErrorCode::InvalidArguments, "Negative media offset");
    const auto kind = info().kinds.has(catalog_kinds::anime) ? MediaKind::Anime : MediaKind::Manga;
	if (auto errors = validate_latest_filters(filters); !errors.empty()) {
		co_return make_request_error(RequestErrorCode::InvalidArguments,
		                              describe_search_query_errors(errors));
	}

	GetRequest request = list_request(context, filters, "-startDate", kind);

	auto json_result = co_await context.request_json(request);
	if (!json_result) {
		co_return unexpected(std::move(json_result.error()));
	}
	co_return build_media_page(*json_result, filters, kind);
}

RequestTask<CatalogEntry> KitsuCatalogGetter::parse_entry_url(
    RequestContext, ParsedUrl url) const {
	// The ref (slug or numeric id) is the last path segment; info() resolves it.
	std::optional<std::string> ref = kitsu::extract_ref(url.path());
	if (!ref) {
		co_return make_request_error(RequestErrorCode::InvalidArguments,
		                              "URL carries no Kitsu media ref");
	}
	if (url.path().starts_with("/anime/")) co_return std::make_unique<KitsuAnimeGetter>(std::move(*ref));
    co_return std::make_unique<KitsuMangaGetter>(std::move(*ref));
}

RequestTask<CatalogEntry> KitsuCatalogGetter::restore_entry(
    SerializedGetterData data, MediaKind kind) const {
    if (data.params.contains("format_version"))
        co_return make_request_error(RequestErrorCode::InvalidArguments, "Unsupported Kitsu identity version");
    // The explicit media kind also allows cross-catalog related handles to reopen.
	if (data.url.empty()) {
		co_return make_request_error(RequestErrorCode::InvalidArguments,
		                              "serialized Kitsu getter carries no ref");
	}
	if (kind == MediaKind::Anime) co_return std::make_unique<KitsuAnimeGetter>(std::move(data.url));
	co_return std::make_unique<KitsuMangaGetter>(std::move(data.url));
}

} // namespace aniparse::parsers
