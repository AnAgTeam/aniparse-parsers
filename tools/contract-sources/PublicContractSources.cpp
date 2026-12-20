#include "PublicContractSources.hpp"

#include <aniparse/parsers/DefaultParsers.hpp>

namespace aniparse::parsers {

void register_public_contract_sources(ParserStore& store, std::vector<contract_tests::Sample>& samples) {
    emplace_default_parsers(store);
    const contract_tests::Sample sources[] = {
        {"AniList", "main", "5114", MediaKind::Anime, "5114", "Fullmetal Alchemist"},
        {"Kitsu", "anime", "1", MediaKind::Anime, "1", "Cowboy Bebop"},
    };
    samples.insert(samples.end(), std::begin(sources), std::end(sources));
}

} // namespace aniparse::parsers
