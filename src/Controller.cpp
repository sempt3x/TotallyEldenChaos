#include "Controller.h"

#include "Config.h"
#include "CrashLog.h"
#include "Game/Catalogs.h"
#include "Game/GameFunctions.h"
#include "Game/Patches.h"
#include "Lang.h"
#include "Paths.h"
#include "Rng.h"
#include "StreamOverlay.h"
#include "Twitch/TwitchAuth.h"
#include "Twitch/TwitchChat.h"
#include "Twitch/VoteBox.h"

#include <Windows.h>

namespace Chaos
{
	namespace
	{
		constexpr std::uint32_t kBell = 0x4000'1FDE;  // Spirit Calling Bell (key item 8158)
		constexpr std::uint32_t kBellFlag = 60110;

		template <class F>
		bool Guarded(const Effect* a_effect, const char* a_what, F&& a_fn)
		{
			const CrashLog::Scope step(a_what, a_effect->Info().id);
			try {
				a_fn();
				return true;
			} catch (const std::exception& e) {
				logger::error("{} '{}' failed: {}", a_what, a_effect->Info().id, e.what());
			} catch (...) {
				logger::error("{} '{}' failed (unknown exception)", a_what, a_effect->Info().id);
			}
			return false;
		}

		float DefaultDuration(const EffectInfo& a_info)
		{
			const auto& config = Config::Get();
			switch (a_info.length) {
			case Length::kNormal:
				return config.timedDuration;
			case Length::kShort:
				return config.shortDuration;
			default:
				return a_info.seconds;
			}
		}

		struct WindowSearch
		{
			DWORD pid;
			HWND  found;
		};

		BOOL CALLBACK FindProcessWindow(HWND a_hwnd, LPARAM a_param)
		{
			auto* search = reinterpret_cast<WindowSearch*>(a_param);
			DWORD pid = 0;
			::GetWindowThreadProcessId(a_hwnd, &pid);
			if (pid == search->pid && ::IsWindowVisible(a_hwnd) && !::GetWindow(a_hwnd, GW_OWNER)) {
				search->found = a_hwnd;
				return FALSE;
			}
			return TRUE;
		}
	}

	Controller& Controller::Get()
	{
		static Controller singleton;
		return singleton;
	}

	// ---------------------------------------------------------------------
	// Lifecycle
	// ---------------------------------------------------------------------

	void Controller::Init()
	{
		const CrashLog::Scope step("Registering effects");
		const auto& config = Config::Get();

		_effects = CreateAllEffects();
		int enabled = 0;
		int unavailable = 0;
		for (const auto& effect : _effects) {
			const auto& info = effect->Info();
			effect->weight = config.WeightFor(info.id, info.enabledByDefault ? info.defaultWeight : 0);
			effect->duration = effect->IsTimed() ? config.DurationFor(info.id).value_or(DefaultDuration(info)) : 0.0f;
			effect->cooldown = config.CooldownFor(info.id).value_or(info.cooldown);
			const bool available = effect->IsAvailable();
			if (effect->weight > 0 && available) {
				++enabled;
			}
			if (!available) {
				++unavailable;
				logger::warn("  effect {:<28} UNAVAILABLE ({})", info.id, effect->MissingRequirements());
			} else {
				logger::info("  effect {:<28} weight {:>3}  {:>5.0f}s  cooldown {:>4.0f}s  {}", info.id, effect->weight, effect->duration,
					effect->cooldown, effect->Name());
			}
		}
		_enabled = config.startEnabled;
		_streamerMode = config.streamerMode;
		_wantSpiritAsh = config.spiritAshAnywhere;
		_wantNoMimic = config.noMimic;
		CrashLog::Event(std::format("HUD: {}, scale {:.2f}, voting {}", _streamerMode ? "OBS only" : "in game",
			config.uiScale, !config.VotingEnabled() || !config.showVotePanel ? "hidden" : config.votePanelRight ? "right" : "left"));
		logger::info("{} effects registered, {} enabled, {} unavailable in this game version", _effects.size(), enabled, unavailable);

		if (config.ChatMessagesEnabled()) {
			if (config.clientId.empty()) {
				logger::warn("Twitch: bChatMessages needs sClientId in the INI (see README), chat stays read-only");
				TwitchAuth::Get().MarkMissingClientId();
			} else {
				const auto file = Paths::TwitchLoginFile();
				std::error_code ec;
				std::filesystem::create_directories(file.parent_path(), ec);
				TwitchAuth::Get().Start(config.clientId, file, config.openBrowserForLogin, [] { TwitchChat::Get().Reconnect(); });
			}
		}
		if (config.VotingEnabled()) {
			TwitchChat::Get().Start(config.twitchChannel, [](std::string_view a_user, std::string_view a_text) {
				VoteBox::Get().Submit(a_user, a_text);
			});
		}
	}

	void Controller::Start()
	{
		std::thread([this] { RunStream(); }).detach();
		_thread = std::thread([this] { Run(); });
		_thread.detach();  // ends with the process; nothing to clean up in memory that dies with it
	}

	void Controller::Run()
	{
		::SetThreadDescription(::GetCurrentThread(), L"TotallyEldenChaos controller");
		auto last = std::chrono::steady_clock::now();
		for (;;) {
			std::this_thread::sleep_for(15ms);
			const auto now = std::chrono::steady_clock::now();
			// long hitches (alt-tab, loading) do not skip effects
			const float delta = std::clamp(std::chrono::duration<float>(now - last).count(), 0.0f, 0.25f);
			last = now;
			try {
				Update(delta);
			} catch (const std::exception& e) {
				logger::error("Controller update failed: {}", e.what());
			}
		}
	}

	// Sleep while the browser source is off. Never wait for file I/O on the game or controller thread.
	void Controller::RunStream()
	{
		::SetThreadDescription(::GetCurrentThread(), L"TotallyEldenChaos OBS");
		const CrashLog::Scope step("OBS update");
		bool live = false;
		int failures = 0;
		for (;;) {
			HUDSnapshot frame;
			{
				std::unique_lock lock(_snapshotLock);
				const auto changed = [&] { return _snapshot.InStream() != live; };
				if (live) {
					_streamChanged.wait_for(lock, 200ms, changed);
				} else {
					_streamChanged.wait(lock, changed);
				}
				live = _snapshot.InStream();
				if (live) {
					frame = _snapshot;
				}
			}

			// Publish one blank frame on disable or loading. Old frames also expire in OBS on exit.
			if (StreamOverlay::Write(Paths::ModDir(), frame, Config::Get())) {
				failures = 0;
			} else if (++failures == 5) {
				logger::error("OBS: cannot update OBS-state.json in the mod folder");
				Toast("OBS", std::string(Tr("OBS-state.json konnte nicht geschrieben werden. Prüfe den Mod-Ordner.",
					"Could not write OBS-state.json. Check the mod folder.")), true);
			}
		}
	}

	HUDSnapshot Controller::GetSnapshot()
	{
		std::lock_guard lock(_snapshotLock);
		return _snapshot;
	}

	void Controller::Toast(std::string a_title, std::string a_text, bool a_warning)
	{
		std::lock_guard lock(_toastLock);
		_toast.serial++;
		_toast.title = std::move(a_title);
		_toast.text = std::move(a_text);
		_toast.warning = a_warning;
	}

	void* Controller::GameWindow()
	{
		if (const auto window = _window.load(); window && ::IsWindow(static_cast<HWND>(window))) {
			return window;
		}
		WindowSearch search{ ::GetCurrentProcessId(), nullptr };
		::EnumWindows(FindProcessWindow, reinterpret_cast<LPARAM>(&search));
		return search.found;
	}

	// ---------------------------------------------------------------------
	// Update, about 60 times per second
	// ---------------------------------------------------------------------

	void Controller::Update(float a_delta)
	{
		const CrashLog::Scope step("Game update");
		bool triggerNow = false;
		bool triggerTest = false;
		bool reset = false;
		HandleHotkeys(triggerNow, triggerTest, reset);

		const auto& config = Config::Get();
		const bool  inWorld = Game::PlayerLoaded();
		const auto  hp = inWorld ? Offsets::Get<std::int32_t>("PlayerHp") : std::nullopt;
		const bool  dead = hp && *hp <= 0;
		const bool  timerPaused = !inWorld || dead;

		if (inWorld != _lastInWorld) {
			CrashLog::Event(inWorld ? "Player loaded" : "Player not loaded (title or loading screen)");
			_lastInWorld = inWorld;
			_bellTimer = 0.0f;  // maybe another character
			_bellGiven = _bellDone = false;
		}

		if (inWorld) {
			RefundPendingRunes();
			ApplyToggles();
			GiveSpiritBell(a_delta);
			if (reset) {
				Reset();
			}
			if (triggerTest) {
				TriggerTest();
			} else if (triggerNow) {
				_timer = 0.0f;
				TriggerNext();
			}

			TickActive(a_delta);  // also while paused: effects started by hotkey (next, test) still run out
			if (_enabled) {
				if (config.VotingEnabled() && !_vote.open) {
					OpenVoteRound();
				}
				if (!dead) {
					_timer += a_delta;
					if (_timer >= config.effectInterval) {
						_timer = 0.0f;
						TriggerNext();
					}
				}
			}
		}

		Publish(inWorld, timerPaused);
	}

	void Controller::HandleHotkeys(bool& a_triggerNow, bool& a_triggerTest, bool& a_reset)
	{
		const auto window = static_cast<HWND>(GameWindow());
		const bool listening = window && ::GetForegroundWindow() == window;

		const auto isDown = [](int a_vk) { return (::GetAsyncKeyState(a_vk) & 0x8000) != 0; };
		// Edge-triggered per hotkey. A hotkey with modifiers needs exactly those; one without
		// ignores them, so it still works while sprinting or crouching.
		const auto pressed = [&](const Hotkey& a_hotkey, std::size_t a_slot) {
			const bool exact = !a_hotkey.ctrl && !a_hotkey.shift && !a_hotkey.alt;
			const bool down = listening && a_hotkey.IsBound() && isDown(a_hotkey.vk) &&
			                  (exact ? true :
			                           a_hotkey.ctrl == isDown(VK_CONTROL) && a_hotkey.shift == isDown(VK_SHIFT) && a_hotkey.alt == isDown(VK_MENU));
			const bool wasDown = _hotkeyDown[a_slot];
			_hotkeyDown[a_slot] = down;
			return down && !wasDown;
		};

		const auto& config = Config::Get();
		// the reset hotkey (Ctrl+End) contains the pause hotkey (End): check the one with modifiers first
		a_reset = pressed(config.hotkeyReset, kReset);
		const bool toggle = pressed(config.hotkeyToggle, kToggle);
		const bool ctrlHeld = isDown(VK_CONTROL);
		if (toggle && !(a_reset || (config.hotkeyReset.vk == config.hotkeyToggle.vk && ctrlHeld && !config.hotkeyToggle.ctrl))) {
			SetEnabled(!_enabled);
		}
		a_triggerNow = pressed(config.hotkeyNext, kNext);
		a_triggerTest = pressed(config.hotkeyTest, kTest);
		if (pressed(config.hotkeyStreamerMode, kStreamerMode)) {
			ToggleStreamerMode();
		}
		if (pressed(config.hotkeyLogin, kLogin)) {
			if (config.ChatMessagesEnabled() && !config.clientId.empty()) {
				TwitchAuth::Get().RequestRelogin();
			} else {
				logger::info("Twitch login hotkey ignored: needs sChannel, bChatMessages = 1 and sClientId");
			}
		}
		if (pressed(config.hotkeySpiritAsh, kSpiritAsh)) {
			_wantSpiritAsh = !_wantSpiritAsh;
			SetToggle(_spiritAshOn, _wantSpiritAsh, { "SpiritAshAnywhere", "SpiritAshAnywhereRange" }, "Geisterasche überall", "Spirit Ashes Anywhere", true);
			CheckSpiritAsh();
		}
		if (pressed(config.hotkeyNoMimic, kNoMimic)) {
			_wantNoMimic = !_wantNoMimic;
			SetToggle(_noMimicOn, _wantNoMimic, { "NoMimic" }, "Keine Mimic-Träne", "No Mimic Tear", true);
		}
	}

	void Controller::ToggleStreamerMode()
	{
		_streamerMode = !_streamerMode;
		CrashLog::Event(_streamerMode ? "HUD: OBS only" : "HUD: in game");
	}

	// ---------------------------------------------------------------------
	// Permanent toggles (param / code patches that stay on while the game runs)
	// ---------------------------------------------------------------------

	void Controller::ApplyToggles()
	{
		if (_togglesApplied) {
			return;
		}
		_togglesApplied = true;
		if (_wantSpiritAsh || _spiritAshOn) {
			SetToggle(_spiritAshOn, _wantSpiritAsh, { "SpiritAshAnywhere", "SpiritAshAnywhereRange" }, "Geisterasche überall", "Spirit Ashes Anywhere", false);
			CheckSpiritAsh();
		}
		if (_wantNoMimic || _noMimicOn) {
			SetToggle(_noMimicOn, _wantNoMimic, { "NoMimic" }, "Keine Mimic-Träne", "No Mimic Tear", false);
		}
	}

	void Controller::GiveSpiritBell(float a_delta)
	{
		if (!Config::Get().giveSpiritBell || _bellDone || _bellFailed) {
			return;
		}
		_bellTimer += a_delta;
		if (_bellTimer < (_bellGiven ? 11.0f : 8.0f)) {
			return;  // not right after the loading screen
		}
		const auto owned = Game::HasKeyItem(kBell);
		if (!owned) {
			logger::warn("Spirit Calling Bell: key items not readable");
			_bellFailed = true;
		} else if (*owned) {
			// the flag the game sets when Renna hands it over
			const bool flag = Game::SetEventFlag(kBellFlag, true);
			logger::info("Spirit Calling Bell: owned{}, event flag {} {}", _bellGiven ? " (given by the mod)" : "", kBellFlag, flag ? "set" : "not available");
			_bellDone = true;
		} else if (_bellGiven) {
			logger::warn("Spirit Calling Bell: given, but it did not arrive");
			_bellFailed = true;
		} else {
			const Game::ItemGrant grant{ kBell, 1 };
			_bellGiven = Game::GiveItems({ &grant, 1 });
			_bellFailed = !_bellGiven;
			logger::info("Spirit Calling Bell: missing, {}", _bellGiven ? "giving it" : "could not give it");
		}
	}

	void Controller::CheckSpiritAsh()
	{
		if (!_spiritAshOn) {
			return;
		}
		// The game has two more conditions besides the Rebirth Monument: the Spirit Calling Bell and the cost.
		constexpr std::int32_t  kMimicTear = 207000;
		constexpr std::uint32_t kConsumeHp = 0x82;  // EquipParamGoods consumeHP

		const auto bell = Game::HasKeyItem(kBell);
		const auto hp = Offsets::Get<std::int32_t>("PlayerHp");
		const auto maxHp = Offsets::Get<std::int32_t>("PlayerMaxHp");
		const auto cost = Patches::ReadParamInt16("EquipParamGoods", kMimicTear, kConsumeHp);
		logger::info("Spirit ashes: Spirit Calling Bell {}, HP {}/{}, Mimic Tear costs {} HP, 'no Mimic Tear' {}",
			!bell ? "unknown" : *bell ? "owned" : "MISSING", hp.value_or(-1), maxHp.value_or(-1), cost.value_or(-1),
			Patches::IsApplied("NoMimic") ? "ON" : "off");

		const std::string title(Tr("Geisterasche überall", "Spirit Ashes Anywhere"));
		if (bell && !*bell) {
			Toast(title, std::string(Tr("Aktiviert, aber dir fehlt die Geisterglocke (Spirit Calling Bell)", "Enabled, but you don't have the Spirit Calling Bell")), true);
		} else if (Patches::IsApplied("NoMimic")) {
			Toast(title, std::string(Tr("Aktiviert, aber „Keine Mimic-Träne“ sperrt die Mimic-Träne", "Enabled, but \"No Mimic Tear\" blocks the Mimic Tear")), true);
		} else if (hp && cost && *cost > 0 && *hp <= *cost) {
			Toast(title, TrFormat("Aktiviert. Die Mimic-Träne kostet {} HP, du hast {}", "Enabled. The Mimic Tear costs {} HP, you have {}", *cost, *hp), true);
		}
	}

	void Controller::SetToggle(bool& a_state, bool a_on, std::initializer_list<std::string_view> a_patches, std::string_view a_name,
		std::string_view a_nameEn, bool a_announce)
	{
		if (!Game::PlayerLoaded()) {
			_togglesApplied = false;  // applied once the game runs
			return;
		}
		std::string error;
		bool        ok = true;
		for (const auto patch : a_patches) {
			if (a_on) {
				std::string patchError;
				const bool  available = Patches::CodeAvailable(patch) || Patches::ParamAvailable(patch);
				if (!available || !Patches::Apply(patch, Patches::Owner::kToggle, patchError)) {
					ok = false;
					error = available ? patchError : std::format("'{}' not available", patch);
				}
			} else {
				Patches::Revert(patch, Patches::Owner::kToggle);
			}
		}
		a_state = a_on && ok;
		CrashLog::Event(std::format("Toggle '{}': {}", a_nameEn, !ok ? "failed" : a_state ? "on" : "off"));
		if (!ok) {
			logger::warn("Toggle '{}' failed: {}", a_nameEn, error);
		}
		if (a_announce || !ok) {
			Toast(std::string(Tr(a_name, a_nameEn)),
				!ok   ? std::string(Tr("Nicht verfügbar in dieser Spielversion", "Not available in this game version")) :
				a_on  ? std::string(Tr("Aktiviert", "Enabled")) :
				        std::string(Tr("Deaktiviert", "Disabled")),
				!ok);
		}
	}

	// ---------------------------------------------------------------------
	// Effects
	// ---------------------------------------------------------------------

	void Controller::TickActive(float a_delta)
	{
		for (auto& active : _active) {
			active.remaining -= a_delta;
			if (active.effect->IsTimed() && active.remaining > 0.0f) {
				Guarded(active.effect, "Tick", [&] { active.effect->Tick(a_delta); });
			}
		}

		for (auto it = _active.begin(); it != _active.end();) {
			if (it->remaining <= 0.0f) {
				StopEffect(*it);
				it = _active.erase(it);
			} else {
				++it;
			}
		}
	}

	bool Controller::OnCooldown(const Effect* a_effect) const
	{
		const auto it = _lastStart.find(a_effect);
		return it != _lastStart.end() &&
		       std::chrono::steady_clock::now() - it->second < std::chrono::duration<float>(a_effect->cooldown);
	}

	bool Controller::IsCandidate(Effect* a_effect) const
	{
		return a_effect->weight > 0 && a_effect != _lastEffect && !IsActive(a_effect) && !IsGroupActive(a_effect) &&
		       !OnCooldown(a_effect) && a_effect->IsAvailable();
	}

	Effect* Controller::PickEffect(std::span<Effect* const> a_exclude)
	{
		std::vector<Effect*> candidates;
		for (const auto& effect : _effects) {
			if (IsCandidate(effect.get()) && std::ranges::find(a_exclude, effect.get()) == a_exclude.end()) {
				candidates.push_back(effect.get());
			}
		}

		while (!candidates.empty()) {
			std::int64_t total = 0;
			for (const auto effect : candidates) {
				total += effect->weight;
			}
			auto roll = Rng::Int64(1, total);
			auto it = candidates.begin();
			for (; it != candidates.end(); ++it) {
				roll -= (*it)->weight;
				if (roll <= 0) {
					break;
				}
			}
			if (it == candidates.end()) {
				it = std::prev(candidates.end());
			}

			const auto effect = *it;
			bool       canStart = false;
			Guarded(effect, "CanStart", [&] { canStart = effect->CanStart(); });
			if (canStart) {
				return effect;
			}
			candidates.erase(it);
		}
		// Avoid repeats while another effect can run. Never add a repeat to fill a vote.
		if (a_exclude.empty() && _lastEffect && !OnCooldown(_lastEffect) && IsStartable(_lastEffect)) {
			return _lastEffect;
		}
		return nullptr;
	}

	bool Controller::IsStartable(Effect* a_effect)
	{
		if (a_effect->weight <= 0 || IsActive(a_effect) || IsGroupActive(a_effect) || !a_effect->IsAvailable()) {
			return false;
		}
		bool canStart = false;
		Guarded(a_effect, "CanStart", [&] { canStart = a_effect->CanStart(); });
		return canStart;
	}

	void Controller::TriggerNext()
	{
		if (Config::Get().VotingEnabled()) {
			FinishVoteRound();
		} else {
			TriggerRandom();
		}
	}

	void Controller::TriggerRandom()
	{
		if (const auto effect = PickEffect()) {
			StartEffect(effect);
		} else {
			logger::info("No effect could be started right now");
		}
	}

	void Controller::TriggerTest()
	{
		if (_effects.empty()) {
			return;
		}
		// Test mode hotkey: walk through every effect in order, ignoring weights and cooldowns.
		for (std::size_t tries = 0; tries < _effects.size(); ++tries) {
			const auto effect = _effects[_testIndex % _effects.size()].get();
			++_testIndex;
			if (IsActive(effect)) {
				continue;
			}
			if (!effect->IsAvailable()) {
				logger::info("[Test] '{}' skipped: not available ({})", effect->Info().id, effect->MissingRequirements());
				continue;
			}
			bool canStart = false;
			Guarded(effect, "CanStart", [&] { canStart = effect->CanStart(); });
			if (!canStart) {
				logger::info("[Test] '{}' skipped: cannot start here", effect->Info().id);
				continue;
			}
			logger::info("[Test] #{} '{}'", (_testIndex - 1) % _effects.size() + 1, effect->Info().id);
			StartEffect(effect);
			return;
		}
	}

	bool Controller::StartEffect(Effect* a_effect)
	{
		// Effects that share a group never run together. Random picks and votes skip them while the other one
		// runs; only the test mode gets here with such an effect, then the running one ends first.
		for (auto it = _active.begin(); it != _active.end();) {
			if (it->effect->IsTimed() && it->effect->SharesGroup(*a_effect)) {
				logger::info("'{}' ends '{}' (same group)", a_effect->Info().id, it->effect->Info().id);
				StopEffect(*it);
				it = _active.erase(it);
			} else {
				++it;
			}
		}

		const auto serial = _nextSerial++;
		CrashLog::Event(std::format("Starting #{} {}", serial, a_effect->Info().id));
		if (!Guarded(a_effect, "Start", [&] { a_effect->Start(); })) {
			CrashLog::Event(std::format("Start failed for #{} {}", serial, a_effect->Info().id));
			return false;
		}
		const float duration = a_effect->IsTimed() ? a_effect->duration : Config::Get().instantDisplayTime;
		_active.insert(_active.begin(), ActiveEffect{ a_effect, serial, duration, duration });
		_lastEffect = a_effect;
		_lastStart[a_effect] = std::chrono::steady_clock::now();
		++_triggerCount;
		CrashLog::Event(std::format("Started #{} {} ({:.1f}s, {} in list)", serial, a_effect->Info().id,
			a_effect->IsTimed() ? duration : 0.0f, _active.size()));
		return true;
	}

	void Controller::StopEffect(ActiveEffect& a_active)
	{
		CrashLog::Event(std::format("{} #{} {}", a_active.effect->IsTimed() ? "Stopping" : "Removing from HUD",
			a_active.serial, a_active.effect->Info().id));
		if (a_active.effect->IsTimed()) {
			Guarded(a_active.effect, "Stop", [&] { a_active.effect->Stop(); });
		}
	}

	void Controller::SetEnabled(bool a_enabled)
	{
		_enabled = a_enabled;
		CrashLog::Event(_enabled ? "Chaos resumed" : "Chaos paused");
		if (_enabled) {
			const int seconds = static_cast<int>(std::ceil(std::max(0.0f, Config::Get().effectInterval - _timer)));
			Toast(std::string(Tr("Das Chaos geht weiter", "Chaos resumes")), TrFormat("Nächster Effekt in {} s", "Next effect in {} s", seconds));
		} else {
			StopActive();  // paused means back to normal: nobody stays frozen or in slow motion
			std::lock_guard lock(_toastLock);
			_toast = {};  // the "paused" banner takes its place
		}
	}

	void Controller::StopActive()
	{
		for (auto& active : _active) {
			StopEffect(active);
		}
		_active.clear();
	}

	void Controller::StopAll()
	{
		StopActive();
		_lastEffect = nullptr;
		CloseVoteRound();
	}

	void Controller::Reset()
	{
		const CrashLog::Scope step("Reset");
		CrashLog::Event("Reset: stopping all effects and clearing cooldowns");
		StopAll();
		_lastStart.clear();
		_timer = 0.0f;
		const bool warp = Config::Get().resetWarpToStart && Game::CanWarp();
		Toast(std::string(Tr("Zurückgesetzt", "Reset")),
			warp ? std::string(Tr("Alle Effekte beendet · Warp zum ersten Schritt", "All effects ended · warping to The First Step")) :
				   std::string(Tr("Alle Effekte beendet, Abklingzeiten gelöscht", "All effects ended, cooldowns cleared")));
		if (warp && !Game::WarpToGrace(Catalogs::kStartGrace)) {
			logger::warn("Reset: warp to The First Step failed");
		}
	}

	// ---------------------------------------------------------------------
	// Twitch voting
	// ---------------------------------------------------------------------

	void Controller::OpenVoteRound()
	{
		const auto& config = Config::Get();

		std::vector<Effect*> options;
		for (int i = 0; i < 3; ++i) {
			if (const auto effect = PickEffect(options)) {
				options.push_back(effect);
			}
		}
		if (options.empty()) {
			return;  // nothing can start right now, try again next update
		}
		if (config.randomEffectOption) {
			options.push_back(nullptr);
		}

		_vote.id = ++_voteRounds;
		_vote.options = std::move(options);
		const auto mode = config.randomVoteNumbers ? VoteNumberMode::kRandom :
		                  config.alternateVoteNumbers ? VoteNumberMode::kAlternating : VoteNumberMode::kFixed;
		_vote.numbers = VoteBox::Get().Open(_vote.options.size(), config.randomEffectOption ? 4 : 3, mode);
		_vote.open = true;

		std::string names;
		for (std::size_t i = 0; i < _vote.options.size(); ++i) {
			const auto option = _vote.options[i];
			names += std::format("{}{}={}", i ? ", " : "", _vote.numbers[i], option ? option->Info().id : "random"sv);
		}
		logger::info("Vote #{}: {}", _vote.id, names);

		if (config.ChatMessagesEnabled()) {
			std::string message{ Tr("Chaos-Abstimmung:", "Chaos vote:") };
			for (std::size_t i = 0; i < _vote.options.size(); ++i) {
				const auto option = _vote.options[i];
				message += std::format("{}{} = {}", i == 0 ? " " : " | ", _vote.numbers[i],
					option ? option->Name() : Tr("Zufälliger Effekt", "Random effect"));
			}
			message += Tr(" – schreibt die Zahl in den Chat!", " – type the number in chat!");
			TwitchChat::Get().QueueMessage(std::move(message));
		}
	}

	void Controller::FinishVoteRound()
	{
		if (!_vote.open) {
			TriggerRandom();
			OpenVoteRound();
			return;
		}

		const auto& config = Config::Get();
		const auto  tally = VoteBox::Get().GetTally();
		const auto  optionCount = _vote.options.size();
		const auto  votesFor = [&](std::size_t a_index) {
			return a_index < tally.counts.size() ? tally.counts[a_index] : 0;
		};

		// Rank the options. The first one that can still start wins.
		std::vector<std::size_t> order(optionCount);
		std::iota(order.begin(), order.end(), std::size_t{ 0 });
		Rng::Shuffle(order.begin(), order.end());  // random tie-break
		if (config.proportionalVoting && tally.total > 0) {
			std::vector<std::size_t> pool = order;
			order.clear();
			while (!pool.empty()) {
				int sum = 0;
				for (const auto index : pool) {
					sum += votesFor(index);
				}
				if (sum <= 0) {
					order.insert(order.end(), pool.begin(), pool.end());
					break;
				}
				int  roll = Rng::Int(1, sum);
				auto it = pool.begin();
				for (; it != pool.end(); ++it) {
					roll -= votesFor(*it);
					if (roll <= 0) {
						break;
					}
				}
				if (it == pool.end()) {
					it = std::prev(pool.end());
				}
				order.push_back(*it);
				pool.erase(it);
			}
		} else {
			std::ranges::stable_sort(order, std::greater{}, votesFor);
		}

		Effect* chosen = nullptr;
		int winnerVotes = 0;
		for (const auto index : order) {
			auto effect = _vote.options[index];
			if (!effect) {
				effect = PickEffect();  // "random effect" won
			}
			if (effect && IsStartable(effect)) {
				chosen = effect;
				winnerVotes = votesFor(index);
				break;
			}
		}
		if (!chosen) {
			chosen = PickEffect();
		}

		std::string counts;
		for (std::size_t i = 0; i < optionCount; ++i) {
			counts += std::format("{}{}", i ? "/" : "", votesFor(i));
		}
		logger::info("Vote #{} ended: votes {} ({} voters) -> {}", _vote.id, counts, tally.total, chosen ? chosen->Info().id : "nothing"sv);

		if (chosen && config.ChatMessagesEnabled() && config.chatWinnerMessage) {
			TwitchChat::Get().QueueMessage(tally.total == 0 ?
					TrFormat("Keine Stimmen, der Zufall wählt: {}", "No votes, chance picks: {}", chosen->Name()) :
					TrFormat("Gewonnen: {} ({} von {} Stimmen)", "Winner: {} ({} of {} votes)", chosen->Name(), winnerVotes, tally.total));
		}

		CloseVoteRound();
		if (chosen) {
			StartEffect(chosen);
		}
		OpenVoteRound();
	}

	void Controller::CloseVoteRound()
	{
		_vote.open = false;
		_vote.options.clear();
		_vote.numbers.clear();
		VoteBox::Get().Close();
	}

	bool Controller::IsActive(const Effect* a_effect) const
	{
		return std::ranges::any_of(_active, [&](const ActiveEffect& a) { return a.effect == a_effect; });
	}

	bool Controller::IsGroupActive(const Effect* a_effect) const
	{
		return std::ranges::any_of(_active, [&](const ActiveEffect& a) { return a.effect->IsTimed() && a.effect->SharesGroup(*a_effect); });
	}

	// ---------------------------------------------------------------------
	// HUD snapshot
	// ---------------------------------------------------------------------

	void Controller::Publish(bool a_visible, bool a_timerPaused)
	{
		const auto& config = Config::Get();

		HUDSnapshot snapshot;
		snapshot.streamerMode = _streamerMode;
		snapshot.published = std::chrono::system_clock::now();
		snapshot.visible = a_visible;
		snapshot.chaosEnabled = _enabled;
		snapshot.gamePaused = a_timerPaused;
		snapshot.progress = std::clamp(_timer / std::max(1.0f, config.effectInterval), 0.0f, 1.0f);
		snapshot.triggerCount = _triggerCount;
		if (_lastEffect) {
			snapshot.triggerAge = std::chrono::duration<float>(std::chrono::steady_clock::now() - _lastStart.at(_lastEffect)).count();
			snapshot.lastEffect = _lastEffect->Name();
			snapshot.lastEffectDescription = _lastEffect->Description();
		}
		snapshot.entries.reserve(_active.size());
		for (const auto& active : _active) {
			snapshot.entries.push_back(HUDEntry{
				active.serial,
				std::string(active.effect->Name()),
				active.effect->IsTimed(),
				active.total,
				std::max(0.0f, active.remaining) });
		}

		if (config.VotingEnabled() && config.showVotePanel && _vote.open) {
			auto&      vote = snapshot.vote;
			const auto tally = VoteBox::Get().GetTally();
			vote.shown = true;
			vote.round = _vote.id;
			vote.totalVotes = tally.total;
			vote.proportional = config.proportionalVoting;
			for (std::size_t i = 0; i < _vote.options.size(); ++i) {
				const auto option = _vote.options[i];
				vote.options.push_back(HUDVoteOption{
					_vote.numbers[i],
					std::string(option ? option->Name() : Tr("Zufälliger Effekt", "Random effect")),
					i < tally.counts.size() ? tally.counts[i] : 0 });
			}

			const auto status = TwitchChat::Get().GetStatus();
			vote.channel = status.channel;
			vote.retryIn = status.retryIn;
			switch (status.state) {
			case TwitchChat::State::kConnected:
				vote.link = HUDLink::kConnected;
				break;
			case TwitchChat::State::kRetrying:
				vote.link = HUDLink::kRetrying;
				break;
			default:
				vote.link = HUDLink::kConnecting;
				break;
			}

			if (!_streamerMode && config.ChatMessagesEnabled()) {
				const auto auth = TwitchAuth::Get().GetStatus();
				const auto key = config.hotkeyLogin.IsBound() ? std::format("[{}]", config.hotkeyLogin.DisplayName(IsEnglish())) :
				                                                std::string(Tr("die Login-Taste", "the login key"));
				const auto detail = auth.detail.empty() ? std::string{} : std::format(" ({})", auth.detail);
				switch (auth.state) {
				case TwitchAuth::State::kMissingClientId:
					vote.auth = HUDAuth::kProblem;
					vote.authText = Tr("Chatnachrichten: sClientId fehlt in der INI", "Chat messages: sClientId is missing in the INI");
					break;
				case TwitchAuth::State::kChecking:
					vote.auth = HUDAuth::kBusy;
					vote.authText = auth.detail.empty() ? std::string(Tr("Twitch-Anmeldung wird geprüft …", "Checking Twitch login …")) :
					                                      TrFormat("Twitch-Anmeldung: {}", "Twitch login: {}", auth.detail);
					break;
				case TwitchAuth::State::kWaitingForUser:
					vote.auth = HUDAuth::kBusy;
					vote.authText = Tr("Twitch-Anmeldung: bitte im Browser bestätigen", "Twitch login: please confirm in your browser");
					break;
				case TwitchAuth::State::kSignedIn:
					vote.auth = status.account.empty() ? HUDAuth::kBusy : HUDAuth::kOk;
					vote.authText = status.account.empty() ? TrFormat("Angemeldet als {} · verbinde …", "Signed in as {} · connecting …", auth.login) :
					                                         TrFormat("Angemeldet als {} · Chatnachrichten an", "Signed in as {} · chat messages on", auth.login);
					break;
				case TwitchAuth::State::kSignedOut:
					vote.auth = HUDAuth::kProblem;
					vote.authText = TrFormat("Nicht angemeldet{} · {} zum Anmelden", "Not signed in{} · {} to sign in", detail, key);
					break;
				default:
					break;
				}
			}
		}

		{
			std::lock_guard lock(_toastLock);
			snapshot.toast = _toast;
		}

		bool changed;
		{
			std::lock_guard lock(_snapshotLock);
			changed = _snapshot.InStream() != snapshot.InStream();
			_snapshot = std::move(snapshot);
		}
		if (changed) {
			_streamChanged.notify_one();
		}
	}
}
