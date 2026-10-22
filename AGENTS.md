# Parser development notes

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
