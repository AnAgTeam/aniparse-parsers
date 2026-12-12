#include "aniparse/parsers/demo/DemoParser.hpp"

namespace aniparse::parsers::demo {
std::optional<std::string> DemoParser::suggest_catalog(const ParsedUrl& /*url*/) const {
	// Every URL under the demo domain addresses a manga — it is the only category
	// this source has.
	return std::string(DemoCatalogGetter::declaration.id);
}

} // namespace aniparse::parsers::demo
