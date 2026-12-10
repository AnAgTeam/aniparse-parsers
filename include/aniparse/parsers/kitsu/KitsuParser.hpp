/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/source/ParserDeclaration.hpp"
#include "aniparse/parsers/kitsu/KitsuCatalogGetter.hpp"
#include "aniparse/parsers/detail/ParserArtwork.hpp"

namespace aniparse::parsers {

namespace kitsu {
/// Behavior shared by both catalogs; addresses are declared alongside the profile.
class KitsuProfile final : public ParserProfile {
public:
    using ParserProfile::ParserProfile;
    inline static constexpr ProfileMetadata declaration{
        .id = "main",
        .name = "Default",
        .domains = {"kitsu.io", "kitsu.app"},
        .mirrors = {
            "https://kitsu.io/api/edge",
            "https://kitsu.app/api/edge",
        },
        .canonical_base_url = "https://kitsu.app",
    };
protected:
    void configure(ParserConfig& config) const override;
};
}

/**
 * @brief Kitsu metadata source: two catalogs share one profile and getter implementation.
 */
class KitsuParser : public DeclaredParser<KitsuParser> {
public:
    inline static constexpr auto declaration = make_parser_decl(
        ParserMetadata{
            .id = "Kitsu",
            .name = "Kitsu",
            .primary_language = "en",
        },
        std::array{make_profile_decl<kitsu::KitsuProfile>()},
        std::array{
            make_catalog_decl<KitsuCatalogGetter>(CatalogMetadata{
                .id = "main",
                .name = "Kitsu Manga",
                .profile_id = "main",
                .kinds = catalog_kinds::manga,
                .icon = detail::parser_artwork("kitsu/assets/icon.png"),
            }),
            make_catalog_decl<KitsuCatalogGetter>(CatalogMetadata{
                .id = "anime",
                .name = "Kitsu Anime",
                .profile_id = "main",
                .kinds = catalog_kinds::anime,
                .icon = detail::parser_artwork("kitsu/assets/icon.png"),
            }),
        });

    /**
     * @copydoc aniparse::Parser::suggest_catalog
     */
    std::optional<std::string> suggest_catalog(const ParsedUrl& url) const override;
};

} // namespace aniparse::parsers
