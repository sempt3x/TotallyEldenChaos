#pragma once

#include <nlohmann/json.hpp>

namespace Chaos::JsonFile
{
	// Reads a JSON file that may contain // and /* */ comments and trailing commas (offsets.json, teleports.json
	// are meant to be edited by hand). Returns nullopt and fills a_error if the file is missing or invalid.
	[[nodiscard]] std::optional<nlohmann::json> Load(const std::filesystem::path& a_path, std::string& a_error);

	// Removes comments and trailing commas; strings are left untouched.
	[[nodiscard]] std::string Clean(std::string_view a_text);

	// "0x1C", "1C" (with a_hexDefault), "28", "-82" -> number
	[[nodiscard]] std::optional<std::int64_t> ParseNumber(const nlohmann::json& a_value, bool a_hexDefault = false);
}
