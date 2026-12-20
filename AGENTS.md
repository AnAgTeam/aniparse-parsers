# Parser development notes

[Writing a parser](docs/WRITING-A-PARSER.md) opens with shared rules and a
task-based contents table. For a focused change, follow the matching link.
When changing a shared contract, read its full section, including the caller
and ownership requirements, before editing.

- `MangaInfo::id` and `AnimeInfo::id` are opaque string keys. Choose the most
  stable source identity available: preserve numeric IDs as decimal text, prefer
  immutable keys over title-derived slugs, and use a slug when it is the source's
  identity. Exclude mirror hosts and mutable URL decoration; never hash a slug
  just to fit a number. Keep listing and detail keys consistent. Consumers must
  not infer order from an ID. IDs are qualified by parser, catalog and media kind.
- Getter serialization is a durable, parser-owned contract. Keep accepting every
  previously emitted format in `from_serialized()`. When necessary, version the
  payload in `SerializedGetterData::params`, treat an absent version as legacy,
  and migrate known formats into the current getter representation. Reject
  unsupported versions; never guess identity. The restored getter serializes the
  current format, which the consumer must explicitly save. Version the identity
  format independently of parser releases and metadata revisions.

- Parsers must not set browser-impersonating `User-Agent` values in profile defaults,
  API requests, getters, or resource/playback headers. The consumer owns its
  application or browser identity and supplies it through
  `HttpClientConfig::request_defaults.headers` (or its own profile settings).
  A source-specific client/protocol UA or a descriptive API-required UA is allowed;
  document the source requirement beside it. An absent-UA rejection alone does
  not justify choosing a browser UA in the parser. For browser-bound login sessions,
  the consumer must keep its login and request UA consistent. Do not add runtime
  filtering of consumer-provided browser UAs.

- Decode JSON responses into source-local models with `decode_response<Model>`;
  mapping functions consume those models. Use `std::optional<T>` for absent/null
  fields and `Tolerant<T>` only where malformed metadata may be discarded. Keep
  the default build context (diagnostics by default, plus strictness in fresh
  test builds), and forward the full context from custom
  `tag_invoke` converters to nested conversions. See the
  [JSON model guide](https://github.com/AnAgTeam/aniparse/blob/nightly/docs/json-models.md) and
  [validation builds](docs/LIVE-TESTS.md#json-validation-builds).
