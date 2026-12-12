# Writing a parser

## First parser

1. **Run a source locally.** Follow the [offline build and run instructions](https://github.com/AnAgTeam/aniparse/blob/nightly/examples/README.md#build-and-run-offline) from the `libaniparse/` directory. The example lists one manga, loads its title and reopens it using its saved ID.
2. **Follow one title through the code.** Start at `main()` in the [minimal parser](https://github.com/AnAgTeam/aniparse/blob/nightly/examples/example_manga_parser.cpp). The parser declares the catalog, the catalog lists the title and the [manga getter](https://github.com/AnAgTeam/aniparse/blob/nightly/examples/ExampleManga.hpp) supplies its metadata. Change the fixture title in `preview_info()` and rebuild and rerun the example to see your change.
3. **Choose the closest public source.** For a network catalog, follow [AniList's GraphQL search](../src/parsers/anilist/AniListCatalogGetter.cpp) or [Kitsu's JSON:API search](../src/parsers/kitsu/KitsuCatalogGetter.cpp). For a manga reader, follow [Demo's chapter list and page images](../src/parsers/demo/DemoMangaGetter.cpp). For an image board, start with [Danbooru's site declaration](../include/aniparse/parsers/danbooru/DanbooruParser.hpp).

The walkthrough below follows **Demo**, the offline source included in this repository. Its embedded catalog and images let you exercise the full reading path in a fixture test.

**Keep in mind.** Parser, catalog and title IDs are persisted, so preserve existing
IDs and support previously serialized getters. Keep account state in the session
and resolve request origins through the operation's context. A member coroutine
borrows its getter or profile until the task completes or is destroyed.

## Contents

| Task | Sections |
|---|---|
| Add a source | [Roles](#1-the-four-roles) · [Parser declaration](#2-the-parser--demoparser) · [Reusing declarations and engines](#13-reusing-declarations-and-engines) |
| Implement browsing or title operations | [Catalog root](#3-the-root-getter--democataloggetter) · [Title getter](#4-the-title-getter--demomangagetter) · [Listing validation](#12-validating-listing-requests) |
| Decode a response or report a failure | [JSON models and error envelopes](#11-json-responses) · [Values and errors](#5-returning-values-and-errors) |
| Change request or getter lifetimes | [Profiles, ownership and cancellation](#9-profiles-ownership-and-cancellation) |
| Restore a getter or link related titles | [Durable identity and related works](#10-durable-identity-and-related-works) |
| Add a catalog icon or parser banner | [Artwork IDs](#artwork-ids) |
| Bundle and test a source | [Embedded images](#6-images-without-a-network--the-asset-client-seam) · [Build registration](#7-getting-a-parser-into-a-build) · [Demo fixture](#8-it-doubles-as-a-test-fixture) |

---

## 1. The four roles

| Object | Role | Base |
|---|---|---|
| `DemoParser` | Declares *what the source is* and hands out getters. Does no fetching. | `DeclaredParser<DemoParser>` |
| `DemoParser::profile` | Supplies the routing domain and frontend origin for the standard profile. | `ProfileMetadata` |
| `DemoCatalogGetter` | The library root: browse, search, suggest, open by identity. | `CatalogRootGetter` |
| `DemoMangaGetter` | One title: details, chapters, pages, related. | `MangaGetter` |

A parser holds **no mutable account state** and every method is `const` — one instance
can be registered and used concurrently. Account settings and cookies belong to
`ProfileSession`; each operation receives a `RequestContext` snapshot. The offline demo declares its routing host and public frontend origin.

## 2. The parser — `DemoParser`

Parser classes normally live directly in `aniparse::parsers`. Put internal
free functions shared across a parser's source files in
`aniparse::parsers::<parser_slug>`, using the parser's lowercase directory name
for `<parser_slug>`. A helper used only in one `.cpp` file can stay in an
unnamed namespace in that file.

The demo catalog getter declares its identity, profile and reading capabilities.

```cpp
inline static constexpr CatalogMetadata declaration{
    .id = "main",
    .name = "Асагао (демо)",
    .profile_id = default_profile_id,
    .kinds = catalog_kinds::manga,
    .capabilities = {
        .reading = true,
        .flags = capabilities_flags::supports_suggestions,
    },
};
```

The parser binds that catalog and the standard profile to their factories.

```cpp
inline static constexpr ProfileMetadata profile{
    .id = default_profile_id,
    .name = "Default",
    .domains = {"asagao.demo"},
    .canonical_base_url = "https://asagao.demo",
};
inline static constexpr auto declaration = ParserDeclaration{
    .info = {
        .id = "Demo",
        .name = DemoCatalogGetter::declaration.name,
        .primary_language = "ru",
    },
    .profiles = {make_profile_decl<ParserProfile>(profile)},
    .catalogs = {make_catalog_decl<DemoCatalogGetter>()},
};
```

The two `main` IDs belong to separate tables. The catalog's `profile_id`
selects the profile used for requests. The adapter implements enumeration,
domain registration and fresh profile/catalog factories from these tables.
`DemoParser::suggest_catalog()` still handles URL classification. Each catalog
declares the media kinds and UI capabilities it supports. See the
[demo parser header](../include/aniparse/parsers/demo/DemoParser.hpp).

### Artwork IDs

Give each embedded catalog icon or parser banner an ID of the form
`<parser_slug>/<asset_name>`. Use the lowercase parser slug and a
`snake_case` asset name without a file extension. Catalogs sharing one icon
use the same ID, such as `kitsu/icon`. Use `kitsu/manga_icon` for artwork
specific to the manga catalog and `kitsu/banner` for the parser banner.

Encode new embedded raster icons as lossless WebP, preserving RGBA values.
Map the ID to the file in CMake (`KEYED_FILES kitsu/icon=kitsu/assets/icon.webp`).
Use the ID in the declaration (`.icon = detail::parser_artwork("kitsu/icon")`).
Moving or re-encoding the file only requires updating the CMake mapping.

## 3. The root getter — `DemoCatalogGetter`

The base supplies empty support declarations and NotImplemented defaults. Override
its protected hooks (`search_items`, `latest_items`, `load_search_capabilities_for`,
`latest_capabilities_for`, `suggest_items`, `parse_entry_url`, `restore_entry`) for the
operations the catalog provides. Consumers call the public facade methods.
Implement restoration for every durable identity the item getters emit.

**Pagination uses native positions.** Every listing returns `PageResults<T>`.
Append entries to `results` without per-row offsets. `GetFilters::from` is an
optional `OffsetPosition`, one-based `PagePosition`, or source-owned
`CursorPosition`. `limit` is a size hint; never truncate a fetched source batch.
A page's explicit `page_size` is part of its address and overrides the hint;
absent size means source-owned boundaries. Return `next`, or leave it absent at
the end. Empty filtered batches can continue. See the [core pagination guide](../libaniparse/docs/pagination.md).

**The search vocabulary.** `load_search_capabilities()` returns a `SearchCapabilities`
declaring the filters/sorts the source accepts; `search()` reads them back off the
query. The demo shows every shape:

- **Sorts** — `SupportedSorts` (key → allowed directions).
- **Free text** — `TextCapabilities` (the `title` axis).
- **Enumerated, excludable** — the `tag` axis is a `SelectionCapabilities` with
  `supports_exclusion = true`, so a tag can be *required* or *forbidden*. Each key equals a
  `Tag::ref`, so a tag tapped on a card round-trips straight back into a query.
- **Enumerated, plain** — the `status` axis (ongoing / released), no exclusion.
- **Open-vocabulary** — the `character` axis is a `SelectionCapabilities` with `open_vocabulary = true`: its
  tokens are *not* listed here. A consumer discovers them through `suggest()` and the
  chosen token round-trips back in. This is the pattern for an axis too large to
  enumerate (every tag on a booru, every character).
- **Ranges** — `pages` is an `IntIntervalCapabilities{.min = 1, .max = 30}` (declares its own bounds);
  `year` is an unbounded `IntIntervalCapabilities{}` (any value).

**`suggest()`** completes tokens for a partial input, narrowed by an optional `kind`
(a search key). The demo completes titles, tags and characters — the last being the
only way to reach the open-vocabulary axis above.

**`from_serialized()`** is the inverse of the getter's `serialize()`: parse the blob
back into a getter. Keep accepting every form the parser has ever emitted.

## 4. The title getter — `DemoMangaGetter`

Implement `capabilities()`, `load_info()`, `load_chapter_pages()`,
`canonical_url()` and `serialize()`.
The demo also implements `preview_info()`, `load_chapters()` and `load_related()`.

- **`load_info()`** builds a `MangaInfo` (a `MediaInfo common` plus author/artist/counts).
  See `full_of()` in `DemoMangaGetter.cpp` for how title, description
  (`AttributedText`), tags (`Tag{ .name, .ref }` — a non-empty `ref` makes it
  searchable), rating (`Rating::from_score`), status (`AiredStatus`), a
  year-precision `ModelDate`, and the cover (`Image`) are set. An absent value means
  "the source did not state it", never a sentinel.
- **`preview_info()`** returns the light short-card the listing already handed the
  getter (`demo_preview()`), so a browse grid costs no extra request.
- **Chapters round-trip by identity, not by number.** `load_chapters()` yields
  `MangaChapterInfo`s whose opaque `id` is the handle; `MangaChapterInfo::ref()`
  packs it into a `MangaChapterRef` that the consumer passes straight into
  `load_chapter_pages()`. The demo puts the chapter number in `id`.
- **`load_chapter_pages()`** returns a `MangaChapterPages` batch. Set `first_page_index` to the
  absolute index of the first image. Return contiguous images in `pages` and the full
  half-open ranges of source-defined groups intersecting that batch in `groups`.
- **`serialize()`** encodes **identity only** (`std::to_string(id_)`), never fetched
  info — a restored getter refetches.

## 5. Returning values and errors

Asynchronous getter operations return `RequestTask<T>`, yielding
`Result<T>` (`tl::expected<T, RequestError>`). Local accessors such as
`preview_info()` and `capabilities()` return ordinary values:

```cpp
co_return value;                                              // success (implicitly wrapped)
co_return make_request_error(RequestErrorCode::NotFound, "…"); // typed failure
co_return unexpected(std::move(result.error()));             // propagate one unchanged
```

Never fold a `Cancelled` error into a degraded success — re-propagate it.

## 6. Images without a network — the asset-client seam

Image bytes are fetched through `RequestContext::request()`, i.e. the session's one
`HttpClient`. A source whose bytes don't come from a plain GET hooks that seam. The
demo emits `demo://covers/…` URLs and installs `DemoAssetClient` — a `HttpClient`
decorator that intercepts exactly those URLs (serving embedded bytes) and **tail-returns
every other request to the real transport untouched**, so cancellation and timing of
real traffic are unchanged. The session wraps its client once, in the facade's
`make_client()`:

```cpp
return aniparse::parsers::demo::wrap_demo_assets(std::move(base));
```

The same seam is where a scramble/decrypt source would post-process page bytes.

## 7. Getting a parser into a build

- **Built-in (default):** add one line to `emplace_default_parsers()`
  (`src/parsers/DefaultParsers.cpp`) and list the new `.cpp`/`.hpp` files in
  `CMakeLists.txt` (sources are listed explicitly, not globbed). The demo is
  registered this way, when `ANIPARSE_PARSERS_WITH_DEMO` is enabled (the default).
- **Bundled by a downstream build (extension seam):** a build that carries extra
  parsers selects its own `make_extension_hooks()` implementation in the app bridge.
  Its parser callback adds sources to the supplied `ParserStore::Edit`, without
  committing it. `DemoParser` is the shape such a callback would `add_parser()`.

## 8. It doubles as a test fixture

Because it is deterministic and network-free, `DemoParser` is the zero-I/O tier for
interface tests: exercise the getter contract (`load_info()` / `load_chapters()` / `ref()`→pages /
`serialize()`↔`from_serialized()` round-trip), pagination, query validation
(closed/open ranges, tag exclusion, the open-vocabulary + `suggest()` axis) and the
asset-client seam without touching a live source.

## 9. Profiles, ownership and cancellation

A catalog's `profile_id` selects a descriptor from `Parser::profiles()`. The default
profile ID is `main`. For custom request headers or authentication, bind a
concrete `ParserProfile` subclass with `make_profile_decl<T>()`. Several catalogs can share a profile.
The caller selects the profile and creates execution state:

```cpp
auto catalog = parser->catalogs().front();
auto profile = parser->make_profile(catalog.profile_id);
auto session = profile->make_session(services);
auto root = parser->make_catalog_getter(catalog.id);
auto page = co_await root->latest(session, paging);
```

Factories return fresh `unique_ptr` objects. Member coroutine tasks borrow their
receiver: keep `root`, the item getter or `profile` alive until its operation
completes or is destroyed. Saving a task does not retain that object. Keep mutable
per-operation state in the coroutine/context, and propagate cancellation errors.
The session implicitly captures a snapshot at the call site. To keep several
operations on the same origins and overrides, capture `session.snapshot()` once
and pass that context to each call.

Declare fixed headers and query parameters in `ParserProfile::configure()`.
Register computed request rules in `config.modifiers`; each receives the request
and the operation's `const RequestContext&`. Resolve origins through that snapshot
instead of capturing a URL at session creation. Getters call `context.base_url()`
and `context.canonical_base_url()` directly, without local forwarding helpers.

Implement `authenticate_impl(AuthenticationSession&, AuthenticationData)` by
configuring the clean candidate and issuing login requests through its context.
The public `authenticate()` returns a new independent session for explicit adoption.
Persist `session.export_state()` by parser/profile/account and restore it through
`profile->restore_session(services, saved)`; catalog selection is stored separately.
See the core's `docs/request-profiles.md` for the complete authentication contract.

## 10. Durable identity and related works

`MangaInfo::id` and `AnimeInfo::id` are opaque strings: preserve a numeric source
key as text or a stable slug. Do not hash slugs, infer ordering from IDs, or
merge unrelated entries with empty IDs. Save parser ID, catalog ID, media kind
and the unchanged `SerializedGetterData` blob together.

`restore_entry()` must validate the requested format and parser-owned data. If a
format evolves, use a version in `params`, accept existing unversioned records as
the legacy format, and reject unsupported versions. Restoration has no request
context: migration there must be local. After successful restoration, the consumer
can serialize again and explicitly replace the saved blob.

`load_related()` returns source-declared relations, including adaptations across
media. A `RelatedWork` can provide:

- `handle`: serialized data belonging to this parser, opened by a compatible catalog.
- `external_ids`: identity on another source, qualified by the relation's media kind.
- `destination_url`: a link routed through `ParserStore::route_url()`; open it with
  the destination catalog's profile, not the originating work's context.

Never invent another parser's serialized handle. Registered legacy domains can
route locally; the destination parser resolves identity and uses its current
endpoint settings. A relation's external IDs are not the original work's identity.

`load_similar()` returns `PageResults<Recommendation<MangaGetter>>` or
`PageResults<Recommendation<AnimeGetter>>`. Each recommendation owns a ready-to-use
`getter` of the same medium and carries the source's free-text `reason`. Leave
`reason` empty when the source supplies no explanation; do not infer one from tags
or ratings. The reason describes this recommendation, not the destination work's
metadata or serialized identity. Keep the getter alive while awaiting its methods.
Consumers read `page.results[i].getter` and `page.results[i].reason`.
Pass `next` back as `GetFilters::from`; absent `next` ends the listing, even when the last batch contains rows. See the [core pagination guide](../libaniparse/docs/pagination.md).

Start with the core's `examples/example_manga_parser.cpp` and `ExampleManga.hpp`
for a minimal copyable source. Add features separately using `example_auth.cpp`,
`example_mixed_catalog.cpp`, `example_search.cpp`, `example_related.cpp` and
`example_similar.cpp`.
These examples run without network access; `examples/README.md` lists their targets.
The core/model API is C++20; executable examples use C++23 for console printing.

## 11. JSON responses

For a remote JSON source, keep wire models beside its parser, usually in
`detail/*Models.hpp`. Describe only the consumed fields with
`BOOST_DESCRIBE_STRUCT`. Fetch through `context.request_json`, then call
`decode_response<Model>` from `aniparse/runtime/DecodeResponse.hpp` once at the
response boundary. Propagate its `RequestError`; mapping functions take the
decoded model and produce shared domain values.

When several endpoints share an API status or error envelope, prefer a thin
parser-local `decode_response<T>` wrapper. Have it call a named check that takes
the document and conversion context and returns `Result<void>`. Propagate a
failed check immediately, since an error response may omit required payload
fields. On success, decode the requested model with the same context.
Keeping the check independent of `T` lets every model share its status parsing
and error construction. Getters only need to name the model they expect. See
[AniList's GraphQL decoder](../include/aniparse/parsers/anilist/detail/AniListApi.hpp).

Use ordinary fields for required data, `std::optional<T>` for absent/null values
whose invalid type must fail, and `Tolerant<T>` for metadata whose conversion
failure may be discarded. Keep identities, paging and reading/playback data
required when the operation depends on them. Use owning strings and containers;
derive borrowed ranges from the decoded model only while it remains alive.

Source-specific encodings belong in `tag_invoke` converters that forward the full
conversion context to nested conversions. Dynamic structures such as rich text
can be rendered directly from the Boost.JSON DOM. Outgoing request construction
remains separate from response decoding.

The [core JSON guide](../libaniparse/docs/json-models.md) contains complete examples,
field semantics and diagnostic details. See
[JSON validation builds](LIVE-TESTS.md#json-validation-builds) for running the
actual parser operations with `Strict + Diagnostics`. Keep the default context
in parser code so those builds also check nested tolerant metadata.

## 12. Validating listing requests

`limit` must be positive. `page_no_limit` means no size preference, not an
instruction to fetch every page. `source_page` preserves source-owned page
boundaries; `sized_page` uses the hint only at traversal start and validates
an explicit page size without clamping it. `offset_from` validates direct
element addresses. `clamp_limit` only computes a request size; it does not
validate zero limits or authorize truncating a response.

Validate before network or cache access, and reuse the returned position:

```cpp
const auto page = source_page(filters).value();
// Use page.number for the request and page for continuation.
```

Inside `RequestTask`, failed `Result::value()` access becomes the task's error.
To handle a failure locally, keep the `Result`, check it, then use its value
or error. `operator*` is not a substitute for checked `.value()` access.
A parser may instead inspect `filters.from` with `std::get_if` after checking
that the optional is present. It then owns validation of the position kind,
its fields and the positive limit; an unsupported continuation must not
silently restart traversal.

## 13. Reusing declarations and engines

| Source shape | Declaration | Working example |
|---|---|---|
| Several catalogs share a profile | Derive from `DeclaredParser<T>` and give each catalog a stable ID and a `profile_id`. Each entry can bind the same getter type. | [Kitsu](../include/aniparse/parsers/kitsu/KitsuParser.hpp) |
| An image board uses an existing booru engine | Derive from `engines::DeclaredBooruParser<T>` and define `inline static constexpr engines::BooruSite site` in the class. Select the engine, routing domains, optional mirrors and credentials there. | [Danbooru](../include/aniparse/parsers/danbooru/DanbooruParser.hpp), [Gelbooru](../include/aniparse/parsers/gelbooru/GelbooruParser.hpp) |

The booru adapter exposes images through `make_images_getter()` and declares
zero content catalogs. Register either kind of parser with
`edit.add_parser(std::make_shared<T>())`.

When a behavior class supplies static defaults, `make_profile_decl<T>()` and
`make_catalog_decl<T>()` use them as written. To change just the selected
fields, use `update_profile_decl<T>({...})` or `update_catalog_decl<T>({...})`.
For a replacement list of domains or mirrors, give its entries static storage.
See the [core declaration examples](../libaniparse/docs/parser-declarations.md).
