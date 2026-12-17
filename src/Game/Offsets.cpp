#include "Game/Offsets.h"

#include "Game/JsonFile.h"
#include "Game/Memory.h"
#include "Paths.h"

namespace Chaos::Offsets
{
	namespace
	{
		struct PatternState
		{
			PatternDef                    def;
			std::optional<std::uintptr_t> address;
			std::string                   message;
		};

		struct Store
		{
			std::vector<std::string>                                   testedVersions;
			std::string                                                validityPointer;
			std::map<std::string, PatternState, std::less<>>           patterns;
			std::map<std::string, PointerDef, std::less<>>             pointers;
			std::map<std::string, PatchDef, std::less<>>               patches;
			std::map<std::string, ParamPatchDef, std::less<>>          paramPatches;
		};

		Store&      g_store = *new Store{};  // never destroyed: effects may still read it while the process exits
		std::mutex  g_scanLock;

		// ------------------------------------------------------------------ AOB patterns

		struct Aob
		{
			std::vector<std::uint8_t> bytes;
			std::vector<bool>         fixed;
		};

		std::optional<Aob> ParseAob(std::string_view a_text, std::string& a_error)
		{
			Aob         result;
			std::string token;
			const auto  flush = [&]() -> bool {
                if (token.empty()) {
                    return true;
                }
                if (token == "?" || token == "??") {
                    result.bytes.push_back(0);
                    result.fixed.push_back(false);
                } else if (token.size() == 2 && std::isxdigit(static_cast<unsigned char>(token[0])) && std::isxdigit(static_cast<unsigned char>(token[1]))) {
                    result.bytes.push_back(static_cast<std::uint8_t>(std::stoul(token, nullptr, 16)));
                    result.fixed.push_back(true);
                } else {
                    a_error = std::format("invalid byte '{}'", token);
                    return false;
                }
                token.clear();
                return true;
			};
			for (const char c : a_text) {
				if (std::isspace(static_cast<unsigned char>(c))) {
					if (!flush()) {
						return std::nullopt;
					}
				} else {
					token += c;
				}
			}
			if (!flush()) {
				return std::nullopt;
			}
			if (result.bytes.empty() || std::ranges::none_of(result.fixed, std::identity{})) {
				a_error = "pattern has no fixed bytes";
				return std::nullopt;
			}
			return result;
		}

		// position of the first match at or after a_start, or -1
		std::int64_t FindFirst(std::span<const std::uint8_t> a_buffer, const Aob& a_aob, std::size_t a_start = 0)
		{
			const std::size_t length = a_aob.bytes.size();
			if (a_buffer.size() < length) {
				return -1;
			}
			// anchor on the first fixed byte, find candidates with memchr
			std::size_t anchor = 0;
			while (!a_aob.fixed[anchor]) {
				++anchor;
			}
			const std::uint8_t anchorByte = a_aob.bytes[anchor];
			const std::size_t  last = a_buffer.size() - length;
			std::size_t        pos = a_start;
			while (pos <= last) {
				const auto* found = static_cast<const std::uint8_t*>(
					std::memchr(a_buffer.data() + pos + anchor, anchorByte, last - pos + 1));
				if (!found) {
					return -1;
				}
				const std::size_t start = static_cast<std::size_t>(found - a_buffer.data()) - anchor;
				bool              match = true;
				for (std::size_t i = 0; i < length; ++i) {
					if (a_aob.fixed[i] && a_buffer[start + i] != a_aob.bytes[i]) {
						match = false;
						break;
					}
				}
				if (match) {
					return static_cast<std::int64_t>(start);
				}
				pos = start + 1;
			}
			return -1;
		}

		// A copy of .text: unreadable pages (protected by the game's anti-tamper code) become zeros instead of
		// crashing the scan.
		std::vector<std::uint8_t> SnapshotText(std::size_t& a_missing)
		{
			const auto&               module = Mem::GameModule();
			std::vector<std::uint8_t> buffer(module.textSize);
			constexpr std::size_t     kPage = 0x1000;
			a_missing = 0;
			for (std::size_t offset = 0; offset < module.textSize; offset += kPage) {
				const auto size = std::min(kPage, module.textSize - offset);
				if (!Mem::ReadRaw(module.textStart + offset, buffer.data() + offset, size)) {
					std::memset(buffer.data() + offset, 0, size);
					a_missing += size;
				}
			}
			return buffer;
		}

		bool Resolve(std::span<const std::uint8_t> a_buffer, std::uintptr_t a_bufferBase, std::size_t a_hit, const PatternDef& a_def,
			std::uintptr_t& a_address, std::string& a_error)
		{
			const auto hitAddress = a_bufferBase + a_hit;
			if (a_def.resolve == ResolveKind::kDirect) {
				a_address = hitAddress + a_def.offsetPosition + a_def.additionalOffset;
				return true;
			}

			const auto dispIndex = static_cast<std::int64_t>(a_hit) + a_def.offsetPosition;
			if (a_def.offsetPosition < 0 || dispIndex + 4 > static_cast<std::int64_t>(a_buffer.size())) {
				a_error = std::format("offsetPosition {} is outside the code", a_def.offsetPosition);
				return false;
			}
			const auto at = [&](std::int64_t i) { return a_buffer[static_cast<std::size_t>(i)]; };
			if (a_def.resolve == ResolveKind::kCallRel32 && (dispIndex < 1 || at(dispIndex - 1) != 0xE8)) {
				a_error = "no call (E8) before the displacement";
				return false;
			}
			if (a_def.resolve == ResolveKind::kJmpRel32) {
				const bool isJmp = dispIndex >= 1 && at(dispIndex - 1) == 0xE9;
				const bool isJcc = dispIndex >= 2 && at(dispIndex - 2) == 0x0F && (at(dispIndex - 1) & 0xF0) == 0x80;
				if (!isJmp && !isJcc) {
					a_error = "no jmp (E9) or jcc (0F 8x) before the displacement";
					return false;
				}
			}

			std::int64_t next = dispIndex + 4;
			if (a_def.instructionLength > 0) {
				next = static_cast<std::int64_t>(a_hit) + a_def.instructionOffset + a_def.instructionLength;
				if (next < dispIndex + 4) {
					a_error = "instructionLength is shorter than offsetPosition + 4";
					return false;
				}
			}
			std::int32_t displacement = 0;
			std::memcpy(&displacement, a_buffer.data() + dispIndex, sizeof(displacement));
			a_address = a_bufferBase + static_cast<std::uintptr_t>(next + displacement + a_def.additionalOffset);
			return true;
		}

		// ------------------------------------------------------------------ CE address expressions

		class ExpressionParser
		{
		public:
			explicit ExpressionParser(std::string_view a_text)
			{
				for (const char c : a_text) {
					if (!std::isspace(static_cast<unsigned char>(c))) {
						_text += c;
					}
				}
			}

			bool Parse(PointerDef& a_out, std::string& a_error)
			{
				if (!ParseTerm(a_out, a_error)) {
					return false;
				}
				if (_pos != _text.size()) {
					a_error = std::format("unexpected '{}' at position {}", _text[_pos], _pos + 1);
					return false;
				}
				return true;
			}

		private:
			bool ParseTerm(PointerDef& a_out, std::string& a_error)
			{
				if (_pos < _text.size() && _text[_pos] == '[') {
					++_pos;
					if (!ParseTerm(a_out, a_error)) {
						return false;
					}
					if (_pos >= _text.size() || _text[_pos] != ']') {
						a_error = "missing ']'";
						return false;
					}
					++_pos;
					std::int64_t offset = 0;
					if (!ParseOffsets(offset, a_error)) {
						return false;
					}
					a_out.offsets.push_back(offset);
					return true;
				}

				const auto start = _pos;
				while (_pos < _text.size() && (std::isalnum(static_cast<unsigned char>(_text[_pos])) || _text[_pos] == '_' || _text[_pos] == '.')) {
					++_pos;
				}
				if (start == _pos) {
					a_error = "expected a pattern name or '['";
					return false;
				}
				a_out.base = _text.substr(start, _pos - start);
				return ParseOffsets(a_out.baseOffset, a_error);
			}

			// "+10EF8-8+#16" -> sum (hex by default like Cheat Engine, '#' = decimal)
			bool ParseOffsets(std::int64_t& a_sum, std::string& a_error)
			{
				while (_pos < _text.size() && (_text[_pos] == '+' || _text[_pos] == '-')) {
					const bool negative = _text[_pos] == '-';
					++_pos;
					int base = 16;
					if (_pos < _text.size() && _text[_pos] == '#') {
						base = 10;
						++_pos;
					} else if (_text.compare(_pos, 2, "0x") == 0 || _text.compare(_pos, 2, "0X") == 0) {
						_pos += 2;
					}
					const auto   start = _pos;
					std::int64_t value = 0;
					const auto [end, error] = std::from_chars(_text.data() + _pos, _text.data() + _text.size(), value, base);
					if (error != std::errc{} || end == _text.data() + start) {
						a_error = std::format("invalid number at position {}", start + 1);
						return false;
					}
					_pos = static_cast<std::size_t>(end - _text.data());
					a_sum += negative ? -value : value;
				}
				return true;
			}

			std::string _text;
			std::size_t _pos{ 0 };
		};

		std::vector<std::int16_t> ParseMaskedBytes(std::string_view a_text, std::string& a_error)
		{
			std::vector<std::int16_t> result;
			if (const auto aob = ParseAob(a_text, a_error)) {
				for (std::size_t i = 0; i < aob->bytes.size(); ++i) {
					result.push_back(aob->fixed[i] ? static_cast<std::int16_t>(aob->bytes[i]) : std::int16_t{ -1 });
				}
			}
			return result;
		}

		std::string Str(const nlohmann::json& a_object, const char* a_key)
		{
			const auto it = a_object.find(a_key);
			return it != a_object.end() && it->is_string() ? it->get<std::string>() : std::string{};
		}

		int Int(const nlohmann::json& a_object, const char* a_key)
		{
			const auto it = a_object.find(a_key);
			if (it == a_object.end()) {
				return 0;
			}
			return static_cast<int>(JsonFile::ParseNumber(*it).value_or(0));
		}

		std::optional<FieldType> ParseFieldType(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (a_text == "byte" || a_text == "uint8" || a_text == "u8") return FieldType::kByte;
			if (a_text == "int16" || a_text == "short" || a_text == "s16") return FieldType::kInt16;
			if (a_text == "uint16" || a_text == "ushort" || a_text == "u16") return FieldType::kUInt16;
			if (a_text == "int32" || a_text == "int" || a_text == "s32") return FieldType::kInt32;
			if (a_text == "uint32" || a_text == "uint" || a_text == "u32") return FieldType::kUInt32;
			if (a_text == "float" || a_text == "f32") return FieldType::kFloat;
			if (a_text == "bit") return FieldType::kBit;
			return std::nullopt;
		}
	}

	bool Load(std::string& a_error)
	{
		const auto json = JsonFile::Load(Paths::OffsetsFile(), a_error);
		if (!json || !json->is_object()) {
			if (a_error.empty()) {
				a_error = "offsets.json: not a JSON object";
			}
			return false;
		}

		Store store;
		if (const auto it = json->find("testedGameVersions"); it != json->end() && it->is_array()) {
			for (const auto& v : *it) {
				if (v.is_string()) {
					store.testedVersions.push_back(v.get<std::string>());
				}
			}
		}
		store.validityPointer = Str(*json, "playerValidityPointer");

		if (const auto it = json->find("patterns"); it != json->end() && it->is_object()) {
			for (const auto& [name, value] : it->items()) {
				if (!value.is_object() || (value.contains("optional") && !value["optional"].is_boolean())) {
					logger::warn("offsets.json: ignoring pattern '{}', expected an object with optional boolean 'optional'", name);
					continue;
				}
				PatternState state;
				state.def.name = name;
				state.def.pattern = Str(value, "pattern");
				state.def.offsetPosition = Int(value, "offsetPosition");
				state.def.instructionOffset = Int(value, "instructionOffset");
				state.def.instructionLength = Int(value, "instructionLength");
				state.def.additionalOffset = Int(value, "additionalOffset");
				state.def.optional = value.value("optional", false);
				state.def.description = Str(value, "description");
				auto kind = Str(value, "resolve");
				std::ranges::transform(kind, kind.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				state.def.resolve = kind == "callrel32" ? ResolveKind::kCallRel32 :
				                    kind == "jmprel32"  ? ResolveKind::kJmpRel32 :
				                    kind == "direct"    ? ResolveKind::kDirect :
				                                          ResolveKind::kRipRelative;
				store.patterns.emplace(name, std::move(state));
			}
		}

		if (const auto it = json->find("pointers"); it != json->end() && it->is_object()) {
			for (const auto& [name, value] : it->items()) {
				PointerDef def;
				def.name = name;
				if (const auto address = Str(value, "address"); !address.empty()) {
					ExpressionParser parser(address);
					if (!parser.Parse(def, def.error)) {
						def.error = std::format("address '{}': {}", address, def.error);
					}
				} else {
					def.base = Str(value, "base");
					if (const auto offsets = value.find("offsets"); offsets != value.end() && offsets->is_array()) {
						for (const auto& o : *offsets) {
							const auto number = JsonFile::ParseNumber(o, true);
							if (!number) {
								def.error = "offsets not filled in";
								break;
							}
							def.offsets.push_back(*number);
						}
					}
					if (def.base.empty()) {
						def.error = "no address";
					}
				}
				if (!def.error.empty()) {
					logger::warn("offsets.json: pointer '{}' unusable: {}", name, def.error);
				}
				store.pointers.emplace(name, std::move(def));
			}
		}

		if (const auto it = json->find("patches"); it != json->end() && it->is_object()) {
			for (const auto& [name, value] : it->items()) {
				PatchDef    def;
				std::string error;
				def.name = name;
				def.base = Str(value, "base");
				def.description = Str(value, "description");
				def.original = ParseMaskedBytes(Str(value, "originalBytes"), error);
				for (const auto b : ParseMaskedBytes(Str(value, "patchBytes"), error)) {
					if (b < 0) {
						error = "patchBytes must not contain wildcards";
						break;
					}
					def.patch.push_back(static_cast<std::uint8_t>(b));
				}
				if (!error.empty() || def.patch.empty() || def.original.size() != def.patch.size()) {
					logger::warn("offsets.json: patch '{}' unusable: {}", name, error.empty() ? "originalBytes and patchBytes differ in length" : error);
					continue;
				}
				store.patches.emplace(name, std::move(def));
			}
		}

		if (const auto it = json->find("paramPatches"); it != json->end() && it->is_object()) {
			for (const auto& [name, value] : it->items()) {
				ParamPatchDef def;
				def.name = name;
				def.base = Str(value, "base");
				def.param = Str(value, "param");
				def.description = Str(value, "description");
				bool valid = !def.param.empty();
				if (const auto rows = value.find("rows"); rows != value.end()) {
					if (!rows->is_array()) {
						logger::warn("offsets.json: ignoring param patch '{}', rows must be an array", name);
						continue;
					}
					for (const auto& r : *rows) {
						const auto id = JsonFile::ParseNumber(r);
						if (!id || *id < INT32_MIN || *id > INT32_MAX) {
							logger::warn("offsets.json: invalid row in param patch '{}'", name);
							valid = false;  // never turn a malformed selection into "all rows"
							break;
						}
						def.rows.push_back(static_cast<std::int32_t>(*id));
					}
				}
				if (const auto fields = value.find("fields"); fields != value.end() && fields->is_array()) {
					for (const auto& f : *fields) {
						ParamField field;
						field.name = Str(f, "name");
						const auto offset = f.contains("offset") ? JsonFile::ParseNumber(f["offset"]) : std::nullopt;
						const auto type = ParseFieldType(Str(f, "type"));
						const auto number = f.contains("value") ?
						                        (f["value"].is_number() ? std::optional<double>(f["value"].get<double>()) :
						                                                  [&]() -> std::optional<double> {
							                                                  try {
								                                                  return std::stod(f["value"].get<std::string>());
							                                                  } catch (...) {
								                                                  return std::nullopt;
							                                                  }
						                                                  }()) :
						                        std::nullopt;
						if (!offset || *offset < 0 || *offset >= 0x10000 || !type || !number || !std::isfinite(*number)) {
							logger::warn("offsets.json: param patch '{}': field '{}' is invalid", name, field.name);
							valid = false;
							break;
						}
						field.offset = static_cast<std::uint32_t>(*offset);
						field.type = *type;
						field.bit = std::clamp(Int(f, "bit"), 0, 7);
						field.value = *number;
						def.fields.push_back(std::move(field));
					}
				}
				if (valid && !def.fields.empty()) {
					store.paramPatches.emplace(name, std::move(def));
				}
			}
		}

		std::scoped_lock guard(g_scanLock);
		g_store = std::move(store);
		logger::info("offsets.json: {} patterns, {} pointers, {} patches, {} param patches", g_store.patterns.size(),
			g_store.pointers.size(), g_store.patches.size(), g_store.paramPatches.size());
		return true;
	}

	static int CountRequired()
	{
		return static_cast<int>(std::ranges::count_if(g_store.patterns, [](const auto& p) { return !p.second.def.optional; }));
	}

	int ResolvePatterns()
	{
		std::scoped_lock guard(g_scanLock);

		const bool pending = std::ranges::any_of(g_store.patterns, [](const auto& p) { return !p.second.address && !p.second.def.pattern.empty() && !p.second.def.optional; });
		if (!pending) {
			return ResolvedCount();
		}

		const auto& module = Mem::GameModule();
		std::size_t missing = 0;
		const auto  started = std::chrono::steady_clock::now();
		const auto  text = SnapshotText(missing);
		if (missing > 0) {
			logger::warn(".text: {} of {} bytes not readable", missing, text.size());
		}

		std::unordered_map<std::string, std::pair<std::int64_t, bool>> hits;  // pattern text -> first hit, ambiguous
		for (auto& [name, state] : g_store.patterns) {
			if (state.address) {
				continue;
			}
			if (state.def.pattern.empty()) {
				state.message = "not filled in";
				continue;
			}
			std::string error;
			const auto  aob = ParseAob(state.def.pattern, error);
			if (!aob) {
				state.message = std::format("invalid pattern: {}", error);
				logger::warn("Pattern '{}': {}", name, state.message);
				continue;
			}
			auto cached = hits.find(state.def.pattern);
			if (cached == hits.end()) {
				const auto hit = FindFirst(text, *aob);
				const bool ambiguous = hit >= 0 && FindFirst(text, *aob, static_cast<std::size_t>(hit) + 1) >= 0;
				cached = hits.emplace(state.def.pattern, std::pair{ hit, ambiguous }).first;
			}
			const auto [hit, ambiguous] = cached->second;
			if (hit < 0) {
				state.message = "no match (different game version?)";
				continue;
			}
			if (ambiguous && state.def.optional) {
				state.message = "several matches";
				continue;
			}
			std::uintptr_t address = 0;
			if (!Resolve(text, module.textStart, static_cast<std::size_t>(hit), state.def, address, error)) {
				state.message = error;
				logger::warn("Pattern '{}': {}", name, error);
				continue;
			}
			state.address = address;
			state.message = ambiguous ? "several matches, using the first" : "";
			logger::info("Pattern '{}' -> eldenring.exe+{:X}{}", name, address - module.base, ambiguous ? " (several matches, using the first)" : "");
		}

		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
		const int  resolved = ResolvedCount();
		logger::info("Patterns resolved: {}/{} ({} ms)", resolved, CountRequired(), ms);
		for (const auto& [name, state] : g_store.patterns) {
			if (state.def.optional && !state.address) {
				logger::info("Optional pattern '{}' not found ({})", name, state.message);
			}
		}
		return resolved;
	}

	int PatternCount()
	{
		std::scoped_lock guard(g_scanLock);
		return CountRequired();
	}

	int ResolvedCount()
	{
		int count = 0;
		for (const auto& [name, state] : g_store.patterns) {
			count += state.address && !state.def.optional ? 1 : 0;
		}
		return count;
	}

	std::vector<std::string> MissingPatterns()
	{
		std::scoped_lock         guard(g_scanLock);
		std::vector<std::string> result;
		for (const auto& [name, state] : g_store.patterns) {
			if (!state.address && !state.def.optional) {
				result.push_back(std::format("{} ({})", name, state.message));
			}
		}
		return result;
	}

	const std::vector<std::string>& TestedGameVersions() { return g_store.testedVersions; }
	const std::string&              PlayerValidityPointer() { return g_store.validityPointer; }

	// Lookups below run without the lock: the maps are only replaced by Load() before the game is touched and
	// a pattern address is only ever set once.
	std::optional<std::uintptr_t> Pattern(std::string_view a_name)
	{
		const auto it = g_store.patterns.find(a_name);
		return it != g_store.patterns.end() ? it->second.address : std::nullopt;
	}

	bool HasPattern(std::string_view a_name) { return Pattern(a_name).has_value(); }

	std::optional<std::uintptr_t> Pointer(std::string_view a_name)
	{
		const auto it = g_store.pointers.find(a_name);
		if (it == g_store.pointers.end() || !it->second.error.empty()) {
			return std::nullopt;
		}
		const auto& def = it->second;
		const auto  base = Pattern(def.base);
		if (!base) {
			return std::nullopt;
		}
		std::uintptr_t address = *base + static_cast<std::uintptr_t>(def.baseOffset);
		for (const auto offset : def.offsets) {
			const auto next = Mem::ReadPointer(address);
			if (!next) {
				return std::nullopt;
			}
			address = *next + static_cast<std::uintptr_t>(offset);
		}
		return Mem::IsValidPointer(address) ? std::optional(address) : std::nullopt;
	}

	bool HasPointer(std::string_view a_name)
	{
		const auto it = g_store.pointers.find(a_name);
		return it != g_store.pointers.end() && it->second.error.empty() && HasPattern(it->second.base);
	}

	const PatchDef* Patch(std::string_view a_name)
	{
		const auto it = g_store.patches.find(a_name);
		return it != g_store.patches.end() ? &it->second : nullptr;
	}

	const ParamPatchDef* ParamPatch(std::string_view a_name)
	{
		const auto it = g_store.paramPatches.find(a_name);
		return it != g_store.paramPatches.end() ? &it->second : nullptr;
	}
}
