#pragma once

#include "Runner.hpp"

namespace aniparse::parsers {

void register_public_contract_sources(ParserStore& store, std::vector<contract_tests::Sample>& samples);

} // namespace aniparse::parsers
