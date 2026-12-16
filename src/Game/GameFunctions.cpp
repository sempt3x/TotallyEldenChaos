#include "Game/GameFunctions.h"

#include "Game/Memory.h"
#include "Game/Offsets.h"

#include <Windows.h>

namespace Chaos::Game
{
	namespace
	{
		constexpr int kInventoryCapacity = 2688;
		constexpr int kKeyItemCapacity = 384;
		constexpr int kEntrySize = 0x18;

		using WarpFn = void(__fastcall*)(std::uintptr_t a_imitation, std::uintptr_t a_proxy, std::uint64_t a_grace, std::uint64_t a_unused);
		using ItemGiveFn = void(__fastcall*)(std::uintptr_t a_manager, void* a_table, void* a_data, std::uint64_t a_unused);
		using SetEventFlagFn = void(__fastcall*)(std::uintptr_t a_manager, const std::uint32_t* a_flag, std::uint8_t a_on);
		using PlayAnimationFn = std::uint32_t(__fastcall*)(std::uintptr_t a_hkbCharacter, const wchar_t* a_event);

		// SEH guards: plain functions without C++ objects (MSVC cannot mix __try with unwinding)
		bool CallWarp(WarpFn a_fn, std::uintptr_t a_imitation, std::uintptr_t a_proxy, std::uint64_t a_grace) noexcept
		{
			__try {
				a_fn(a_imitation, a_proxy, a_grace, 0);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		bool CallItemGive(ItemGiveFn a_fn, std::uintptr_t a_manager, void* a_table, void* a_data) noexcept
		{
			__try {
				a_fn(a_manager, a_table, a_data, 0);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		bool CallSetEventFlag(SetEventFlagFn a_fn, std::uintptr_t a_manager, const std::uint32_t* a_flag, std::uint8_t a_on) noexcept
		{
			__try {
				a_fn(a_manager, a_flag, a_on);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		bool CallPlayAnimation(PlayAnimationFn a_fn, std::uintptr_t a_character, const wchar_t* a_event, std::uint32_t& a_result) noexcept
		{
			__try {
				a_result = a_fn(a_character, a_event);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		std::optional<std::uintptr_t> Chain(std::uintptr_t a_start, std::initializer_list<std::uintptr_t> a_offsets)
		{
			std::uintptr_t address = a_start;
			for (const auto offset : a_offsets) {
				const auto next = Mem::ReadPointer(address + offset);
				if (!next) {
					return std::nullopt;
				}
				address = *next;
			}
			return address;
		}

		struct InventoryList
		{
			std::uintptr_t list{ 0 };
			int            count{ 0 };
		};

		std::optional<InventoryList> GetInventoryList()
		{
			const auto global = Offsets::Pattern("GameDataMan");
			if (!global) {
				return std::nullopt;
			}
			// [[[GameDataMan]+8]+5D0]: inventory; +10 entry array, +18 entry count
			const auto inventory = Chain(*global, { 0x0, 0x8, 0x5D0 });
			if (!inventory) {
				return std::nullopt;
			}
			const auto list = Mem::ReadPointer(*inventory + 0x10);
			const auto count = Mem::Read<std::int32_t>(*inventory + 0x18);
			if (!list || !count || *count < 0 || *count > kInventoryCapacity) {
				return std::nullopt;
			}
			return InventoryList{ *list, *count };
		}

		std::optional<std::uintptr_t> TimeObject()
		{
			const auto global = Offsets::Pattern("WorldAreaTime");
			return global && PlayerLoaded() ? Mem::ReadPointer(*global) : std::nullopt;
		}

		// hours: bits 34-38, minutes: 39-44, seconds: 45-50
		constexpr std::uint64_t kTimeMask = (0x1Full << 34) | (0x3Full << 39) | (0x3Full << 45);

		TimeOfDay Decode(std::uint64_t a_packed)
		{
			return { static_cast<int>((a_packed >> 34) & 0x1F), static_cast<int>((a_packed >> 39) & 0x3F), static_cast<int>((a_packed >> 45) & 0x3F) };
		}

		std::uint64_t Encode(std::uint64_t a_packed, int a_hours, int a_minutes, int a_seconds)
		{
			return (a_packed & ~kTimeMask) | (static_cast<std::uint64_t>(a_hours) << 34) | (static_cast<std::uint64_t>(a_minutes) << 39) |
			       (static_cast<std::uint64_t>(a_seconds) << 45);
		}
	}

	bool PlayerLoaded()
	{
		const auto& name = Offsets::PlayerValidityPointer();
		const auto  address = Offsets::Pointer(name.empty() ? "PlayerIns"sv : std::string_view(name));
		// the player instance starts with its vtable: a pointer into eldenring.exe
		if (!address) {
			return false;
		}
		const auto vtable = Mem::Read<std::uintptr_t>(*address);
		const auto& module = Mem::GameModule();
		return vtable && *vtable >= module.base && *vtable < module.base + module.size;
	}

	bool CanWarp() { return Offsets::HasPattern("LuaWarp") && Offsets::HasPattern("CSLuaEventManager"); }

	bool WarpToGrace(std::uint32_t a_graceId)
	{
		if (a_graceId <= 1000 || !CanWarp() || !PlayerLoaded()) {
			return false;
		}
		const auto function = Offsets::Pattern("LuaWarp");
		const auto global = Offsets::Pattern("CSLuaEventManager");
		const auto manager = Mem::ReadPointer(*global);
		const auto proxy = manager ? Mem::ReadPointer(*manager + 0x08) : std::nullopt;
		const auto imitation = manager ? Mem::ReadPointer(*manager + 0x18) : std::nullopt;
		if (!proxy || !imitation) {
			return false;
		}
		const bool ok = CallWarp(reinterpret_cast<WarpFn>(*function), *imitation, *proxy, a_graceId - 1000ull);
		if (!ok) {
			logger::error("Warp to {} crashed inside the game function (caught)", a_graceId);
		}
		return ok;
	}

	bool CanReadInventory() { return Offsets::HasPattern("GameDataMan"); }

	std::vector<InventoryItem> Inventory()
	{
		std::vector<InventoryItem> result;
		const auto                 inventory = GetInventoryList();
		if (!inventory) {
			return result;
		}
		std::vector<std::uint8_t> buffer(static_cast<std::size_t>(kInventoryCapacity) * kEntrySize);
		if (!Mem::ReadRaw(inventory->list, buffer.data(), buffer.size())) {
			return result;
		}
		for (int i = 0; i < kInventoryCapacity && static_cast<int>(result.size()) < inventory->count; ++i) {
			std::uint32_t id = 0;
			std::int32_t  quantity = 0;
			std::memcpy(&id, buffer.data() + i * kEntrySize + 4, 4);
			std::memcpy(&quantity, buffer.data() + i * kEntrySize + 8, 4);
			if (id == 0 || id == 0xFFFFFFFF) {
				continue;
			}
			result.push_back({ i, id, quantity });
		}
		return result;
	}

	bool SetItemQuantity(const InventoryItem& a_item, std::int32_t a_quantity)
	{
		if (a_item.index < 0 || a_item.index >= kInventoryCapacity || a_quantity < 0) {
			return false;
		}
		const auto inventory = GetInventoryList();
		if (!inventory) {
			return false;
		}
		const auto entry = inventory->list + static_cast<std::uintptr_t>(a_item.index) * kEntrySize;
		const auto id = Mem::Read<std::uint32_t>(entry + 4);
		return id && *id == a_item.id && Mem::Write<std::int32_t>(entry + 8, a_quantity);
	}

	std::optional<bool> HasKeyItem(std::uint32_t a_id)
	{
		const auto global = Offsets::Pattern("GameDataMan");
		// same object as the inventory: +20 key item array, +28 entry count
		const auto inventory = global ? Chain(*global, { 0x0, 0x8, 0x5D0 }) : std::nullopt;
		const auto list = inventory ? Mem::ReadPointer(*inventory + 0x20) : std::nullopt;
		const auto count = inventory ? Mem::Read<std::int32_t>(*inventory + 0x28) : std::nullopt;
		if (!list || !count || *count < 0 || *count > kKeyItemCapacity) {
			return std::nullopt;
		}
		for (int i = 0, found = 0; i < kKeyItemCapacity && found < *count; ++i) {
			const auto id = Mem::Read<std::uint32_t>(*list + static_cast<std::uintptr_t>(i) * kEntrySize + 4);
			if (!id) {
				return std::nullopt;
			}
			if (*id == a_id) {
				return true;
			}
			found += *id != 0 && *id != 0xFFFFFFFF;
		}
		return false;
	}

	bool CanGiveItems() { return Offsets::HasPattern("ItemGiveFunc") && Offsets::HasPattern("MapItemMan"); }

	bool GiveItems(std::span<const ItemGrant> a_items)
	{
		if (!CanGiveItems() || !PlayerLoaded()) {
			return false;
		}
		constexpr std::size_t kBatch = 10;
		constexpr std::size_t kTable = 0x80;
		const auto            function = reinterpret_cast<ItemGiveFn>(*Offsets::Pattern("ItemGiveFunc"));
		const auto            global = *Offsets::Pattern("MapItemMan");

		for (std::size_t start = 0; start < a_items.size(); start += kBatch) {
			const auto manager = Mem::ReadPointer(global);
			if (!manager) {
				return false;
			}
			// data block: 0x80 bytes the function uses as scratch space, then the table
			// (int count, then {id, quantity, -1, -1} per item)
			alignas(16) std::array<std::uint8_t, kTable + 4 + 16 * kBatch> data{};
			const auto  count = std::min(kBatch, a_items.size() - start);
			const auto  count32 = static_cast<std::int32_t>(count);
			std::memcpy(data.data() + kTable, &count32, 4);
			for (std::size_t i = 0; i < count; ++i) {
				const std::int32_t entry[4]{ static_cast<std::int32_t>(a_items[start + i].id), a_items[start + i].quantity, -1, -1 };
				std::memcpy(data.data() + kTable + 4 + 16 * i, entry, sizeof(entry));
			}
			if (!CallItemGive(function, *manager, data.data() + kTable, data.data())) {
				logger::error("ItemGive crashed inside the game function (caught)");
				return false;
			}
		}
		return true;
	}

	bool SetEventFlag(std::uint32_t a_flag, bool a_on)
	{
		const auto function = Offsets::Pattern("SetEventFlagFunc");
		const auto global = Offsets::Pattern("EventFlagMan");
		const auto manager = global ? Mem::ReadPointer(*global) : std::nullopt;
		if (!function || !manager || !PlayerLoaded()) {
			return false;
		}
		if (!CallSetEventFlag(reinterpret_cast<SetEventFlagFn>(*function), *manager, &a_flag, a_on ? 1 : 0)) {
			logger::error("SetEventFlag crashed inside the game function (caught)");
			return false;
		}
		return true;
	}

	bool CanPlayAnimation() { return Offsets::HasPattern("PlayAnimation") && Offsets::HasPattern("WorldChrMan"); }

	bool PlayAnimation(std::wstring_view a_event)
	{
		if (a_event.empty() || a_event.size() > 60 || !CanPlayAnimation() || !PlayerLoaded()) {
			return false;
		}
		// [[[[[WorldChrMan]+10EF8]+0]+190]+28]+10 -> behaviour; hkbCharacter = that + 0x30
		const auto behavior = Chain(*Offsets::Pattern("WorldChrMan"), { 0x0, 0x10EF8, 0x0, 0x190, 0x28, 0x10 });
		if (!behavior) {
			return false;
		}
		const std::wstring name(a_event);
		std::uint32_t      result = 0;
		if (!CallPlayAnimation(reinterpret_cast<PlayAnimationFn>(*Offsets::Pattern("PlayAnimation")), *behavior + 0x30, name.c_str(), result)) {
			logger::error("PlayAnimation crashed inside the game function (caught)");
			return false;
		}
		return result != 0xFFFFFFFF;
	}

	bool CanUseTime() { return Offsets::HasPattern("WorldAreaTime"); }

	std::optional<TimeOfDay> GetTimeOfDay()
	{
		const auto object = TimeObject();
		const auto packed = object ? Mem::Read<std::uint64_t>(*object + 0x08) : std::nullopt;
		return packed ? std::optional(Decode(*packed)) : std::nullopt;
	}

	bool SetTimeOfDay(int a_hours, int a_minutes)
	{
		if (a_hours < 0 || a_hours > 23 || a_minutes < 0 || a_minutes > 59) {
			return false;
		}
		const auto object = TimeObject();
		if (!object) {
			return false;
		}
		bool ok = true;
		for (const std::uintptr_t offset : { 0x08u, 0x18u }) {
			const auto packed = Mem::Read<std::uint64_t>(*object + offset);
			ok &= packed && Mem::Write<std::uint64_t>(*object + offset, Encode(*packed, a_hours, a_minutes, 0));
		}
		return ok;
	}
}
