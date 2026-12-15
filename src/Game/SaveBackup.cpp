#include "Game/SaveBackup.h"

#include "Paths.h"

namespace Chaos::SaveBackup
{
	int Run(int a_keep)
	{
		namespace fs = std::filesystem;
		const auto root = Paths::SaveRoot();
		std::error_code ec;
		if (root.empty() || !fs::is_directory(root, ec)) {
			logger::info("Save backup: no save folder ({})", Paths::ToUtf8(root));
			return 0;
		}

		const auto now = std::chrono::zoned_time{ std::chrono::current_zone(), std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) };
		const auto stamp = std::format("{:%Y-%m-%d_%H-%M-%S}", now);

		int copied = 0;
		for (const auto& account : fs::directory_iterator(root, ec)) {
			if (!account.is_directory(ec)) {
				continue;
			}
			const auto backups = account.path() / "TotallyEldenChaos-Backups";
			bool       any = false;
			for (const auto& file : fs::directory_iterator(account.path(), ec)) {
				const auto name = file.path().filename().wstring();
				if (!file.is_regular_file(ec) || !name.starts_with(L"ER0000.") || name.ends_with(L".bak")) {
					continue;
				}
				const auto target = backups / stamp;
				fs::create_directories(target, ec);
				fs::copy_file(file.path(), target / file.path().filename(), fs::copy_options::overwrite_existing, ec);
				if (ec) {
					logger::warn("Save backup: could not copy {}: {}", Paths::ToUtf8(file.path()), ec.message());
					ec.clear();
					continue;
				}
				++copied;
				any = true;
			}
			if (!any) {
				continue;
			}
			logger::info("Save backup: {}", Paths::ToUtf8(backups / stamp));

			// keep only the newest backups (folder names sort by date)
			std::vector<fs::path> folders;
			for (const auto& entry : fs::directory_iterator(backups, ec)) {
				if (entry.is_directory(ec)) {
					folders.push_back(entry.path());
				}
			}
			std::ranges::sort(folders);
			while (static_cast<int>(folders.size()) > a_keep) {
				fs::remove_all(folders.front(), ec);
				folders.erase(folders.begin());
			}
		}
		return copied;
	}
}
