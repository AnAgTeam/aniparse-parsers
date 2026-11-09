/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/anilist/detail/AniListMedia.hpp"
#include <cctype>
#include <limits>

namespace aniparse::parsers::anilist {
namespace {
	constexpr std::string_view media_query = R"(query ($id: Int, $type: MediaType) {
  Media(id: $id, type: $type) {
    id
    idMal
    title { romaji english native }
    synonyms
    description(asHtml: true)
    coverImage { extraLarge large medium }
    averageScore
    genres
    tags { name }
    staff { edges { role node { name { full } } } }
    status
    chapters
    episodes
    duration
    season
    seasonYear
    startDate { year month day }
    isAdult
  }
})";

	constexpr std::string_view relations_query = R"(query ($id: Int, $type: MediaType) {
  Media(id: $id, type: $type) {
    relations {
      edges {
        relationType
        node {
          id
          idMal
          type
          title { romaji english native }
          synonyms
          coverImage { extraLarge large medium }
        }
      }
    }
  }
})";

	std::string relation_word(std::string_view type) {
		std::string word;
		word.reserve(type.size());
		for (const char c : type) {
			word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return word;
	}
template<class T>
RequestTask<T> request_media(RequestContext context, int id, MediaKind kind,
                                           std::string_view query) {
    PostRequest request{
        .url = std::string(context.base_url()),
        .body = graphql_body(query, {{"id", id}, {"type", kind == MediaKind::Anime ? "ANIME" : "MANGA"}}),
    };
    auto response = co_await context.request_json(request);
    if (!response) co_return unexpected(std::move(response.error()));
    auto data = decode_response<dto::MediaData<T>>(*response);
    if (!data) {
        co_return unexpected(std::move(data.error()));
    }
    if (!data->Media) {
        co_return make_request_error(RequestErrorCode::NotFound, "AniList media not found");
    }
    co_return std::move(*data->Media);
}
} // namespace

RequestTask<dto::Media> load_media(RequestContext context, int id, MediaKind kind) {
    auto media = co_await request_media<dto::Media>(std::move(context), id, kind, media_query);
    if (!media) {
        co_return unexpected(std::move(media.error()));
    }
    if (media->id != id) {
        co_return make_request_error(RequestErrorCode::UnexpectedResponse, "Unexpected AniList media ID");
    }
    co_return std::move(*media);
}

RequestTask<PageResults<RelatedWork>> load_related(RequestContext context, int id,
                                                MediaKind kind, GetFilters filters) {
    if (filters.from < 0 || filters.sort)
        co_return make_request_error(RequestErrorCode::InvalidArguments, "Unsupported relation offset or sort");
    auto media = co_await request_media<dto::RelatedMedia>(std::move(context), id, kind, relations_query);
    if (!media) co_return unexpected(std::move(media.error()));
    std::vector<RelatedWork> all;
    for (const auto& edge : media->relations.edges) {
        const auto& node = edge.node;
        const auto& type = node.type;
        const auto related_id = node.id;
        if ((type != "ANIME" && type != "MANGA") || related_id <= 0
                || related_id > std::numeric_limits<int>::max()) {
            co_return make_request_error(RequestErrorCode::UnexpectedResponse, "Invalid AniList related media identity");
        }
        const auto related_kind = type == "ANIME" ? MediaKind::Anime : MediaKind::Manga;
        auto card = related_kind == MediaKind::Anime ? anime_to_preview(node).common : media_to_preview(node).common;
        RelatedWork work{
            .kind = related_kind,
            .relation = relation_word(edge.relationType),
            .title = std::move(card.title),
            .previews = std::move(card.previews),
            .external_ids = std::move(card.external_ids),
            .handle = SerializedGetterData{.url = std::to_string(related_id)},
        };
        work.external_ids.push_back({.ns = std::string(id_namespaces::anilist),
                                    .kind = related_kind, .id = std::to_string(related_id)});
        all.push_back(std::move(work));
    }
    PageResults<RelatedWork> page;
    page.total_count = all.size();
    page.next_offset = filters.from;
    for (pageoff i = filters.from; i < static_cast<pageoff>(all.size()) && page.results.size() < filters.limit; ++i)
        page.append(filters.from, std::move(all[i]));
    co_return page;
}
} // namespace aniparse::parsers::anilist
