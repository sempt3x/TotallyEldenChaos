#pragma once

namespace Chaos::Teleports
{
	// teleports.json next to the DLL: destinations of "random teleport" and "boss teleport"
	struct Target
	{
		std::string   name;    // German
		std::string   nameEn;  // English (falls back to name)
		std::uint32_t graceId{ 0 };
		bool          dlc{ false };
	};

	void Load();

	[[nodiscard]] bool                       IncludeDlc();
	[[nodiscard]] std::vector<Target>        BossTargets();       // without DLC ones unless includeDlc
	[[nodiscard]] std::vector<std::uint32_t> RandomCandidates();  // grace IDs from the catalog, minus randomExclude

	[[nodiscard]] std::string GraceName(std::uint32_t a_graceId);  // "Name (Region)" from the catalog
}
