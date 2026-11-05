/*
 * Copyright (C) 2026 Toilettrauma
 */
#pragma once
#include "aniparse/anime/AnimeGetter.hpp"

namespace aniparse::parsers {

/**
 * @brief Metadata-only anime access for Kitsu; no playback content is hosted.
 * @note Keep the getter alive until its returned tasks complete or are destroyed.
 */
class KitsuAnimeGetter : public AnimeGetter {
public:
    explicit KitsuAnimeGetter(std::string id, std::optional<AnimeInfo> preview = std::nullopt);
    AnimeGetterCapabilities capabilities() const noexcept override;
    std::optional<AnimeInfo> preview_info() const noexcept override;
    /**
     * @copydoc AnimeGetter::load_info
     */
    RequestTask<AnimeInfo> load_info(RequestContext context) const override;
    /**
     * @copydoc AnimeGetter::load_related
     */
    RequestTask<PageResults<RelatedWork>> load_related(RequestContext context, GetFilters filters) const override;
    RequestTask<PageResults<VideoSource>> load_episode_sources(
        RequestContext context, AnimeEpisodeRef episode, GetFilters filters,
        std::optional<AnimeTrackID> track = std::nullopt) const override;
    std::string canonical_url(RequestContext context) const override;
    /**
     * @copydoc AnimeGetter::serialize
     */
    RequestTask<SerializedGetterData> serialize() const override;
private:
    std::string ref_;
    std::optional<AnimeInfo> preview_;
};

} // namespace aniparse::parsers
