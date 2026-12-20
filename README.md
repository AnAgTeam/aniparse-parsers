# aniparse-parsers

**Source implementations for [AniParse](https://github.com/AnAgTeam/aniparse),
and worked examples for writing your own.** This C++ library connects the core's
catalog, profile and getter interfaces to concrete metadata and image APIs.
It also includes an optional offline manga source with embedded artwork.

Use this repository to add sources to an application, or study the implementations
and fixture tests when developing a new parser. The core API and these sources
are evolving together; use the bundled `libaniparse` revision when building.

- **Write a parser.** [Start with an offline example](docs/WRITING-A-PARSER.md#first-parser), then use the table below to find a source like yours.
- **Use a parser.** [Connect to an application](#connect-to-an-application) to register sources and run a search.
- **Look up a specific operation.** [Browse the authoring guide by task](docs/WRITING-A-PARSER.md#contents).

**Contents**

- [Included sources](#included-sources)
- [Build](#build)
- [Connect to an application](#connect-to-an-application)
- [Tests and writing a source](#tests-and-writing-a-source)
- [License](#license)

## Included sources

| Parser | API / data | What it provides | Code to study |
|---|---|---|---|
| `AniListParser` | GraphQL | Mixed anime/manga metadata catalog, filters, relations and URL routing | [Search a mixed catalog](src/parsers/anilist/AniListCatalogGetter.cpp) |
| `KitsuParser` | JSON:API | Separate manga and anime metadata catalogs, relations and slug-or-ID routing | [Search separate catalogs](src/parsers/kitsu/KitsuCatalogGetter.cpp) |
| `DanbooruParser` | JSON API | Image search, tag suggestions, posts and pools through the shared booru engine | [Declare an engine-backed site](include/aniparse/parsers/danbooru/DanbooruParser.hpp) |
| `GelbooruParser` | DAPI | Image search and posts with user ID/API key; anonymous tag suggestions | [Configure the site and profile](include/aniparse/parsers/gelbooru/GelbooruParser.hpp) |
| `demo::DemoParser` | Embedded fixtures | Offline manga search, metadata, chapters and pages; enabled by default | [Return chapters and reader pages](src/parsers/demo/DemoMangaGetter.cpp) |

AniList and Kitsu provide **metadata**, not chapter images or video playback.
Their reading/playback operations return `NotImplemented`. Danbooru and Gelbooru
use the separate `ImagesGetter` API, obtained through `make_images_getter()`;
they are not manga/anime `CatalogRootGetter` implementations.

`emplace_default_parsers()` registers all four remote sources, plus Demo when
`ANIPARSE_PARSERS_WITH_DEMO=ON`. Register individual parsers when an application
needs a smaller selection. Authentication requirements belong to each profile;
the bundle does not assume that every source is anonymous.

### Catalog and profile identities

- **AniList:** `main` is a mixed catalog. Its optional `media_type` filter accepts
  `ANIME` or `MANGA`; omitting it searches both. Each entry retains its medium,
  and adaptations remain separate works connected through `load_related()`.
- **Kitsu:** `main` is manga and `anime` is anime. Both use the `main` request
  profile. Search, latest and foreign-ID lookups address the selected collection.
  Same-parser relations may cross catalogs and carry handles restored with
  `from_serialized(handle, related.kind)` on a compatible root.

Both metadata sources preserve previously emitted numeric/slug handles and route
canonical URLs for both media. Persist parser ID, catalog ID, media kind and the
unchanged serialized getter data together. External IDs describe the same medium
as the owning work; cross-media identities belong in relations.

## Build

The library and core use **C++20**. Examples and tests are enabled by default and
require **C++23** with standard-library support for the features they use, including
`std::print` in the live example. Building embedded artwork requires host Python 3.8+.
CMake 3.18+ supports the direct configure commands below; the bundled version-3
presets require CMake 3.21+ and Ninja.

```sh
git clone https://github.com/AnAgTeam/aniparse-parsers
cd aniparse-parsers
```

Provide a core checkout with `ANIPARSE_CORE_SOURCE_DIR` or an installed core with
`aniparse_DIR`. With vcpkg, pass its toolchain explicitly:

```sh
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DANIPARSE_CORE_SOURCE_DIR=/path/to/libaniparse \
  -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

For dependencies installed on the system, omit `CMAKE_TOOLCHAIN_FILE`. See the
[core's build requirements](https://github.com/AnAgTeam/aniparse/blob/nightly/README.md#requirements) and this
repository's [vcpkg manifest](vcpkg.json).

The Windows `x64-debug` / `x64-release` presets configure the vcpkg toolchain from
`VCPKG_ROOT`. The `linux-debug` and `macos-debug` presets do **not** set it; pass
`-DCMAKE_TOOLCHAIN_FILE=...` yourself when using vcpkg. Preset output directories
are `out/build/<preset-name>`.

### Options

| Option | Default | Purpose |
|---|---|---|
| `ANIPARSE_PARSERS_BUILD_EXAMPLES` | `ON` | Build the live source demo |
| `ANIPARSE_PARSERS_BUILD_TESTS` | `ON` | Build fixture tests and opt-in live checks |
| `ANIPARSE_PARSERS_WITH_DEMO` | `ON` | Compile and register the offline Demo source and its artwork |
| `ANIPARSE_PARSERS_ANALYZE` | `OFF` | Enable the MSVC static lifetime-analysis checks |
| `ANIPARSE_JSON_DIAGNOSTICS` | `ON` | Include paths and type details in JSON conversion errors |
| `ANIPARSE_JSON_STRICT` | `ON` with parser tests | Reject malformed tolerant fields; explicitly set `OFF` to test production tolerance |
| `ANIPARSE_CURL_BACKEND` | `ON` | Build the core's curl HTTP backend |
| `ANIPARSE_NSURLSESSION_BACKEND` | `OFF` | Build the core's Apple NSURLSession HTTP backend |

For a library-only C++20 build, disable both examples and tests:

```sh
cmake -S . -B build-library \
  -DANIPARSE_PARSERS_BUILD_EXAMPLES=OFF \
  -DANIPARSE_PARSERS_BUILD_TESTS=OFF
cmake --build build-library --target aniparse-parsers
```

### Run the live example

```sh
./build/examples/aniparse-parsers-example
```

The [example](examples/example.cpp) searches AniList and Kitsu, shows metadata and
URL routing, and demonstrates image-source operations. It makes real network
requests. Gelbooru search is skipped unless `GELBOORU_USER_ID` and
`GELBOORU_API_KEY` are set; its anonymous suggestions are still demonstrated.
The live executable currently constructs a curl client, so disable examples
when building with curl off. Multi-configuration generators may add a `Debug`
or `Release` directory before the executable name.

## Connect to an application

For an in-tree dependency, add this repository as a subdirectory and link its target:

```cmake
set(ANIPARSE_PARSERS_BUILD_EXAMPLES OFF CACHE BOOL "")
set(ANIPARSE_PARSERS_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(vendor/aniparse-parsers)
target_link_libraries(your_app PRIVATE aniparse-parsers)
```

For installed packages, use `find_package(aniparse-parsers CONFIG REQUIRED)` and
link `aniparse::aniparse-parsers`. The core is a transitive dependency.

### Register sources

```cpp
#include <aniparse/source/ParserStore.hpp>
#include <aniparse/parsers/DefaultParsers.hpp>

aniparse::ParserStore store;
aniparse::parsers::emplace_default_parsers(store); // Four remote sources + optional Demo.
```

Alternatively, register only the sources you need:

```cpp
#include <aniparse/parsers/kitsu/KitsuParser.hpp>

aniparse::ParserStore selected;
selected.add_parser(std::make_shared<aniparse::parsers::KitsuParser>());
```

To combine the bundled set with other sources in one routing update, call
`emplace_default_parsers(edit)` on an edit from `store.begin_edit()`, add your
other parsers to that edit, then call `edit.commit()`. The edit overload does not
commit; the store overload above creates and commits its own edit.

### Search a selected catalog

This C++20 example uses the store populated above. It searches Kitsu's manga
catalog and prints the first result's full title:

```cpp
#include <aniparse/catalog/CatalogRootGetter.hpp>
#include <aniparse/net/backends/curl/CurlHttpClient.hpp>
#include <coro/sync_wait.hpp>
#include <iostream>

auto parser = store.find_by_key("Kitsu");
auto root = parser->make_catalog_getter("main"); // "anime" selects the other catalog.
auto profile = parser->make_profile(root->info().profile_id);
auto client = std::make_shared<aniparse::CurlHttpClient>();
auto services = std::make_shared<aniparse::RuntimeServices>();
services->client = client;
auto session = profile->make_session(services);
auto context = session.snapshot();

auto page = coro::sync_wait(root->search(context, {.query = "Berserk"}, {.limit = 1}));
if (!page) {
    std::cerr << page.error().message << '\n';
} else if (!page->results.empty() && page->results.front().item.manga) {
    auto& manga = page->results.front().item.manga;
    auto info = coro::sync_wait(manga->load_info(context));
    if (info) std::cout << info->common.title << '\n';
    else std::cerr << info.error().message << '\n';
}
```

Keep roots, getters and profiles alive until their member coroutine tasks finish
or are destroyed. Factories return fresh owned objects. Listing previews are
available through `CatalogEntry::preview_info()` without another request; use
`load_info()` for full metadata. In an asynchronous application, use `co_await`
instead of blocking with `sync_wait`.

The consumer sets its request identity through
`HttpClientConfig::request_defaults.headers`, including `User-Agent` when needed.
To fetch Demo's `demo://` covers and pages, wrap your HTTP client with
`demo::wrap_demo_assets()` from `aniparse/parsers/demo/DemoAssetClient.hpp` before
creating contexts. Use that wrapper only when the Demo source is compiled in.

## Tests and writing a source

CTest runs the offline fixtures:

```sh
ctest --test-dir build --output-on-failure
```

For a live check, build the online runner and select a source:

```sh
cmake --build build --target aniparse-parsers-live
./build/aniparse-parsers-live --parser Kitsu --catalog anime '[metadata]'
```

See [fixture and live tests](docs/LIVE-TESTS.md) for tags, backend requirements and
credential-dependent operations. To implement a source, start with the
[parser-writing guide](docs/WRITING-A-PARSER.md), the core's
[minimal manga parser](https://github.com/AnAgTeam/aniparse/blob/nightly/examples/example_manga_parser.cpp), and its
[focused feature examples](https://github.com/AnAgTeam/aniparse/blob/nightly/examples/README.md).
JSON sources use [typed response models](https://github.com/AnAgTeam/aniparse/blob/nightly/docs/json-models.md);
[JSON validation builds](docs/LIVE-TESTS.md#json-validation-builds) apply strict
checks and diagnostic paths inside the actual getter operations.

## License

See [LICENSE](LICENSE). The source services belong to their respective owners;
this repository provides client implementations for their APIs and an offline demo.
