/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/anilist/AniListMangaGetter.hpp"
#include "aniparse/parsers/anilist/detail/AniListMedia.hpp"
#include "aniparse/json/Json.hpp"

namespace aniparse::parsers {

AniListMangaGetter::AniListMangaGetter(int id, std::optional<MangaInfo> preview)
    : media_id_(std::move(id)), preview_(std::move(preview)) {}

MangaGetterCapabilities AniListMangaGetter::capabilities() const noexcept { return {}; }
std::optional<MangaInfo> AniListMangaGetter::preview_info() const noexcept { return preview_; }

RequestTask<MangaInfo> AniListMangaGetter::load_info(RequestContext context) const {
    auto response = co_await anilist::load_media(std::move(context), media_id_, MediaKind::Manga);
    if (!response) co_return unexpected(std::move(response.error()));
    co_return anilist::media_to_info(response->as_object());
}

RequestTask<PageResults<RelatedWork>> AniListMangaGetter::load_related(
    RequestContext context, GetFilters filters) const {
    co_return co_await anilist::load_related(std::move(context), media_id_, MediaKind::Manga, std::move(filters));
}

RequestTask<PageResults<MangaPage>> AniListMangaGetter::load_chapter_pages(
    RequestContext, MangaChapterRef, GetFilters, std::optional<MangaTranslationID>) const {
    co_return make_request_error(RequestErrorCode::NotImplemented, "AniList does not host chapter pages");
}

std::string AniListMangaGetter::canonical_url(RequestContext context) const {
    return std::string(context.canonical_base_url("https://anilist.co")) + "/manga/" + std::to_string(media_id_);
}

RequestTask<SerializedGetterData> AniListMangaGetter::serialize() const {
    co_return SerializedGetterData{.url = std::to_string(media_id_)};
}

} // namespace aniparse::parsers
