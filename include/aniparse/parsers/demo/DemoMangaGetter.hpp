/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/manga/MangaGetter.hpp"

#include <optional>

namespace aniparse::parsers::demo {

struct DemoTitle;

/// Build the short-card info a listing hands to a getter (title, cover, rating,
/// tags). Shared by the root getter's search/latest so both cards look alike.
[[nodiscard]] MangaInfo demo_preview(const DemoTitle& title);

/**
 * @brief A single demo title: its metadata, its chapters and their (embedded) pages.
 * Serves the whole manga read path from the static catalog — no request leaves
 * the process. @see DemoData
 */
class DemoMangaGetter : public MangaGetter {
public:
	explicit DemoMangaGetter(int id, std::optional<MangaInfo> preview = std::nullopt);

	MangaGetterCapabilities capabilities() const noexcept override;
	std::optional<MangaInfo> preview_info() const noexcept override;

	NetworkRequestTask<MangaInfo> load_info(RequestContext context) const override;

	NetworkRequestTask<PageResults<MangaChapterInfo>> load_chapters(
	    RequestContext context,
	    GetFilters filters,
	    std::optional<MangaTranslationID> translation = std::nullopt) const override;

	NetworkRequestTask<PageResults<MangaPage>> load_chapter_pages(
	    RequestContext context,
	    MangaChapterRef chapter,
	    GetFilters filters,
	    std::optional<MangaTranslationID> translation = std::nullopt) const override;

	NetworkRequestTask<PageResults<RelatedWork>> load_related(
	    RequestContext context,
	    GetFilters filters) const override;

	[[nodiscard]] std::string canonical_url(RequestContext context) const override;

	NetworkRequestTask<SerializedGetterData> serialize() const override;

private:
	int                      id_;
	std::optional<MangaInfo> preview_;
};

} // namespace aniparse::parsers::demo
