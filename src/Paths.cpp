#include "Paths.h"

#include <Windows.h>

#include <ShlObj.h>

namespace Chaos::Paths
{
	namespace
	{
		std::filesystem::path KnownFolder(REFKNOWNFOLDERID a_id)
		{
			PWSTR raw = nullptr;
			std::filesystem::path result;
			if (SUCCEEDED(::SHGetKnownFolderPath(a_id, KF_FLAG_DEFAULT, nullptr, &raw)) && raw) {
				result = raw;
			}
			::CoTaskMemFree(raw);
			return result;
		}
	}

	const std::filesystem::path& ModDir()
	{
		static const std::filesystem::path dir = [] {
			HMODULE self = nullptr;
			::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCWSTR>(&ModDir), &self);
			std::wstring path(MAX_PATH, L'\0');
			for (int attempt = 0; attempt < 6; ++attempt) {
				const DWORD length = ::GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size()));
				if (length == 0) {
					return std::filesystem::current_path();
				}
				if (length < path.size()) {
					path.resize(length);
					return std::filesystem::path(path).parent_path();
				}
				path.resize(path.size() * 2);
			}
			return std::filesystem::current_path();
		}();
		return dir;
	}

	std::filesystem::path IniFile() { return ModDir() / "TotallyEldenChaos.ini"; }
	std::filesystem::path LogFile() { return ModDir() / "TotallyEldenChaos.log"; }
	std::filesystem::path OffsetsFile() { return ModDir() / "offsets.json"; }
	std::filesystem::path TeleportsFile() { return ModDir() / "teleports.json"; }
	std::filesystem::path FontsDir() { return ModDir() / "Fonts"; }

	std::filesystem::path TwitchLoginFile()
	{
		auto base = KnownFolder(FOLDERID_LocalAppData);
		if (base.empty()) {
			base = ModDir();
		}
		return base / "TotallyEldenChaos" / "TwitchLogin.dat";
	}

	std::filesystem::path SaveRoot()
	{
		const auto roaming = KnownFolder(FOLDERID_RoamingAppData);
		return roaming.empty() ? std::filesystem::path{} : roaming / "EldenRing";
	}

	std::string ToUtf8(const std::filesystem::path& a_path)
	{
		const auto text = a_path.u8string();
		return { reinterpret_cast<const char*>(text.data()), text.size() };
	}

	std::string ToUtf8(std::wstring_view a_text)
	{
		if (a_text.empty()) {
			return {};
		}
		const int length = static_cast<int>(a_text.size());
		const int size = ::WideCharToMultiByte(CP_UTF8, 0, a_text.data(), length, nullptr, 0, nullptr, nullptr);
		if (size <= 0) {
			return {};
		}
		std::string result(static_cast<std::size_t>(size), '\0');
		::WideCharToMultiByte(CP_UTF8, 0, a_text.data(), length, result.data(), size, nullptr, nullptr);
		return result;
	}

	std::wstring FromUtf8(std::string_view a_text)
	{
		if (a_text.empty()) {
			return {};
		}
		const int length = static_cast<int>(a_text.size());
		const int size = ::MultiByteToWideChar(CP_UTF8, 0, a_text.data(), length, nullptr, 0);
		if (size <= 0) {
			return {};
		}
		std::wstring result(static_cast<std::size_t>(size), L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, a_text.data(), length, result.data(), size);
		return result;
	}
}
