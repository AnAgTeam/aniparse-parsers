# Fixture and live parser tests

Normal CTest runs use fixtures. Network checks are separate
`LIVE_CORO_TEST_CASE` cases and are skipped unless `ANIPARSE_TEST_LIVE` is
nonempty and different from `0`. Enabling it adds network checks; it never
changes the responses used by fixture tests.

Select a source by its parser-ID tag. Catch2 tags are case-insensitive:

```sh
./aniparse-parsers-tests '[Danbooru]'
ANIPARSE_TEST_LIVE=1 ./aniparse-parsers-tests '[Danbooru]'
ANIPARSE_TEST_LIVE=1 ./aniparse-parsers-tests '[Danbooru][network]'
```

The first runs fixtures and reports network cases as skipped. The second runs
both. The third runs network cases only. Selecting only disabled network cases
produces Catch2's all-skipped exit status (4); ordinary fixture suites still pass.

`LiveTest.hpp` gates tests before creating their coroutine. `LiveClient.hpp`
creates a fresh real HTTP client with certificate verification, a 20-second
request deadline, no transport retries, and no disk response cache. It supports
the configured curl or NSURLSession backend. Enabling live checks without a
backend is an error, not a successful skip.

Danbooru search/autocomplete and Gelbooru autocomplete reuse the same contract
assertions as their fixture cases. Gelbooru search needs credentials and is not
included in the anonymous live checks. A nonzero live-test result is diagnostic:
HTTP failures, changed layouts, empty responses and timeouts remain failures.

These commands can also run inside a manually dispatched GitHub Actions job;
the existing CI remains offline. No manual network workflow is installed here.

AniList and Kitsu metadata checks use `[AniList][metadata][network]` and
`[Kitsu][metadata][network]`. They fetch an anime, follow a source-declared manga
relation, restore its handle and load that manga from the same source. AniList
also checks a mixed text search. These checks use the same fresh transport and
explicit opt-in as the image-source checks above.

## JSON validation builds

From the repository root, configure a separate build with the same toolchain and
HTTP backend options as your normal build, adding:

```sh
cmake -S . -B build-json-checks \
  -DANIPARSE_PARSERS_BUILD_TESTS=ON \
  -DANIPARSE_PARSERS_BUILD_EXAMPLES=OFF \
  -DANIPARSE_JSON_DIAGNOSTICS=ON \
  -DANIPARSE_JSON_STRICT=ON
cmake --build build-json-checks --target aniparse-parsers-tests
ctest --test-dir build-json-checks -R '^aniparse-parsers-tests$' --output-on-failure
```

These are the defaults for a fresh parser-test build. The two independent options
select `Strict + Diagnostics` for default `decode`/`decode_response` calls inside
the parser library, including getter tests. Rebuild the core, parsers and tests
together; macros defined only on a test executable cannot change a precompiled
parser. In composition builds set the policy before adding the shared core.
Explicit and cached choices take precedence over test defaults. Set
`ANIPARSE_JSON_STRICT=OFF` to test production tolerance with diagnostics enabled.
The options are independent of Debug/Release and do not enable network tests.
Live checks remain an explicit opt-in through
`ANIPARSE_TEST_LIVE`, using the executable from this build.

Malformed `Tolerant<T>` values fail here, while missing/null values still pass.
Assert important fixture fields explicitly to detect disappeared metadata. Test
both production tolerance and strict failures for deliberately malformed input;
pure conversion tests can pass `json::Diagnostics{}` for production behavior, or
`nullptr` for tolerance without diagnostics. See the [JSON guide](../libaniparse/docs/json-models.md) for
context forwarding, field semantics and diagnostic examples.
