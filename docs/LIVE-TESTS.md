# Fixture and live parser tests

CTest runs offline fixtures. Build the online runner explicitly to exercise a
registered parser against its live source:

```sh
cmake --build build --target aniparse-parsers-live
./build/aniparse-parsers-live --list-sources
./build/aniparse-parsers-live --parser Kitsu --catalog anime '[metadata]'
./build/aniparse-parsers-live --parser Danbooru --query 'cirno rating:general' '[search]'
```

With a single catalog, `--catalog` can be omitted. `--query` overrides the
default search text and `--url` opens a title or image container. Catch2 tags
select common scenarios, for example `[pagination]`, `[chapters]`, or
`[episodes]`. Use `--list-tests` to see the available scenarios.

A live scenario creates a fresh HTTP client with TLS verification, a 20-second
request deadline and no transport retries. It uses the configured curl or
NSURLSession backend and compiled profile defaults. Credential-dependent
operations will report source errors when run without authentication.

## Run from GitHub Actions

Open **Actions → Live parser tests → Run workflow** and select a branch. Enter
the registered `parser` ID and, if it has multiple catalogs, the `catalog` ID
(for example `Kitsu` and `anime`). The workflow runs the applicable scenarios.
It uses `ANIPARSE_CORE_REF` when configured and `nightly` otherwise.

The workflow caches the Windows executable and its runtime DLLs by the Git
trees of the parsers and core, including their submodule pins. Changing the
parser or catalog reuses an exact cached build when available. Live checks run
on every invocation, and the build is saved before they start.

## JSON validation builds

From the repository root, configure a separate build with the same toolchain and
HTTP backend options as your normal build, adding:

```sh
cmake -S . -B build-json-checks \
  -DANIPARSE_CORE_SOURCE_DIR=/path/to/libaniparse \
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
Build `aniparse-parsers-live` separately from the same configuration to
diagnose live responses.

Malformed `Tolerant<T>` values fail here, while missing/null values still pass.
Assert important fixture fields explicitly to detect disappeared metadata. Test
both production tolerance and strict failures for deliberately malformed input;
pure conversion tests can pass `json::Diagnostics{}` for production behavior, or
`nullptr` for tolerance without diagnostics. See the [JSON guide](https://github.com/AnAgTeam/aniparse/blob/nightly/docs/json-models.md) for
context forwarding, field semantics and diagnostic examples.
