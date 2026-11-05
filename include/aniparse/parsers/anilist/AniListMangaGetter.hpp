/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/manga/MangaGetter.hpp"

#include <optional>

namespace aniparse::parsers {

/**
 * @brief One-manga getter for AniList. Identity is the numeric media id,
 * round-tripped through serialize().
 *
 * load_info() and preview_info() are the implemented surface; chapters and pages are
 * left to the base NotImplemented defaults, as AniList hosts no chapter content.
 */
class AniListMangaGetter : public MangaGetter {
public:
	/// @param preview Short-card info from a search/latest result, returned by
	/// preview_info without a network call; nullopt when built from a URL alone.
	explicit AniListMangaGetter(int media_id, std::optional<MangaInfo> preview = std::nullopt);

	MangaGetterCapabilities capabilities() const noexcept override;

	[[nodiscard]] std::optional<MangaInfo> preview_info() const noexcept override;

	RequestTask<MangaInfo> load_info(RequestContext context) const override;

	/// Source-declared relations, including handles for anime adaptations. @see RelatedWork
	RequestTask<PageResults<RelatedWork>> load_related(
	    RequestContext context,
	    GetFilters filters) const override;

	RequestTask<PageResults<MangaPage>> load_chapter_pages(
	    RequestContext context,
	    MangaChapterRef chapter,
	    GetFilters filters,
	    std::optional<MangaTranslationID> translation) const override;

	[[nodiscard]] std::string canonical_url(RequestContext context) const override;

	RequestTask<SerializedGetterData> serialize() const override;

private:
	int media_id_;
	std::optional<MangaInfo> preview_;
};

} // namespace aniparse::parsers
