# aniparse-parsers

Canonical, runnable **example parsers** for [libaniparse](https://github.com/AnAgTeam/aniparse) —
small, real implementations that show how to build a source parser against the library's public
parser API.

Every parser here targets an **official, public, sanctioned developer API**: no scraping, no
authentication, no access-control circumvention. They exist to demonstrate the library, and to serve
as a clean reference when writing your own parsers.

## Parsers

| Parser | Source | API shape | Notes |
|--------|--------|-----------|-------|
| `AniListParser` | [AniList](https://anilist.co) | GraphQL (POST) | mixed anime/manga catalog / media-type and genre filters / relations / routing |
| `KitsuParser`   | [Kitsu](https://kitsu.io)     | JSON:API (offset paging, sideloaded relationships) | separate anime and manga catalogs / relations / slug-or-id routing |

These are **metadata catalogs**: titles, covers, descriptions, genres, ratings,
status and source-declared relations for both anime and manga. They host no
chapter images or video; reading and playback operations return `NotImplemented`.

AniList keeps the existing `main` catalog as a mixed listing. Its optional
`media_type` selection accepts `ANIME` or `MANGA`; an empty selection searches
both. Each card retains its own medium and identity, and adaptations remain
separate works linked through `load_related()`.

Kitsu exposes `main` (manga, preserved for stored source identities) and `anime`.
Both use the `main` request profile. Search, latest and foreign-ID lookups address
the selected collection. Relations can cross catalogs and carry handles that
`from_serialized(handle, related.kind)` can reopen within the same parser.

Both parsers preserve legacy numeric/slug handles and route canonical URLs for
both media. External IDs always describe the same medium as their owning entry.

The implementations exercise GraphQL query variables and JSON:API offset paging
and sideloading through `Parser`, `CatalogRootGetter`, `CatalogEntry`,
`MangaGetter` and `AnimeGetter`, with contexts created by `ParserProfile`.

## Build

libaniparse is included as a git submodule, so clone recursively:

```sh
git clone --recursive https://github.com/AnAgTeam/aniparse-parsers
cd aniparse-parsers
# or, if you already cloned without --recursive:
git submodule update --init --recursive
```

Configure and build with a CMake preset (needs a C++20 toolchain and `VCPKG_ROOT` set):

```sh
cmake --preset x64-debug        # Windows/MSVC; or linux-debug / macos-debug
cmake --build out/build/x64-debug
```

This builds the `aniparse-parsers` static library and a live demo executable
(`aniparse-parsers-example`) that searches both sources, prints the top result, and routes a couple
of URLs against the real APIs.

## Use

```cpp
#include <aniparse/net/backends/curl/CurlHttpClient.hpp>
#include <aniparse/source/ParserStore.hpp>
#include <aniparse/parsers/DefaultParsers.hpp>

aniparse::ParserStore store;
aniparse::parsers::emplace_default_parsers(store);   // registers AniList + Kitsu

// ... drive them through RequestContext, exactly like the demo in examples/example.cpp
```

Or register a single parser directly:

```cpp
#include <aniparse/parsers/anilist/AniListParser.hpp>
store.add_parser(std::make_shared<aniparse::parsers::AniListParser>());
```

## License

See [LICENSE](LICENSE). The parsed services are the property of their respective owners; this
project only implements clients for their public APIs.
