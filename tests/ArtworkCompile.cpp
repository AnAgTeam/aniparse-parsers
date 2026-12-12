#include "aniparse/parsers/detail/ParserArtwork.hpp"
#include "aniparse/source/ParserDeclaration.hpp"
using namespace aniparse;
#if ARTWORK_INVALID_KEY
constexpr auto icon = parsers::detail::parser_artwork("kitsu/typo");
#else
constexpr auto icon = parsers::detail::parser_artwork("kitsu/icon");
static_assert(icon.mime_type == "image/webp");
static_assert(!icon.bytes.empty());
constexpr CatalogMetadata catalog{
    .id = "manga",
    .name = "Manga",
    .profile_id = "main",
    .icon = parsers::detail::parser_artwork("kitsu/icon"),
};
#endif
