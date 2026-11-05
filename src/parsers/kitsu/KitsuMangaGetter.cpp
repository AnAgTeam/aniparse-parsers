/*
 * Copyright (C) 2026 Toilettrauma
 */
#include "aniparse/parsers/kitsu/KitsuMangaGetter.hpp"
#include "aniparse/parsers/kitsu/detail/KitsuMedia.hpp"
#include "aniparse/json/Json.hpp"

namespace aniparse::parsers {

KitsuMangaGetter::KitsuMangaGetter(std::string id, std::optional<MangaInfo> preview)
    : ref_(std::move(id)), preview_(std::move(preview)) {}

MangaGetterCapabilities KitsuMangaGetter::capabilities() const noexcept { return {}; }
std::optional<MangaInfo> KitsuMangaGetter::preview_info() const noexcept { return preview_; }

RequestTask<MangaInfo> KitsuMangaGetter::load_info(RequestContext context) const {
    auto response = co_await kitsu::load_media(std::move(context), ref_, MediaKind::Manga);
    if (!response) co_return unexpected(std::move(response.error()));
    const auto* resource = kitsu::data_object(*response);
    if (!resource) {
        const auto* items = kitsu::data_array(*response);
        if (items && !items->empty()) resource = items->front().if_object();
    }
    if (!resource) co_return make_request_error(RequestErrorCode::NotFound, "Kitsu manga not found");
    co_return kitsu::media_to_info(*resource, json::array_field(response->if_object(), "included"));
}

RequestTask<PageResults<RelatedWork>> KitsuMangaGetter::load_related(
    RequestContext context, GetFilters filters) const {
    co_return co_await kitsu::load_related(std::move(context), ref_, MediaKind::Manga, std::move(filters));
}

RequestTask<PageResults<MangaPage>> KitsuMangaGetter::load_chapter_pages(
    RequestContext, MangaChapterRef, GetFilters, std::optional<MangaTranslationID>) const {
    co_return make_request_error(RequestErrorCode::NotImplemented, "Kitsu does not host chapter pages");
}

std::string KitsuMangaGetter::canonical_url(RequestContext context) const {
    return std::string(context.canonical_base_url("https://kitsu.app")) + "/manga/" + ref_;
}

RequestTask<SerializedGetterData> KitsuMangaGetter::serialize() const {
    co_return SerializedGetterData{.url = ref_};
}

} // namespace aniparse::parsers
