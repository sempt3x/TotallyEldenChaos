#include "Game/Patches.h"

#include "Game/Memory.h"
#include "Game/Offsets.h"

namespace Chaos::Patches
{
	namespace
	{
		struct SavedBytes
		{
			std::uintptr_t            address{ 0 };
			std::vector<std::uint8_t> bytes;
			bool                      code{ false };
		};

		struct AppliedPatch
		{
			std::vector<SavedBytes> saved;
			std::set<Owner>         owners;
		};

		std::mutex                                     g_lock;
		std::map<std::string, AppliedPatch, std::less<>> g_applied;

		// ------------------------------------------------------------------ param tables

		std::optional<std::wstring> ReadParamName(std::uintptr_t a_entry)
		{
			const auto length = Mem::Read<std::int32_t>(a_entry + 0x28);
			if (!length || *length <= 0 || *length > 128) {
				return std::nullopt;
			}
			std::uintptr_t text = a_entry + 0x18;
			if (*length > 7) {  // longer names live on the heap, short ones inline (small string optimisation)
				const auto pointer = Mem::ReadPointer(a_entry + 0x18);
				if (!pointer) {
					return std::nullopt;
				}
				text = *pointer;
			}
			std::wstring name(static_cast<std::size_t>(*length), L'\0');
			if (!Mem::ReadRaw(text, name.data(), name.size() * sizeof(wchar_t))) {
				return std::nullopt;
			}
			return name;
		}

		// start of the param file in memory (header, row table, rows)
		std::optional<std::uintptr_t> FindParamData(const std::string& a_base, std::string_view a_param, std::string& a_error)
		{
			const auto global = Offsets::Pattern(a_base);
			if (!global) {
				a_error = std::format("pattern '{}' not found", a_base);
				return std::nullopt;
			}
			const auto regulation = Mem::ReadPointer(*global);
			if (!regulation) {
				a_error = "CSRegulationManager not ready";
				return std::nullopt;
			}
			const auto first = Mem::ReadPointer(*regulation + 0x18);
			const auto last = Mem::ReadPointer(*regulation + 0x20);
			if (!first || !last || *last <= *first) {
				a_error = "param list not readable";
				return std::nullopt;
			}
			const std::wstring wanted(a_param.begin(), a_param.end());
			const auto         count = std::min<std::uintptr_t>((*last - *first) / 8, 4096);
			for (std::uintptr_t i = 0; i < count; ++i) {
				const auto entry = Mem::ReadPointer(*first + i * 8);
				if (!entry) {
					continue;
				}
				const auto name = ReadParamName(*entry);
				if (!name || *name != wanted) {
					continue;
				}
				const auto holder = Mem::ReadPointer(*entry + 0x80);
				const auto data = holder ? Mem::ReadPointer(*holder + 0x80) : std::nullopt;
				if (!data) {
					a_error = std::format("{}: data not readable", std::string(a_param));
					return std::nullopt;
				}
				return data;
			}
			a_error = std::format("param '{}' not found", std::string(a_param));
			return std::nullopt;
		}

		std::size_t FieldSize(Offsets::FieldType a_type)
		{
			switch (a_type) {
			case Offsets::FieldType::kByte:
			case Offsets::FieldType::kBit:
				return 1;
			case Offsets::FieldType::kInt16:
			case Offsets::FieldType::kUInt16:
				return 2;
			default:
				return 4;
			}
		}

		bool WriteField(std::uintptr_t a_row, const Offsets::ParamField& a_field)
		{
			const auto address = a_row + a_field.offset;
			switch (a_field.type) {
			case Offsets::FieldType::kByte:
				return Mem::Write<std::uint8_t>(address, static_cast<std::uint8_t>(a_field.value));
			case Offsets::FieldType::kInt16:
				return Mem::Write<std::int16_t>(address, static_cast<std::int16_t>(a_field.value));
			case Offsets::FieldType::kUInt16:
				return Mem::Write<std::uint16_t>(address, static_cast<std::uint16_t>(a_field.value));
			case Offsets::FieldType::kInt32:
				return Mem::Write<std::int32_t>(address, static_cast<std::int32_t>(a_field.value));
			case Offsets::FieldType::kUInt32:
				return Mem::Write<std::uint32_t>(address, static_cast<std::uint32_t>(a_field.value));
			case Offsets::FieldType::kFloat:
				return Mem::Write<float>(address, static_cast<float>(a_field.value));
			case Offsets::FieldType::kBit:
				{
					const auto current = Mem::Read<std::uint8_t>(address);
					if (!current) {
						return false;
					}
					const auto mask = static_cast<std::uint8_t>(1u << a_field.bit);
					const auto next = a_field.value != 0.0 ? static_cast<std::uint8_t>(*current | mask) : static_cast<std::uint8_t>(*current & ~mask);
					return Mem::Write<std::uint8_t>(address, next);
				}
			}
			return false;
		}

		bool ApplyParam(const Offsets::ParamPatchDef& a_def, std::vector<SavedBytes>& a_saved, std::string& a_error)
		{
			const auto data = FindParamData(a_def.base, a_def.param, a_error);
			if (!data) {
				return false;
			}
			const auto rowCount = Mem::Read<std::uint16_t>(*data + 0x0A);
			if (!rowCount || *rowCount == 0) {
				a_error = std::format("{}: no rows", a_def.param);
				return false;
			}
			const std::unordered_set<std::int32_t> wanted(a_def.rows.begin(), a_def.rows.end());
			int                                    patched = 0;
			for (std::uint32_t r = 0; r < *rowCount; ++r) {
				const auto info = *data + 0x40 + 0x18ull * r;
				const auto id = Mem::Read<std::int32_t>(info);
				const auto offset = Mem::Read<std::int64_t>(info + 8);
				if (!id || !offset || *offset <= 0 || *offset > 0x40000000) {
					continue;
				}
				if (!wanted.empty() && !wanted.contains(*id)) {
					continue;
				}
				const auto row = *data + static_cast<std::uintptr_t>(*offset);
				for (const auto& field : a_def.fields) {
					SavedBytes saved{ row + field.offset, std::vector<std::uint8_t>(FieldSize(field.type)), false };
					if (!Mem::ReadRaw(saved.address, saved.bytes.data(), saved.bytes.size())) {
						continue;
					}
					if (WriteField(row, field)) {
						a_saved.push_back(std::move(saved));
					}
				}
				++patched;
			}
			if (patched == 0) {
				a_error = std::format("{}: none of the rows found", a_def.param);
				return false;
			}
			return true;
		}

		bool ApplyCode(const Offsets::PatchDef& a_def, std::vector<SavedBytes>& a_saved, std::string& a_error)
		{
			const auto address = Offsets::Pattern(a_def.base);
			if (!address) {
				a_error = std::format("pattern '{}' not found", a_def.base);
				return false;
			}
			std::vector<std::uint8_t> current(a_def.patch.size());
			if (!Mem::ReadRaw(*address, current.data(), current.size())) {
				a_error = "code not readable";
				return false;
			}
			bool matchesOriginal = true;
			for (std::size_t i = 0; i < current.size(); ++i) {
				if (a_def.original[i] >= 0 && current[i] != static_cast<std::uint8_t>(a_def.original[i])) {
					matchesOriginal = false;
					break;
				}
			}
			if (!matchesOriginal) {
				if (current == a_def.patch) {
					// already patched (by an earlier run that could not clean up): accept only if the original is
					// fully known, so Revert can put it back
					if (std::ranges::any_of(a_def.original, [](std::int16_t b) { return b < 0; })) {
						a_error = "already patched, original bytes unknown";
						return false;
					}
					std::vector<std::uint8_t> original;
					for (const auto b : a_def.original) {
						original.push_back(static_cast<std::uint8_t>(b));
					}
					a_saved.push_back({ *address, std::move(original), true });
					return true;
				}
				a_error = "bytes differ from originalBytes (different game version?)";
				return false;
			}
			if (!Mem::WriteProtected(*address, a_def.patch.data(), a_def.patch.size())) {
				a_error = "could not write the code";
				return false;
			}
			a_saved.push_back({ *address, std::move(current), true });
			return true;
		}

		void Restore(const std::vector<SavedBytes>& a_saved)
		{
			for (auto it = a_saved.rbegin(); it != a_saved.rend(); ++it) {
				if (it->code) {
					Mem::WriteProtected(it->address, it->bytes.data(), it->bytes.size());
				} else {
					Mem::WriteRaw(it->address, it->bytes.data(), it->bytes.size());
				}
			}
		}
	}

	bool CodeAvailable(std::string_view a_name)
	{
		const auto def = Offsets::Patch(a_name);
		return def && Offsets::HasPattern(def->base);
	}

	bool ParamAvailable(std::string_view a_name)
	{
		const auto def = Offsets::ParamPatch(a_name);
		return def && Offsets::HasPattern(def->base);
	}

	bool Apply(std::string_view a_name, Owner a_owner, std::string& a_error)
	{
		std::scoped_lock guard(g_lock);
		if (const auto it = g_applied.find(a_name); it != g_applied.end()) {
			it->second.owners.insert(a_owner);
			return true;
		}
		std::vector<SavedBytes> saved;
		bool                    ok = false;
		if (const auto code = Offsets::Patch(a_name)) {
			ok = ApplyCode(*code, saved, a_error);
		} else if (const auto param = Offsets::ParamPatch(a_name)) {
			ok = ApplyParam(*param, saved, a_error);
		} else {
			a_error = std::format("'{}' is not defined in offsets.json", std::string(a_name));
		}
		if (!ok) {
			Restore(saved);
			logger::warn("Patch '{}' failed: {}", a_name, a_error);
			return false;
		}
		logger::info("Patch '{}' applied ({} values)", a_name, saved.size());
		g_applied.emplace(std::string(a_name), AppliedPatch{ std::move(saved), { a_owner } });
		return true;
	}

	void Revert(std::string_view a_name, Owner a_owner)
	{
		std::scoped_lock guard(g_lock);
		const auto       it = g_applied.find(a_name);
		if (it == g_applied.end() || !it->second.owners.erase(a_owner) || !it->second.owners.empty()) {
			return;
		}
		Restore(it->second.saved);
		logger::info("Patch '{}' reverted", a_name);
		g_applied.erase(it);
	}

	bool IsApplied(std::string_view a_name)
	{
		std::scoped_lock guard(g_lock);
		return g_applied.contains(a_name);
	}

	std::optional<int> ReadParamInt16(std::string_view a_param, std::int32_t a_row, std::uint32_t a_offset)
	{
		std::string error;
		const auto  data = FindParamData("CSRegulationManager", a_param, error);
		const auto  rowCount = data ? Mem::Read<std::uint16_t>(*data + 0x0A) : std::nullopt;
		if (!rowCount) {
			return std::nullopt;
		}
		for (std::uint32_t r = 0; r < *rowCount; ++r) {
			const auto info = *data + 0x40 + 0x18ull * r;
			if (const auto id = Mem::Read<std::int32_t>(info); !id || *id != a_row) {
				continue;
			}
			const auto offset = Mem::Read<std::int64_t>(info + 8);
			if (!offset || *offset <= 0 || *offset > 0x40000000) {
				return std::nullopt;
			}
			const auto value = Mem::Read<std::int16_t>(*data + static_cast<std::uintptr_t>(*offset) + a_offset);
			return value ? std::optional<int>(*value) : std::nullopt;
		}
		return std::nullopt;
	}

	void RevertAll()
	{
		std::scoped_lock guard(g_lock);
		for (const auto& [name, patch] : g_applied) {
			Restore(patch.saved);
		}
		g_applied.clear();
	}
}
