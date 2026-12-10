/*
 * Copyright (C) 2025-2026 Toilettrauma
 *
 * Author: Toilettrauma <macosinternal@gmail.com>
 */
#pragma once
#include "aniparse/catalog/CatalogRootGetter.hpp"
#include "aniparse/source/ParserDeclaration.hpp"
#include "aniparse/parsers/demo/DemoCatalogGetter.hpp"

namespace aniparse::parsers::demo {

/**
 * @brief A built-in demo manga source with a small catalog of original,
 * fictional titles and their artwork embedded in the library.
 *
 * It exists so the public build is a complete, usable product on its own —
 * a working library, source browsing and a reader without any external source —
 * and so the reading path can be exercised offline in tests and screenshots. It
 * fetches nothing: its getters answer from the static catalog, and its images
 * are served from embedded bytes by the demo asset client. @see DemoData,
 * @see DemoAssetClient
 */
class DemoParser : public DeclaredParser<DemoParser> {
public:
    inline static constexpr ProfileMetadata profile{
        .id = "main",
        .name = "Default",
        .domains = {"asagao.demo"},
        .canonical_base_url = "https://asagao.demo",
    };
    inline static constexpr auto declaration = make_parser_decl(
        ParserMetadata{
            .id = "Demo",
            .name = "Асагао (демо)",
            .primary_language = "ru",
        },
        std::array{make_profile_decl<ParserProfile>(profile)},
        std::array{
            make_catalog_decl<DemoCatalogGetter>(CatalogMetadata{
                .id = "main",
                .name = "Асагао (демо)",
                .profile_id = "main",
                .kinds = catalog_kinds::manga,
                .capabilities = {
                    .reading = true,
                    .flags = capabilities_flags::supports_suggestions,
                },
            }),
        });

    /**
     * @copydoc aniparse::Parser::suggest_catalog
     */
    std::optional<std::string> suggest_catalog(const ParsedUrl& url) const override;
};

} // namespace aniparse::parsers::demo
