#include "aniparse/parsers/detail/ParserArtwork.hpp"
#include "aniparse/source/ParserDeclaration.hpp"
using namespace aniparse;
#if ARTWORK_INVALID_KEY
constexpr auto icon = parsers::detail::parser_artwork("kitsu/assets/typo.png");
#else
constexpr auto icon = parsers::detail::parser_artwork("kitsu/assets/icon.png");
static_assert(icon.mime_type == "image/png");
static_assert(!icon.bytes.empty());
constexpr CatalogMetadata catalog{
    .id = "manga",
    .name = "Manga",
    .profile_id = "main",
    .icon = parsers::detail::parser_artwork("kitsu/assets/icon.png"),
};
#endif
