/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/anilist/AniListAnimeGetter.hpp"
#include "aniparse/parsers/anilist/detail/AniListMedia.hpp"
#include "aniparse/json/Json.hpp"

namespace aniparse::parsers {

AniListAnimeGetter::AniListAnimeGetter(int id, std::optional<AnimeInfo> preview)
    : media_id_(std::move(id)), preview_(std::move(preview)) {}

AnimeGetterCapabilities AniListAnimeGetter::capabilities() const noexcept { return {}; }
std::optional<AnimeInfo> AniListAnimeGetter::preview_info() const noexcept { return preview_; }

RequestTask<AnimeInfo> AniListAnimeGetter::load_info(RequestContext context) const {
    auto response = co_await anilist::load_media(std::move(context), media_id_, MediaKind::Anime);
    if (!response) co_return unexpected(std::move(response.error()));
    co_return anilist::anime_to_info(response->as_object());
}

RequestTask<PageResults<RelatedWork>> AniListAnimeGetter::load_related(
    RequestContext context, GetFilters filters) const {
    co_return co_await anilist::load_related(std::move(context), media_id_, MediaKind::Anime, std::move(filters));
}

RequestTask<PageResults<VideoSource>> AniListAnimeGetter::load_episode_sources(
    RequestContext, AnimeEpisodeRef, GetFilters, std::optional<AnimeTrackID>) const {
    co_return make_request_error(RequestErrorCode::NotImplemented, "AniList does not host video");
}

std::string AniListAnimeGetter::canonical_url(RequestContext context) const {
    return std::string(context.canonical_base_url("https://anilist.co")) + "/anime/" + std::to_string(media_id_);
}

RequestTask<SerializedGetterData> AniListAnimeGetter::serialize() const {
    co_return SerializedGetterData{.url = std::to_string(media_id_)};
}

} // namespace aniparse::parsers
