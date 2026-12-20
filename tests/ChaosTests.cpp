#include "Config.h"
#include "Game/SaveBackup.h"
#include "HUD.h"
#include "Paths.h"
#include "Rng.h"
#include "Twitch/VoteBox.h"

#include <Windows.h>
#include <fstream>
#include <imgui.h>
#include <iostream>

namespace fs = std::filesystem;

namespace Chaos { void TestController(); void TestCrashLog(); }

namespace Chaos::Paths
{
	const fs::path testRoot = fs::temp_directory_path() / std::format("ChaosTests-{}", ::GetCurrentProcessId());
	const fs::path& ModDir() { return testRoot; }
	fs::path LogFile() { return testRoot / "TotallyEldenChaos.log"; }
	fs::path FontsDir() { return fs::path(TEC_TEST_DATA_DIR) / "Fonts"; }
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
			"bVotePanelRight = true\nbShowVoteDetails = 1\nsAccentColor = #E8E3D6\nfScale = 1.0\n[Twitch]\nbRandomVoteNumbers = true\n"
			"[Hotkeys]\nsStreamerMode = Shift+F6\n";
		Chaos::Config config;
		Check(!config.streamerMode && config.hotkeyStreamerMode.DisplayName(true) == "Ctrl+F10", "Streamer defaults changed");
		Check(config.uiScale == 1.2f && config.accentColor == 0xC9A962 && !config.votePanelRight && !config.showVoteDetails, "HUD defaults");
		config.Load();
		Check(config.votePanelRight && config.showVoteDetails && config.randomVoteNumbers, "New voting settings lost");
		Check(config.uiScale == 1.0f && config.accentColor == 0xE8E3D6, "Existing HUD settings lost");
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

	void TestVoteLayout()
	{
		using Chaos::VoteLayout;
		for (float zoom : { 0.25f, 0.5f, 1.0f, 1.5f, 2.0f, 4.0f }) {
			const VoteLayout left{ 1920, 1080, zoom, false };
			const VoteLayout right{ 1920, 1080, zoom, true };
			Check(left.nameSize == 26 * left.scale && left.digitSize == 36, "Vote text sizes");
			Check(left.rowHeight > std::max(left.digitSize, left.nameSize), "Vote text fits its row");
			Check(left.RowTop(1) > left.RowTop(0) + left.rowHeight, "Gap between vote rows");
			for (float width : { 120.0f, 375.0f }) {
				Check(left.Left(width) == left.edge, "Left alignment");
				Check(std::abs(right.Left(width) + width - (1920 - left.edge)) < 0.001f, "Right alignment");
			}
			Check(left.EffectOffset(4) == 0 && right.EffectOffset(0) == 0, "No unnecessary effect offset");
			for (std::size_t count : { 1, 3, 4 }) {
				const float bottom = right.RowTop(count - 1) + right.rowHeight;
				Check(bottom < 41 * right.scale + right.EffectOffset(count), "Votes overlap active effects");
				Check(bottom + 48 * right.scale < 41 * right.scale + right.EffectOffset(count, 2), "Vote status overlaps effects");
				Check(left.RowTop(0) >= 215 && left.RowTop(count - 1) + left.rowHeight < 1080, "Left vote bounds");
				Check(bottom < 1080, "Vote rows extend off screen");
			}
			Check(VoteLayout{ 1280, 720, zoom, false }.digitSize == 24 &&
			          VoteLayout{ 3840, 2160, zoom, true }.digitSize == 72, "Vote digits must follow resolution");
		}
	}

	void TestHUD()
	{
		using namespace Chaos;
		ImGui::CreateContext();
		auto& io = ImGui::GetIO();
		io.IniFilename = nullptr;
		io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
		io.DisplaySize = { 1920, 1080 };
		io.DeltaTime = 0.25f;
		HUD hud;
		hud.LoadFonts();
		Check(io.Fonts->Fonts.Size == 4, "Missing bundled HUD fonts");

		auto& config = Config::Get();
		config = Config{};
		HUDSnapshot snapshot;
		const auto draw = [&] {
			ImGui::NewFrame();
			hud.Draw(ImGui::GetBackgroundDrawList(), snapshot, io.DisplaySize.x, io.DisplaySize.y, io.DeltaTime);
			ImGui::Render();
			return ImGui::GetDrawData()->TotalVtxCount;
		};
		Check(draw() == 0, "HUD visible on loading screen");
		snapshot.visible = true;
		snapshot.progress = 0.5f;
		const auto timer = draw();
		snapshot.vote.shown = true;
		snapshot.vote.round = 1;
		snapshot.vote.options = { { 1, "Zeitlupe", 1 }, { 7, "Zufälliger Effekt", 2 } };
		snapshot.vote.totalVotes = 3;
		const auto compact = draw();
		config.showVoteDetails = config.votePanelRight = true;
		Check(timer > 0 && compact > timer && draw() > compact, "Timer or voting UI missing");
		snapshot.entries.push_back({ 1, "Tränke", true, 30, 12 });
		snapshot.lastEffect = "Tränke";
		snapshot.triggerAge = 1.0f;
		config.showEffectBanner = true;
		Check(draw() > compact, "Active effects not drawn");
		snapshot.streamerMode = true;
		Check(draw() == 0, "Streamer mode leaked the HUD");
		snapshot.toast = { 1, "Test", "Warnung", true };
		Check(draw() > 0, "Streamer mode hid a startup warning");
		ImGui::DestroyContext();
	}

	void TestVoting()
	{
		auto& box = Chaos::VoteBox::Get();
		using Chaos::VoteNumberMode;
		Check(box.Open(1, 3, VoteNumberMode::kAlternating) == std::vector<int>{ 1 }, "Short first round");
		box.Close();
		Check(box.Open(3, 3, VoteNumberMode::kAlternating) == std::vector<int>{ 4, 5, 6 }, "Late votes could cross rounds");
		box.Submit("one", "4");
		box.Submit("one", " 5 ");
		box.Submit("two", "3");
		box.Submit("two", "6!");
		const auto tally = box.GetTally();
		Check(tally.total == 1 && tally.counts == std::vector<int>{ 0, 1, 0 }, "Incorrect vote change");
		box.Close();
		box.Submit("two", "4");
		Check(box.GetTally().total == 0, "Closed round accepted votes");
		auto previous = box.Open(4, 4, VoteNumberMode::kFixed);
		Check(previous == std::vector<int>{ 1, 2, 3, 4 }, "Fixed numbers");
		for (int round = 0; round < 100; ++round) {
			box.Close();
			const auto numbers = box.Open(4, 4, VoteNumberMode::kRandom);
			Check(numbers.size() == 4, "Missing random numbers");
			for (int old : previous) {
				box.Submit("late", std::to_string(old));
			}
			for (std::size_t i = 0; i < numbers.size(); ++i) {
				Check(numbers[i] >= 1 && numbers[i] <= 9, "Invalid digit");
				box.Submit(std::to_string(i), std::to_string(numbers[i]));
			}
			Check(box.GetTally().counts == std::vector<int>{ 1, 1, 1, 1 }, "Duplicate or reused digit");
			previous = numbers;
		}
		box.Close();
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
		TestVoteLayout();
		TestVoting();
		Chaos::TestController();
		TestHUD();
		Chaos::TestCrashLog();
		fs::remove_all(root);
		logger::info("All tests passed");
		return 0;
	} catch (const std::exception& e) {
		std::cerr << "Test failed: " << e.what() << " (files in " << root << ")\n";
		return 1;
	}
}
