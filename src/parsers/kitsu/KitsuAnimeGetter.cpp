/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/kitsu/KitsuAnimeGetter.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuMedia.hpp"
#include "aniparse/json/Json.hpp"

namespace aniparse::parsers {

KitsuAnimeGetter::KitsuAnimeGetter(std::string id, std::optional<AnimeInfo> preview)
    : ref_(std::move(id)), preview_(std::move(preview)) {}

AnimeGetterCapabilities KitsuAnimeGetter::capabilities() const noexcept { return {}; }
std::optional<AnimeInfo> KitsuAnimeGetter::preview_info() const noexcept { return preview_; }

RequestTask<AnimeInfo> KitsuAnimeGetter::load_info(RequestContext context) const {
    auto response = co_await kitsu::load_media(std::move(context), ref_, MediaKind::Anime);
    if (!response) co_return unexpected(std::move(response.error()));
    const auto* resource = kitsu::data_object(*response);
    if (!resource) {
        const auto* items = kitsu::data_array(*response);
        if (items && !items->empty()) resource = items->front().if_object();
    }
    if (!resource) co_return make_request_error(RequestErrorCode::NotFound, "Kitsu anime not found");
    co_return kitsu::anime_to_info(*resource, json::array_field(response->if_object(), "included"));
}

RequestTask<PageResults<RelatedWork>> KitsuAnimeGetter::load_related(
    RequestContext context, GetFilters filters) const {
    co_return co_await kitsu::load_related(std::move(context), ref_, MediaKind::Anime, std::move(filters));
}

RequestTask<PageResults<VideoSource>> KitsuAnimeGetter::load_episode_sources(
    RequestContext, AnimeEpisodeRef, GetFilters, std::optional<AnimeTrackID>) const {
    co_return make_request_error(RequestErrorCode::NotImplemented, "Kitsu does not host video");
}

std::string KitsuAnimeGetter::canonical_url(RequestContext context) const {
    return std::string(context.canonical_base_url("https://kitsu.app")) + "/anime/" + ref_;
}

RequestTask<SerializedGetterData> KitsuAnimeGetter::serialize() const {
    co_return SerializedGetterData{.url = ref_};
}

} // namespace aniparse::parsers
