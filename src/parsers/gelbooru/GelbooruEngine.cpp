/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#include "aniparse/catalog/PaginationRequest.hpp"
#include "aniparse/utility/Number.hpp"
#include "aniparse/parsers/gelbooru/GelbooruEngine.hpp"
#include "aniparse/parsers/gelbooru/detail/GelbooruApi.hpp"
#include "aniparse/runtime/DecodeResponse.hpp"
#include "aniparse/utility/Format.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string>

namespace aniparse::parsers::gelbooru {

namespace {
	namespace json = aniparse::json;

	/// Gelbooru caps the /post index at 100 items per page; a modest default otherwise.
	constexpr pageoff max_page_limit = 100;
	constexpr pageoff default_limit  = 20;

	/// Map an aniparse sort onto a Gelbooru `sort:` metatag; nullopt if unsupported.
	std::optional<std::string> gelbooru_sort(const SortOrder& sort) {
		if (sort.key == sort_keys::popularity) {
			return sort.ascending ? "sort:score:asc" : "sort:score:desc";
		}
		if (sort.key == sort_keys::release_time) {
			return sort.ascending ? "sort:id:asc" : "sort:id:desc";
		}
		return std::nullopt;
	}

	SupportedSorts supported_sorts() {
		const SortDescriptor both{ .ascending = true, .descending = true };
		SupportedSorts sorts;
		sorts.emplace(std::string(sort_keys::popularity),   both);
		sorts.emplace(std::string(sort_keys::release_time), both);
		return sorts;
	}

	/// Map a Gelbooru autocomplete category string to a search-key axis.
	std::optional<std::string> category_axis(std::string_view category) {
		if (category == "artist")    return std::string(search_keys::artist);
		if (category == "character") return std::string(search_keys::character);
		if (category == "copyright") return std::string(search_keys::series);
		return std::nullopt;
	}

	/// Stamp the DAPI post-index selector params shared by search and single-post.
	void add_post_index_params(GetRequest& request) {
		request.url_params.add("page", "dapi");
		request.url_params.add("s",    "post");
		request.url_params.add("q",    "index");
		request.url_params.add("json", "1");
	}

	class GelbooruEngine final : public engines::BooruEngine {
	public:
		Headers api_headers() const override { return gelbooru::api_headers(); }

		SearchCapabilities load_search_capabilities() const override {
			// Tags are open-vocabulary free text; only the mappable sorts and
			// autocomplete are declared. Autocomplete has a single default kind (all
			// tags), so no kinds are advertised.
			return SearchCapabilities{
			    .supported_sorts = supported_sorts(),
			    .capabilities = capabilities_flags::default_flags
			                     | capabilities_flags::supports_suggestions,
			};
		}

        PagePosition listing_position(const GetFilters& filters) const override {
            return sized_page(filters, default_limit, max_page_limit).value();
        }

		GetRequest list_request(std::string_view base, std::string tags,
		                        const GetFilters& filters) const override {
			const auto position = listing_position(filters);
            const auto limit = *position.page_size;
			// Convert the public one-based page to the API's zero-based pid.
			const pageoff pid = position.number - 1;

			if (filters.sort) {
				if (std::optional<std::string> sort = gelbooru_sort(*filters.sort)) {
					if (!tags.empty()) {
						tags += ' ';
					}
					tags += *sort;
				}
			}

			GetRequest request = { .url = fmt::format("{}/index.php", base) };
			add_post_index_params(request);
			if (!tags.empty()) {
				request.url_params.add("tags", std::move(tags));
			}
			request.url_params.add("pid",   std::to_string(pid));
			request.url_params.add("limit", std::to_string(limit));
			return request;
		}

	    Result<std::vector<engines::BooruPost>> parse_posts(
	        const boost::json::value& envelope,
	        std::optional<std::string_view> media_referer) const override {
		    Result<std::vector<dto::Post>> decoded = std::vector<dto::Post>{};
		    if (envelope.is_array()) {
			    decoded = decode_response<std::vector<dto::Post>>(envelope);
		    } else {
			    auto page = decode_response<dto::Page>(envelope);
			    if (!page)
				    return unexpected(std::move(page.error()));
			    if (page->post)
				    decoded = std::move(page->post->items);
		    }
		    if (!decoded)
			    return unexpected(std::move(decoded.error()));
		    std::vector<engines::BooruPost> posts;
		    posts.reserve(decoded->size());
		    for (const auto& post : *decoded) {
			    if (post.id <= 0)
				    return make_request_error(
				        RequestErrorCode::UnexpectedResponse, "Invalid booru post identity");
			    posts.push_back({gelbooru::post_to_container_info(post, media_referer), gelbooru::post_to_item(post, media_referer)});
		    }
		    return posts;
	    }

	    GetRequest container_request(std::string_view base, ImageContainerID id) const override {
		    GetRequest request = { .url = fmt::format("{}/index.php", base) };
			add_post_index_params(request);
			request.url_params.add("id", std::to_string(id));
			return request;
	    }

	    Result<engines::BooruPost> parse_post(const boost::json::value& envelope,
	                                          std::optional<std::string_view> media_referer) const override {
		    auto posts = parse_posts(envelope, media_referer);
		    if (!posts)
			    return unexpected(std::move(posts.error()));
		    if (posts->empty())
			    return make_request_error(RequestErrorCode::NotFound, "booru post not found");
		    return std::move(posts->front());
	    }

	    GetRequest suggest_request(std::string_view base, std::string partial,
	                               std::optional<std::string> /*kind*/) const override {
		    // autocomplete2 is the one credential-free surface; a single tag_query type.
			GetRequest request = { .url = fmt::format("{}/index.php", base) };
			request.url_params.add("page", "autocomplete2");
			request.url_params.add("term", std::move(partial));
			request.url_params.add("type", "tag_query");
			request.url_params.add("limit", "10");
			return request;
	    }

	    Result<std::vector<SearchSuggestion>> parse_suggestions(
	        const boost::json::value& envelope) const override {
		    std::vector<SearchSuggestion> suggestions;
		    auto items = decode_response<std::vector<dto::Suggestion>>(envelope);
		    if (!items)
			    return unexpected(std::move(items.error()));
		    for (const auto& item : *items) {
			    SearchSuggestion suggestion;
			    suggestion.value = item.value;
			    if (suggestion.value.empty()) {
				    continue;
			    }
			    suggestion.label = item.label.value_or("");
			    if (suggestion.label.empty()) {
				    suggestion.label = suggestion.value;
			    }
			    // Gelbooru reports post_count as a string; zero is a known count.
			    if (std::string count = item.post_count.value_or(""); !count.empty()) {
				    if (auto parsed = number::parse<long>(count); parsed && *parsed >= 0) {
					    suggestion.count = *parsed;
				    }
			    }
			    suggestion.category = category_axis(item.category.value_or(""));
			    suggestions.push_back(std::move(suggestion));
		    }
		    return suggestions;
	    }

	    std::optional<ImageContainerID> post_id_from_url(const ParsedUrl& url) const override {
		    // Gelbooru addresses by query param, not path.
			return gelbooru::extract_id(url.query());
	    }
    };
} // namespace

const engines::BooruEngine& engine() {
	static const GelbooruEngine instance;
	return instance;
}

} // namespace aniparse::parsers::gelbooru
