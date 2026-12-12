/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/source/ParserDeclaration.hpp"
#include "aniparse/parsers/anilist/AniListCatalogGetter.hpp"
#include "aniparse/parsers/detail/ParserArtwork.hpp"

namespace aniparse::parsers {

namespace anilist {
class AniListProfile final : public ParserProfile {
public:
    using ParserProfile::ParserProfile;
    inline static constexpr ProfileMetadata declaration{
        .id = default_profile_id,
        .name = "Default",
        .domains = {"anilist.co"},
        .mirrors = {"https://graphql.anilist.co"},
        .canonical_base_url = "https://anilist.co",
    };

protected:
    void configure(ParserConfig& config) const override;
};
} // namespace anilist

/**
 * @brief AniList metadata source for anime and manga.
 *
 * One mixed catalog supports an optional media-type search filter.
 * Reading and playback content are not hosted by this source.
 */
class AniListParser : public DeclaredParser<AniListParser> {
public:
    inline static constexpr auto declaration = ParserDeclaration{
        .info = {.id = "AniList", .name = "AniList", .primary_language = "en"},
        .profiles = {make_profile_decl<anilist::AniListProfile>()},
        .catalogs = {
            make_catalog_decl<AniListCatalogGetter>({
                .id = "main",
                .name = "AniList",
                .profile_id = default_profile_id,
                .kinds = catalog_kinds::manga | catalog_kinds::anime,
                .icon = detail::parser_artwork("anilist/icon"),
            }),
        },
    };

    std::optional<std::string> suggest_catalog(const ParsedUrl& url) const override;
};

} // namespace aniparse::parsers
