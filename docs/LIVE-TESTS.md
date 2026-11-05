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
