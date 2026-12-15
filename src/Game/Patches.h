#pragma once

namespace Chaos::Patches
{
	// Code patches ("patches" in offsets.json): bytes in eldenring.exe are replaced and put back later.
	// The bytes there must match originalBytes first, otherwise nothing is written (wrong game version).
	// Param patches ("paramPatches"): fields of the game's parameter tables (BuddyStoneParam, LockCamParam, ...)
	// are changed in memory; the original values are kept and restored. Nothing is saved to disk.

	[[nodiscard]] bool CodeAvailable(std::string_view a_name);
	[[nodiscard]] bool ParamAvailable(std::string_view a_name);

	bool Apply(std::string_view a_name, std::string& a_error);  // a code or a param patch
	void Revert(std::string_view a_name);
	[[nodiscard]] bool IsApplied(std::string_view a_name);

	// current value of a 16-bit field in a param table (e.g. what an item costs)
	[[nodiscard]] std::optional<int> ReadParamInt16(std::string_view a_param, std::int32_t a_row, std::uint32_t a_offset);

	void RevertAll();
}
