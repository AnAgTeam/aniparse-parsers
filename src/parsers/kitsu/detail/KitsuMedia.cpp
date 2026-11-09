/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/kitsu/detail/KitsuMedia.hpp"
#include "aniparse/runtime/DecodeResponse.hpp"
#include "aniparse/utility/Format.hpp"
#include "aniparse/utility/UrlPath.hpp"

namespace aniparse::parsers::kitsu {
namespace {
// Kitsu's JSON:API maximum collection window.
constexpr pageoff max_page_limit = 20;
std::string_view collection(MediaKind kind) { return kind == MediaKind::Anime ? "anime" : "manga"; }
}

RequestTask<dto::Detail> load_media(RequestContext context, std::string id, MediaKind kind) {
	const bool numeric = all_digits(id);
	GetRequest request{.url = fmt::format("{}/{}", context.base_url(), collection(kind))};
    if (numeric) request.url += "/" + id;
    else request.url_params.add("filter[slug]", id);
    request.url_params.add("include", "categories,mappings");
	auto document = co_await context.request_json(request);
	if (!document)
		co_return unexpected(std::move(document.error()));
	auto response = decode_response<dto::Detail>(*document, "Invalid Kitsu media");
	if (!response)
		co_return unexpected(std::move(response.error()));
	if (!response->data.item)
		co_return make_request_error(RequestErrorCode::NotFound, "Kitsu media not found");
	if (response->data.item->id.empty())
		co_return make_request_error(RequestErrorCode::UnexpectedResponse, "Missing Kitsu ID");
	co_return std::move(*response);
}

RequestTask<PageResults<RelatedWork>> load_related(RequestContext context, std::string id,
                                                MediaKind kind, GetFilters filters) {
    if (filters.from < 0 || filters.sort)
        co_return make_request_error(RequestErrorCode::InvalidArguments, "Unsupported relation offset or sort");
    // Slugs remain accepted in durable handles, but JSON:API relationship URLs
    // require the numeric resource ID. Resolve it without mutating the getter.
    if (!all_digits(id)) {
        auto response = co_await load_media(context, id, kind);
        if (!response) co_return unexpected(std::move(response.error()));
		id = response->data.item->id;
	}
	GetRequest request{.url = fmt::format("{}/{}/{}/media-relationships", context.base_url(), collection(kind), id)};
    request.url_params.add("include", "destination");
    request.url_params.add("page[offset]", std::to_string(filters.from));
    request.url_params.add("page[limit]", std::to_string(clamp_limit(filters, max_page_limit, max_page_limit)));
    auto response = co_await context.request_json(request);
    if (!response) co_return unexpected(std::move(response.error()));
	auto decoded = decode_response<dto::Relations>(*response, "Invalid Kitsu relations");
	if (!decoded)
		co_return unexpected(std::move(decoded.error()));
	const auto& items = decoded->data;
	PageResults<RelatedWork> page;
	pageoff offset = filters.from;
	for (const auto& relation : items) {
		const auto row_offset = offset++;
		if (page.results.size() >= filters.limit) break;
		if (!relation.relationships.destination || !relation.relationships.destination->data)
			continue;
		const auto& destination = *relation.relationships.destination->data;
		const auto& type        = destination.type;
		const auto& ref         = destination.id;
		if ((type != "anime" && type != "manga") || ref.empty())
			continue;
		const auto related_kind = type == "anime" ? MediaKind::Anime : MediaKind::Manga;
		RelatedWork work{
		    .kind         = related_kind,
		    .relation     = relation.attributes ? relation.attributes->role.value_or("") : "",
		    .external_ids = {{.ns = std::string(id_namespaces::kitsu), .kind = related_kind, .id = ref}},
		    .handle       = SerializedGetterData{.url = ref},
		};
		for (const auto& resource : decoded->included_resources()) {
			if (!resource || resource->type != type || resource->id != ref)
				continue;
			auto common   = related_kind == MediaKind::Anime ? anime_to_preview(*resource).common : media_to_preview(*resource).common;
			work.title    = std::move(common.title);
			work.previews = std::move(common.previews);
			break;
		}
		page.results.push_back({.item = std::move(work), .offset = row_offset});
	}
	// Advance by server rows even when an unsupported relation destination was skipped.
	page.next_offset = filters.from + static_cast<pageoff>(items.size());
	page.total_count = decoded->meta ? decoded->meta->count.value_or(0) : 0;
	co_return page;
}
} // namespace aniparse::parsers::kitsu
