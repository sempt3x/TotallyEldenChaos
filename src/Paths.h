#pragma once

namespace Chaos::Paths
{
	// Folder of TotallyEldenChaos.dll (e.g. <ModEngine2>/TotallyEldenChaos). INI, offsets.json, teleports.json,
	// the fonts and the log live there.
	[[nodiscard]] const std::filesystem::path& ModDir();

	[[nodiscard]] std::filesystem::path IniFile();
	[[nodiscard]] std::filesystem::path LogFile();
	[[nodiscard]] std::filesystem::path OffsetsFile();
	[[nodiscard]] std::filesystem::path TeleportsFile();
	[[nodiscard]] std::filesystem::path FontsDir();

	// %LOCALAPPDATA%\TotallyEldenChaos\TwitchLogin.dat: encrypted for the Windows user (DPAPI), outside the mod folder
	// so a zipped or shared mod folder never contains it. The config tool uses the same file.
	[[nodiscard]] std::filesystem::path TwitchLoginFile();

	// %APPDATA%\EldenRing: one folder per Steam account with ER0000.sl2
	[[nodiscard]] std::filesystem::path SaveRoot();

	[[nodiscard]] std::string ToUtf8(const std::filesystem::path& a_path);
	[[nodiscard]] std::string ToUtf8(std::wstring_view a_text);
	[[nodiscard]] std::wstring FromUtf8(std::string_view a_text);
}
