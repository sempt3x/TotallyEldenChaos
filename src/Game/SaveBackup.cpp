#include "Game/SaveBackup.h"

#include "Paths.h"

#include <Windows.h>

namespace Chaos::SaveBackup
{
	namespace fs = std::filesystem;

	namespace
	{
		bool PlainDirectory(const fs::path& a_path)
		{
			// Also exclude Windows junctions, which can point outside the account.
			const auto attr = ::GetFileAttributesW(a_path.c_str());
			return attr != INVALID_FILE_ATTRIBUTES && (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
		}

		bool SaveName(const fs::path& a_path)
		{
			const auto name = a_path.filename().wstring();
			return ::_wcsicmp(name.c_str(), L"ER0000.sl2") == 0 || ::_wcsicmp(name.c_str(), L"ER0000.co2") == 0;
		}

		bool CoveredBy(const fs::directory_entry& a_file, const fs::path& a_current)
		{
			// A co-op-only snapshot must never displace a missing base-game save or vice versa.
			return SaveName(a_file.path()) && fs::is_regular_file(a_file.symlink_status()) &&
			       fs::is_regular_file(fs::symlink_status(a_current / a_file.path().filename()));
		}

		bool Timestamp(std::wstring_view a_name)
		{
			constexpr std::wstring_view pattern = L"0000-00-00_00-00-00";
			if (a_name.size() != pattern.size()) {
				return false;
			}
			for (std::size_t i = 0; i < pattern.size(); ++i) {
				if (pattern[i] == L'0' ? (a_name[i] < L'0' || a_name[i] > L'9') : a_name[i] != pattern[i]) {
					return false;
				}
			}
			return true;
		}

		void Prune(const fs::path& a_backups, const fs::path& a_current, int a_keep)
		{
			// Reserve one slot for this run even if the system clock moved backwards.
			std::vector<fs::path> folders;
			for (const auto& entry : fs::directory_iterator(a_backups)) {
				const auto& path = entry.path();
				if (path == a_current || !Timestamp(path.filename().native()) || !PlainDirectory(path)) {
					continue;
				}
				if (!fs::is_empty(path) && std::ranges::all_of(fs::directory_iterator(path), [&](const auto& file) {
					    return CoveredBy(file, a_current);
				    })) {
					folders.push_back(path);
				}
			}
			std::ranges::sort(folders);
			for (std::size_t i = 0; i + a_keep <= folders.size(); ++i) {
				const auto& folder = folders[i];
				for (const auto& file : fs::directory_iterator(folder)) {
					if (CoveredBy(file, a_current)) {
						fs::remove(file.path());
					}
				}
				fs::remove(folder);  // only succeeds if empty
			}
		}

		int CopyAccount(const fs::path& a_account, const std::string& a_stamp, int a_keep)
		{
			std::vector<fs::path> saves;
			for (const auto& file : fs::directory_iterator(a_account)) {
				if (SaveName(file.path())) {
					if (!fs::is_regular_file(file.symlink_status()) || file.file_size() == 0) {
						logger::warn("Save backup: empty or invalid save {}, keeping previous backups", Paths::ToUtf8(file.path()));
						return 0;
					}
					saves.push_back(file.path());
				}
			}
			if (saves.empty()) {
				return 0;
			}

			const auto backups = a_account / "TotallyEldenChaos-Backups";
			fs::create_directory(backups);
			const auto target = backups / a_stamp;
			const auto staging = backups / (a_stamp + ".partial");
			if (!PlainDirectory(backups) || fs::exists(target) || !fs::create_directory(staging)) {
				logger::warn("Save backup: cannot create a fresh backup at {}", Paths::ToUtf8(target));
				return 0;
			}

			// Publish only complete snapshots. A failed copy must never displace a good backup.
			try {
				for (const auto& save : saves) {
					const auto copy = staging / save.filename();
					const auto size = fs::file_size(save);
					if (!size || !fs::copy_file(save, copy) || fs::file_size(copy) != size || fs::file_size(save) != size) {
						throw fs::filesystem_error("incomplete save backup", save, std::make_error_code(std::errc::io_error));
					}
				}
				fs::rename(staging, target);
			} catch (const fs::filesystem_error&) {
				std::error_code ec;
				for (const auto& save : saves) {
					fs::remove(staging / save.filename(), ec);
				}
				fs::remove(staging, ec);
				throw;
			}
			logger::info("Save backup: {}", Paths::ToUtf8(target));
			try {
				Prune(backups, target, a_keep);
			} catch (const fs::filesystem_error& e) {
				logger::warn("Save backup: cleanup failed: {}", e.what());
			}
			return static_cast<int>(saves.size());
		}
	}

	int Run(int a_keep)
	{
		const auto root = Paths::SaveRoot();
		if (root.empty() || a_keep < 1) {
			return 0;
		}
		int copied = 0;
		try {
			const auto now = std::chrono::zoned_time{ std::chrono::current_zone(), std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) };
			const auto stamp = std::format("{:%Y-%m-%d_%H-%M-%S}", now);
			for (const auto& account : fs::directory_iterator(root)) {
				if (PlainDirectory(account.path())) {
					try {
						copied += CopyAccount(account.path(), stamp, a_keep);
					} catch (const fs::filesystem_error& e) {
						logger::warn("Save backup: {}", e.what());
					}
				}
			}
		} catch (const std::exception& e) {
			logger::warn("Save backup: {}", e.what());
		}
		return copied;
	}
}
