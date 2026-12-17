#include "Config.h"
#include "Game/SaveBackup.h"
#include "Paths.h"
#include "Rng.h"
#include "Twitch/VoteBox.h"

#include <Windows.h>
#include <fstream>

namespace fs = std::filesystem;

namespace Chaos { void TestController(); }

namespace Chaos::Paths
{
	const fs::path testRoot = fs::temp_directory_path() / std::format("ChaosTests-{}", ::GetCurrentProcessId());
	const fs::path& ModDir() { return testRoot; }
	fs::path IniFile() { return testRoot / "test.ini"; }
	fs::path OffsetsFile() { return testRoot / "offsets.json"; }
	fs::path TeleportsFile() { return testRoot / "teleports.json"; }
	fs::path TwitchLoginFile() { return testRoot / "unused.dat"; }
	fs::path SaveRoot() { return testRoot / "saves"; }
	std::string ToUtf8(const fs::path& a_path) { return a_path.string(); }
}

namespace
{
	void Check(bool a_ok, const char* a_message)
	{
		if (!a_ok) {
			throw std::runtime_error(a_message);
		}
	}

	void TestConfig()
	{
		std::ofstream(Chaos::Paths::IniFile()) <<
			"[General]\niBackupsToKeep = 08\nfEffectInterval = inf\nfShortDuration = 3,5\n"
			"[Effects]\nexample = 0x10\n[UI]\nsFontFile = ; empty value\nbStreamerMode = true\n"
			"[Hotkeys]\nsStreamerMode = Shift+F6\n";
		Chaos::Config config;
		Check(!config.streamerMode && config.hotkeyStreamerMode.DisplayName(true) == "Ctrl+F10", "Streamer defaults changed");
		config.Load();
		Check(config.streamerMode && config.hotkeyStreamerMode.DisplayName(true) == "Shift+F6", "Failed to parse streamer settings");
		Check(config.backupsToKeep == 8, "Leading zero changed the backup limit");
		Check(config.effectInterval == 30.0f, "Infinite interval accepted");
		Check(config.shortDuration == 3.5f, "Decimal comma rejected");
		Check(config.WeightFor("Example", 1) == 16, "Hex weight rejected");
		Check(config.fontFile.empty(), "Comment treated as a file name");
		constexpr std::int64_t high = 2LL * INT_MAX;
		const auto roll = Chaos::Rng::Int64(high - 1, high);
		Check(roll >= high - 1 && roll <= high, "Weight range truncated to 32 bits");
	}

	void TestBackups()
	{
		const auto root = Chaos::Paths::SaveRoot();
		const auto account = root / "123";
		const auto backups = account / "TotallyEldenChaos-Backups";
		const auto old = backups / "2020-01-01_00-00-00";
		const auto recent = backups / "2021-01-01_00-00-00";
		const auto custom = backups / "000-manual";
		const auto mixed = backups / "2019-01-01_00-00-00";
		for (const auto& dir : { old, recent, custom, mixed }) {
			fs::create_directories(dir);
			std::ofstream(dir / "ER0000.sl2") << "previous";
		}
		std::ofstream(mixed / "notes.txt") << "keep";
		std::ofstream(account / "ER0000.txt") << "notes";
		Check(Chaos::SaveBackup::Run(1) == 0 && fs::exists(old / "ER0000.sl2"), "Unrelated file displaced a save");
		std::ofstream(account / "ER0000.sl2") << "";
		Check(Chaos::SaveBackup::Run(1) == 0 && fs::exists(old / "ER0000.sl2"), "Empty file displaced a save");
		std::ofstream(account / "ER0000.co2") << "coop";
		Check(Chaos::SaveBackup::Run(1) == 0 && fs::exists(old / "ER0000.sl2"), "Incomplete set displaced a save");
		std::ofstream(account / "ER0000.sl2") << "current";
		std::ofstream(account / "ER0000.sl2.bak") << "ignored";

		const auto locked = ::CreateFileW((account / "ER0000.co2").c_str(), GENERIC_READ, 0,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		Check(locked != INVALID_HANDLE_VALUE, "Cannot lock test file");
		const int failed = Chaos::SaveBackup::Run(1);
		::CloseHandle(locked);
		Check(failed == 0 && fs::exists(old / "ER0000.sl2"), "Incomplete backup displaced a valid save");
		Check(std::ranges::distance(fs::directory_iterator(backups)) == 4, "Failed backup left debris");

		Check(Chaos::SaveBackup::Run(2) == 2, "Wrong number of backed up files");
		Check(!fs::exists(old) && fs::exists(recent / "ER0000.sl2"), "Wrong backup retained");
		Check(fs::exists(custom / "ER0000.sl2") && fs::exists(mixed / "notes.txt") &&
		      fs::exists(mixed / "ER0000.sl2"), "Manual files removed");
		int snapshots = 0;
		for (const auto& entry : fs::directory_iterator(backups)) {
			if (fs::exists(entry.path() / "ER0000.co2")) {
				++snapshots;
				Check(fs::file_size(entry.path() / "ER0000.sl2") == 7, "Wrong save copied");
				Check(!fs::exists(entry.path() / "ER0000.sl2.bak"), "Copied .bak file");
				Check(!fs::exists(entry.path() / "ER0000.txt"), "Copied unrelated file");
			}
		}
		Check(snapshots == 1, "Missing snapshot");

		const auto coop = root / "456";
		const auto prior = coop / "TotallyEldenChaos-Backups" / "2020-01-01_00-00-00";
		fs::create_directories(prior);
		std::ofstream(prior / "ER0000.sl2") << "base game";
		std::ofstream(coop / "ER0000.CO2") << "coop";
		Chaos::SaveBackup::Run(1);
		Check(fs::exists(prior / "ER0000.sl2"), "Co-op snapshot displaced last base-game save");
		Check(std::ranges::distance(fs::directory_iterator(prior.parent_path())) == 2, "Co-op snapshot missing");
	}

	void TestVoting()
	{
		auto& box = Chaos::VoteBox::Get();
		box.Open(3, 4);
		box.Submit("one", "4");
		box.Submit("one", " 5 ");
		box.Submit("two", "3");
		box.Submit("two", "6!");
		const auto tally = box.GetTally();
		Check(tally.total == 1 && tally.counts == std::vector<int>{ 0, 1, 0 }, "Incorrect vote change");
		box.Close();
		box.Submit("two", "4");
		Check(box.GetTally().total == 0, "Closed round accepted votes");
	}
}

int main()
{
	const auto& root = Chaos::Paths::testRoot;
	if (!fs::create_directory(root)) {
		return 1;
	}
	try {
		TestConfig();
		TestBackups();
		TestVoting();
		Chaos::TestController();
		fs::remove_all(root);
		logger::info("All tests passed");
		return 0;
	} catch (const std::exception& e) {
		logger::error("Test failed: {} (files in {})", e.what(), root.string());
		return 1;
	}
}
