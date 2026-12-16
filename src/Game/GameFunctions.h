#pragma once

namespace Chaos::Game
{
	// Calls into Elden Ring's own functions (found by pattern) and helpers for structures that are not a single
	// value. Every call is guarded: if the game's state does not fit (loading screen, freed object), the call
	// fails instead of crashing.

	struct InventoryItem
	{
		int           index{ 0 };
		std::uint32_t id{ 0 };
		std::int32_t  quantity{ 0 };
	};

	struct ItemGrant
	{
		std::uint32_t id{ 0 };
		std::int32_t  quantity{ 1 };
	};

	struct TimeOfDay
	{
		int hours{ 0 };
		int minutes{ 0 };
		int seconds{ 0 };
	};

	// player character is loaded (playerValidityPointer resolves): false on the title screen and loading screens
	[[nodiscard]] bool PlayerLoaded();

	// warps to a Site of Grace, with a loading screen (graceId = bonfire ID, e.g. 1042362951)
	[[nodiscard]] bool CanWarp();
	bool               WarpToGrace(std::uint32_t a_graceId);

	[[nodiscard]] bool                       CanReadInventory();
	[[nodiscard]] std::vector<InventoryItem> Inventory();
	bool                                     SetItemQuantity(const InventoryItem& a_item, std::int32_t a_quantity);
	[[nodiscard]] std::optional<bool>        HasKeyItem(std::uint32_t a_id);  // key items have their own list; nullopt = not readable

	[[nodiscard]] bool CanGiveItems();
	bool               GiveItems(std::span<const ItemGrant> a_items);

	bool SetEventFlag(std::uint32_t a_flag, bool a_on);  // false if the (optional) patterns were not found

	[[nodiscard]] bool CanPlayAnimation();
	bool               PlayAnimation(std::wstring_view a_event);  // e.g. L"W_Idle"; false if the event is unknown

	[[nodiscard]] bool                     CanUseTime();
	[[nodiscard]] std::optional<TimeOfDay> GetTimeOfDay();
	bool                                   SetTimeOfDay(int a_hours, int a_minutes);
}
