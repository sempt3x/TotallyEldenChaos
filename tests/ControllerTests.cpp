#include "Config.h"
#include "Controller.h"
#include "Game/GameFunctions.h"
#include "Game/JsonFile.h"
#include "Game/Patches.h"
#include "Game/Teleports.h"
#include "Paths.h"
#include "StreamOverlay.h"
#include "Twitch/TwitchAuth.h"
#include "Twitch/TwitchChat.h"
#include "Twitch/VoteBox.h"

#include <fstream>
#include <nlohmann/json.hpp>

namespace Chaos
{
	namespace
	{
		// In-memory fixture for the real config, controller, effects and patch manager.
		// No game module, network threads or access to a user's saves.
		constexpr std::uintptr_t base = 0x10000;
		struct World
		{
			char          tag[4]{ 'T', 'E', 'S', 'T' };
			std::uint32_t runes{ 10000 };
			int           hp{ 100 };
			int           slot{ 0 };
		} world;
		bool loaded = true;
		bool writable = true;
		std::vector<std::string> messages;

		void Check(bool a_ok, const char* a_message)
		{
			if (!a_ok) {
				throw std::runtime_error(a_message);
			}
		}

		void LoadFixtures()
		{
			const std::filesystem::path data(TEC_TEST_DATA_DIR);
			std::filesystem::copy_file(data / "offsets.json", Paths::OffsetsFile());
			std::filesystem::copy_file(data / "teleports.json", Paths::TeleportsFile());
			std::string error;
			const auto json = JsonFile::Load(Paths::OffsetsFile(), error);
			Check(json && json->at("pointers").contains("PlayerSaveSlot"), "Shipped offsets lack escrow owner");
			Check(Offsets::Load(error) && Offsets::PatternCount() > 0 && Offsets::ParamPatch("NoMimic"), "Invalid shipped offsets");
			Teleports::Load();
			Check(!Teleports::IncludeDlc() && !Teleports::RandomCandidates().empty() && !Teleports::BossTargets().empty(),
				"Invalid shipped teleports");

			for (const auto invalid : { R"({"includeDlc":"false"})", R"({"bossTargets":[{"name":42}]})",
			         R"({"bossTargets":[{"name":"test","dlc":1}]})" }) {
				std::ofstream(Paths::TeleportsFile()) << invalid;
				Teleports::Load();
				Check(!Teleports::IncludeDlc() && !Teleports::BossTargets().empty(), "Missing fallback targets");
			}
			std::ofstream(Paths::TeleportsFile()) << R"({"includeDlc":true,"bossTargets":[{"name":"test","graceId":1234,"dlc":true}]})";
			Teleports::Load();
			Check(Teleports::IncludeDlc() && Teleports::BossTargets().size() == 1, "Valid teleport rejected");

			std::ofstream(Paths::OffsetsFile()) << R"({
				"patterns":{
					"Bad":{"optional":"false"},
					"Fixture":{"pattern":"54 45 53 54","resolve":"Direct"}
				},
				"pointers":{
					"PlayerRunes":{"address":"Fixture+4"},
					"PlayerHp":{"address":"Fixture+8"},
					"PlayerSaveSlot":{"address":"Fixture+C"}
				},
				"patches":{"NoMimic":{"base":"Fixture","originalBytes":"54","patchBytes":"58"}},
				"paramPatches":{"Bad":{"param":"test","rows":[false],"fields":[{"type":"bit","offset":0,"value":1}]}}
			})";
			Check(Offsets::Load(error) && Offsets::PatternCount() == 1 && Offsets::ResolvePatterns() == 1, "Invalid pattern affected valid pattern");
			Check(!Offsets::ParamPatch("Bad"), "Malformed rows selected the entire table");
		}
	}

	namespace Mem
	{
		const Module& GameModule()
		{
			static const Module module{ base, sizeof(world), base, sizeof(world) };
			return module;
		}

		bool ReadRaw(std::uintptr_t a_address, void* a_out, std::size_t a_size) noexcept
		{
			if (a_size > sizeof(world) || a_address - base > sizeof(world) - a_size) {
				return false;
			}
			std::memcpy(a_out, reinterpret_cast<const char*>(&world) + (a_address - base), a_size);
			return true;
		}

		bool WriteRaw(std::uintptr_t a_address, const void* a_in, std::size_t a_size) noexcept
		{
			if (!writable || a_size > sizeof(world) || a_address - base > sizeof(world) - a_size) {
				return false;
			}
			std::memcpy(reinterpret_cast<char*>(&world) + (a_address - base), a_in, a_size);
			return true;
		}

		bool WriteProtected(std::uintptr_t a_address, const void* a_in, std::size_t a_size) noexcept
		{
			return WriteRaw(a_address, a_in, a_size);
		}
	}

	namespace Game
	{
		bool PlayerLoaded() { return loaded; }
		bool CanWarp() { return false; }
		bool WarpToGrace(std::uint32_t) { return false; }
		std::optional<bool> HasKeyItem(std::uint32_t) { return false; }
		bool SetEventFlag(std::uint32_t, bool) { return false; }
		bool GiveItems(std::span<const ItemGrant>) { return false; }
		std::vector<InventoryItem> Inventory() { return {}; }
		bool SetItemQuantity(const InventoryItem&, std::int32_t) { return false; }
	}

	void AddPlayerEffects(EffectList&) {}
	void AddMovementEffects(EffectList&) {}
	void AddEnemyEffects(EffectList&) {}
	void AddStatEffects(EffectList&) {}
	void AddWorldEffects(EffectList&) {}
	TwitchChat& TwitchChat::Get() { static TwitchChat chat; return chat; }
	TwitchChat::Status TwitchChat::GetStatus() const { return {}; }
	bool TwitchChat::QueueMessage(std::string a_message) { messages.push_back(std::move(a_message)); return true; }
	void TwitchChat::Reconnect() {}
	void TwitchChat::Start(std::string, MessageHandler) {}
	TwitchAuth& TwitchAuth::Get() { static TwitchAuth auth; return auth; }
	TwitchAuth::Status TwitchAuth::GetStatus() const { return {}; }
	void TwitchAuth::RequestRelogin() {}
	void TwitchAuth::MarkMissingClientId() {}
	void TwitchAuth::Start(std::string, std::filesystem::path, bool, std::function<void()>) {}

	void TestController()
	{
		LoadFixtures();
		auto& config = Config::Get();
		config.english = true;
		Controller c;
		c._enabled = false;
		c._effects = CreateAllEffects();
		const auto get = [&](std::string_view id) {
			const auto it = std::ranges::find_if(c._effects, [&](const auto& effect) { return effect->Info().id == id; });
			Check(it != c._effects.end(), "Missing test effect");
			return it->get();
		};

		const auto escrow = get("runes.escrow");
		escrow->duration = 0.5f;
		c.Update(0.1f);
		Check(escrow->CanStart() && c.StartEffect(escrow) && world.runes == 0, "Escrow failed to start");
		loaded = false;
		c.Update(0.25f);
		loaded = true;
		world.slot = 1;
		world.runes = 75;
		world.hp = 0;  // another character's death must not forfeit slot 0's runes
		c.Update(0.25f);
		world.hp = 100;
		c.Update(0.25f);
		Check(world.runes == 75, "Transferred runes to another character");
		world.slot = 0;
		world.runes = 12;
		writable = false;
		c.Update(0.1f);
		Check(!escrow->CanStart(), "New escrow could overwrite a pending refund");
		writable = true;
		c.Update(0.1f);
		c.Update(0.1f);
		Check(world.runes == 10012, "Did not refund the original character exactly once");

		c.StartEffect(escrow);
		loaded = false;
		c.Update(0.25f);
		c.Update(0.25f);
		loaded = true;
		c.Update(0.25f);
		Check(world.runes == 0, "Loading consumed escrow time");
		c.Update(0.25f);
		Check(world.runes == 10012, "Same-slot fast travel lost runes");
		c.StartEffect(escrow);
		world.hp = 0;
		c.StopActive();
		world.hp = 100;
		c.Update(0.1f);
		Check(world.runes == 0, "Refunded after death");
		world.slot = -1;
		Check(!escrow->CanStart(), "Invalid slot accepted");
		world.slot = 0;
		world.runes = 500;
		writable = false;
		Check(!c.StartEffect(escrow), "Failed withdrawal registered an effect");
		writable = true;
		c.Update(0.1f);
		Check(world.runes == 500, "Failed withdrawal created a refund");
		c.StartEffect(escrow);
		loaded = false;
		c.StopActive();
		Check(world.runes == 0, "Paid out on a loading screen");
		loaded = true;
		c.Update(0.1f);
		Check(world.runes == 500, "Pause during loading lost runes");

		const auto mimic = get("items.no_mimic");
		const auto toggle = [&](bool on) { c.SetToggle(c._noMimicOn, on, { "NoMimic" }, "", "", false); };
		c.StartEffect(mimic);
		toggle(true);
		c.StopActive();
		Check(world.tag[0] == 'X', "Ending effect removed permanent toggle");
		c.StartEffect(mimic);
		toggle(false);
		Check(world.tag[0] == 'X', "Ending toggle removed temporary effect");
		c.StopActive();
		Check(world.tag[0] == 'T', "Last owner did not restore original state");

		c.StopAll();
		const auto gift = get("runes.gift");
		gift->weight = 10;
		config.effectInterval = 3;
		config.instantDisplayTime = 1;
		c._enabled = true;
		const auto before = c._triggerCount;
		for (int i = 0; i < 120; ++i) {
			c.Update(0.25f);
		}
		Check(c._triggerCount == before + 10, "Single effect stopped repeating");
		c.StopActive();
		gift->cooldown = 60;
		Check(!c.PickEffect(), "Repeat bypassed cooldown");
		gift->cooldown = 0;
		get("runes.halve")->weight = 1;
		Check(c.PickEffect() != gift, "Repeated despite an alternative");
		get("runes.halve")->weight = 0;

		config.twitchChannel = "test";
		config.chatMessages = config.randomEffectOption = true;
		c.OpenVoteRound();
		Check(c._vote.options.size() == 2, "Duplicate vote options");
		VoteBox::Get().Submit("one", "2");
		VoteBox::Get().Submit("two", "2");
		c.Publish(true, false);
		auto frame = c.GetSnapshot();
		Check(frame.InGame() && !frame.InStream(), "Default HUD routing");
		const auto round = frame.vote.round;
		c.ToggleStreamerMode();
		c.Publish(true, false);
		frame = c.GetSnapshot();
		Check(!frame.InGame() && frame.InStream() && frame.vote.round == round && !config.streamerMode, "Toggle reset round or changed config");
		const auto output = Paths::ModDir() / "OBS-state.json";
		const auto read = [&] {
			Check(StreamOverlay::Write(Paths::ModDir(), frame, config), "Cannot publish OBS data");
			return nlohmann::json::parse(std::ifstream(output));
		};
		frame.vote.authText = frame.toast.text = frame.vote.channel = "private-test-value";
		frame.entries.push_back({ 11, "Test", true, 12, 6 });
		frame.lastEffect = "Test";
		frame.triggerAge = 0.1f;
		config.showEffectBanner = true;
		config.votePanelRight = config.showVoteDetails = true;
		auto data = read();
		Check(data.at("vote").at("right") && data.at("vote").at("details"), "OBS vote settings lost");
		Check(data.at("visible") && data.at("vote").at("total") == 2 &&
			data.at("vote").at("options").at(1).at("votes") == 2, "Wrong OBS tally");
		Check(!data.dump().contains("private-test-value") && data.at("entries").back().at("remaining") == 6 &&
			data.at("banner").at("name") == "Test" && data.contains("progress"), "Wrong or private OBS data");
		config.showTimerBar = config.showVotePanel = config.showEffectList = false;
		frame.triggerAge = 10.0f;
		data = read();
		Check(!data.contains("progress") && !data.contains("vote") && data.at("entries").empty() && !data.contains("banner"),
			"Hidden widgets or expired banner in OBS");
		config.showTimerBar = config.showVotePanel = config.showEffectList = true;
		c.Publish(false, true);
		frame = c.GetSnapshot();
		Check(!frame.InGame() && !frame.InStream() && read().at("visible") == false, "Loading screen leaked HUD");
		c.ToggleStreamerMode();
		c.Publish(true, false);
		frame = c.GetSnapshot();
		Check(frame.InGame() && read() == nlohmann::json{ { "visible", false } }, "OBS did not clear on toggle");
		c.FinishVoteRound();
		Check(messages.size() >= 2 && messages[1].contains("2 of 2 votes"), "Missing votes for the random option");
	}
}
