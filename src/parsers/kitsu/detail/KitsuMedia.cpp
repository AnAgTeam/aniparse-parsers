/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/kitsu/detail/KitsuMedia.hpp"
#include "aniparse/json/Json.hpp"
#include "aniparse/utility/Format.hpp"
#include "aniparse/utility/UrlPath.hpp"

namespace aniparse::parsers::kitsu {
namespace {
// Kitsu's JSON:API maximum collection window.
constexpr pageoff max_page_limit = 20;
std::string_view collection(MediaKind kind) { return kind == MediaKind::Anime ? "anime" : "manga"; }
}

RequestTask<boost::json::value> load_media(RequestContext context, std::string id, MediaKind kind) {
    const bool numeric = all_digits(id);
    GetRequest request{.url = fmt::format("{}/{}", get_api_base(context), collection(kind))};
    if (numeric) request.url += "/" + id;
    else request.url_params.add("filter[slug]", id);
    request.url_params.add("include", "categories,mappings");
    co_return co_await context.request_json(request);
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
        const auto* items = data_array(*response);
        if (!items || items->empty() || !items->front().is_object())
            co_return make_request_error(RequestErrorCode::NotFound, "Kitsu media not found");
        id = json::str(items->front().as_object(), "id");
        if (id.empty()) co_return make_request_error(RequestErrorCode::UnexpectedResponse, "Missing Kitsu ID");
    }
    GetRequest request{.url = fmt::format("{}/{}/{}/media-relationships", get_api_base(context), collection(kind), id)};
    request.url_params.add("include", "destination");
    request.url_params.add("page[offset]", std::to_string(filters.from));
    request.url_params.add("page[limit]", std::to_string(clamp_limit(filters, max_page_limit, max_page_limit)));
    auto response = co_await context.request_json(request);
    if (!response) co_return unexpected(std::move(response.error()));
    const auto* items = data_array(*response);
    if (!items) co_return make_request_error(RequestErrorCode::UnexpectedResponse, "Missing Kitsu relations");
    const auto* included = json::array_field(response->if_object(), "included");
    PageResults<RelatedWork> page;
    pageoff offset = filters.from;
    for (const auto& value : *items) {
        const auto row_offset = offset++;
        if (page.results.size() >= filters.limit) break;
        const auto* relation = value.if_object();
        const auto* relationships = json::object_field(relation, "relationships");
        const auto* destination = json::object_field(json::object_field(relationships, "destination"), "data");
        if (!destination) continue;
        const auto type = json::str(*destination, "type");
        const auto ref = json::str(*destination, "id");
        if ((type != "anime" && type != "manga") || ref.empty()) continue;
        const auto related_kind = type == "anime" ? MediaKind::Anime : MediaKind::Manga;
        RelatedWork work{
            .kind = related_kind,
            .relation = json::str(json::object_field(relation, "attributes"), "role"),
            .external_ids = {{.ns = std::string(id_namespaces::kitsu), .kind = related_kind, .id = ref}},
            .handle = SerializedGetterData{.url = ref},
        };
        if (included) {
            for (const auto& entry : *included) {
                const auto* resource = entry.if_object();
                if (!resource || json::str(*resource, "type") != type || json::str(*resource, "id") != ref) continue;
                auto common = related_kind == MediaKind::Anime ? anime_to_preview(*resource).common : media_to_preview(*resource).common;
                work.title = std::move(common.title);
                work.previews = std::move(common.previews);
                break;
            }
        }
        page.results.push_back({.item = std::move(work), .offset = row_offset});
    }
    // Advance by server rows even when an unsupported relation destination was skipped.
    page.next_offset = filters.from + static_cast<pageoff>(items->size());
    page.total_count = meta_count(*response);
    co_return page;
}
} // namespace aniparse::parsers::kitsu
