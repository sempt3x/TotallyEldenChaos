#pragma once

namespace Chaos::Catalogs
{
	struct Grace
	{
		std::uint32_t    id;      // bonfire ID for WarpToGrace
		std::string_view region;  // English
		std::string_view name;    // English
		bool             dlc;     // Shadow of the Erdtree
	};

	struct Item
	{
		std::uint32_t    id;  // item ID with category bits (0x4... = goods)
		std::string_view name;
		bool             dlc;
	};

	[[nodiscard]] const std::vector<Grace>&             Graces();
	[[nodiscard]] const std::vector<Item>&              SpiritAshes();
	[[nodiscard]] const std::vector<std::wstring_view>& Animations();  // events for "random animation"

	inline constexpr std::uint32_t   kStartGrace = 1042362951;  // "The First Step", Limgrave
	inline constexpr std::wstring_view kIdleAnimation = L"W_Idle";
}
