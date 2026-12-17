#include "Game/JsonFile.h"

#include "Paths.h"

#include <fstream>
#include <sstream>

namespace Chaos::JsonFile
{
	std::string Clean(std::string_view a_text)
	{
		std::string out;
		out.reserve(a_text.size());

		// pass 1: comments
		bool inString = false;
		for (std::size_t i = 0; i < a_text.size(); ++i) {
			const char c = a_text[i];
			if (inString) {
				out += c;
				if (c == '\\' && i + 1 < a_text.size()) {
					out += a_text[++i];
				} else if (c == '"') {
					inString = false;
				}
				continue;
			}
			if (c == '"') {
				inString = true;
				out += c;
			} else if (c == '/' && i + 1 < a_text.size() && a_text[i + 1] == '/') {
				while (i < a_text.size() && a_text[i] != '\n') {
					++i;
				}
				out += '\n';
			} else if (c == '/' && i + 1 < a_text.size() && a_text[i + 1] == '*') {
				i += 2;
				while (i + 1 < a_text.size() && !(a_text[i] == '*' && a_text[i + 1] == '/')) {
					out += a_text[i] == '\n' ? '\n' : ' ';  // keep line numbers for error messages
					++i;
				}
				++i;
			} else {
				out += c;
			}
		}

		// pass 2: trailing commas ("[1, 2, ]", "{ "a": 1, }")
		std::string result;
		result.reserve(out.size());
		inString = false;
		for (std::size_t i = 0; i < out.size(); ++i) {
			const char c = out[i];
			if (inString) {
				result += c;
				if (c == '\\' && i + 1 < out.size()) {
					result += out[++i];
				} else if (c == '"') {
					inString = false;
				}
				continue;
			}
			if (c == '"') {
				inString = true;
			} else if (c == ',') {
				std::size_t next = i + 1;
				while (next < out.size() && std::isspace(static_cast<unsigned char>(out[next]))) {
					++next;
				}
				if (next < out.size() && (out[next] == ']' || out[next] == '}')) {
					continue;
				}
			}
			result += c;
		}
		return result;
	}

	std::optional<nlohmann::json> Load(const std::filesystem::path& a_path, std::string& a_error)
	{
		std::ifstream file(a_path, std::ios::binary);
		if (!file) {
			a_error = std::format("{} not found", Paths::ToUtf8(a_path));
			return std::nullopt;
		}
		std::stringstream buffer;
		buffer << file.rdbuf();
		auto text = buffer.str();
		if (text.starts_with("\xEF\xBB\xBF")) {
			text.erase(0, 3);
		}
		try {
			return nlohmann::json::parse(Clean(text));
		} catch (const std::exception& e) {
			a_error = std::format("{}: {}", Paths::ToUtf8(a_path.filename()), e.what());
			return std::nullopt;
		}
	}

	std::optional<std::int64_t> ParseNumber(const nlohmann::json& a_value, bool a_hexDefault)
	{
		if (a_value.is_number_unsigned() && a_value.get<std::uint64_t>() > INT64_MAX) {
			return std::nullopt;
		}
		if (a_value.is_number_integer()) {
			return a_value.get<std::int64_t>();
		}
		if (a_value.is_number()) {
			const auto number = a_value.get<double>();
			if (!std::isfinite(number) || std::trunc(number) != number || number < -0x1p63 || number >= 0x1p63) {
				return std::nullopt;
			}
			return static_cast<std::int64_t>(number);
		}
		if (!a_value.is_string()) {
			return std::nullopt;
		}
		std::string text = a_value.get<std::string>();
		std::erase_if(text, [](unsigned char c) { return std::isspace(c) || c == '_'; });
		if (text.empty()) {
			return std::nullopt;
		}
		bool negative = false;
		if (text[0] == '-' || text[0] == '+') {
			negative = text[0] == '-';
			text.erase(0, 1);
		}
		int base = a_hexDefault ? 16 : 10;
		if (text.starts_with("0x") || text.starts_with("0X")) {
			base = 16;
			text.erase(0, 2);
		} else if (text.starts_with('#')) {
			base = 10;
			text.erase(0, 1);
		}
		std::int64_t value = 0;
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
		if (error != std::errc{} || end != text.data() + text.size() || value < 0) {
			return std::nullopt;
		}
		return negative ? -value : value;
	}
}
