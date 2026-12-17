#pragma once

#include "Effects/Effect.h"
#include "HUDTypes.h"

namespace Chaos
{
	// Runs the chaos on its own thread (about 60 updates per second): timer, effects, Twitch votes, hotkeys.
	// Elden Ring has no script extender with a main-thread task queue; every game access of the mod is
	// guarded, and the game functions used (warp, items, animation) work from any thread.
	class Controller
	{
	public:
		static Controller& Get();

		void Init();   // after Config, offsets.json and teleports.json are loaded
		void Start();  // starts the controller thread

		// --- any thread --------------------------------------------------------------------------
		[[nodiscard]] HUDSnapshot GetSnapshot();
		void                      SetGameWindow(void* a_hwnd) { _window.store(a_hwnd); }
		void                      Toast(std::string a_title, std::string a_text, bool a_warning = false);

	private:
		friend void TestController();

		struct ActiveEffect
		{
			Effect*       effect;
			std::uint64_t serial;
			float         total;
			float         remaining;
		};

		struct VoteRound
		{
			std::uint64_t        id{ 0 };
			std::vector<Effect*> options;  // nullptr = "random effect" option
			int                  firstNumber{ 1 };
			bool                 open{ false };
		};

		enum HotkeySlot : std::size_t
		{
			kToggle,
			kNext,
			kTest,
			kLogin,
			kReset,
			kSpiritAsh,
			kNoMimic,
			kStreamerMode,
			kHotkeyCount
		};

		Controller() = default;

		void Run();
		void RunStream();
		void ToggleStreamerMode();
		void Update(float a_delta);
		void HandleHotkeys(bool& a_triggerNow, bool& a_triggerTest, bool& a_reset);
		void TickActive(float a_delta);
		void TriggerNext();
		void TriggerRandom();
		void TriggerTest();
		bool StartEffect(Effect* a_effect);
		void StopEffect(ActiveEffect& a_active);
		void SetEnabled(bool a_enabled);  // pause / resume; pausing ends the running effects
		void StopActive();
		void StopAll();
		void Reset();
		void ApplyToggles();
		void GiveSpiritBell(float a_delta);
		void CheckSpiritAsh();  // spirit ashes anywhere is on: says what else keeps them greyed out
		void SetToggle(bool& a_state, bool a_on, std::initializer_list<std::string_view> a_patches, std::string_view a_name,
			std::string_view a_nameEn, bool a_announce);
		void Publish(bool a_visible, bool a_timerPaused);

		void OpenVoteRound();
		void FinishVoteRound();
		void CloseVoteRound();

		[[nodiscard]] Effect* PickEffect(std::span<Effect* const> a_exclude = {});
		[[nodiscard]] bool    IsCandidate(Effect* a_effect) const;  // without CanStart
		[[nodiscard]] bool    IsStartable(Effect* a_effect);
		[[nodiscard]] bool    IsActive(const Effect* a_effect) const;
		[[nodiscard]] bool    IsGroupActive(const Effect* a_effect) const;
		[[nodiscard]] bool    OnCooldown(const Effect* a_effect) const;
		[[nodiscard]] void*   GameWindow();

		// controller-thread state
		EffectList                                                          _effects;
		std::vector<ActiveEffect>                                           _active;  // newest first
		std::unordered_map<const Effect*, std::chrono::steady_clock::time_point> _lastStart;
		float                                                               _timer{ 0.0f };
		bool                                                                _enabled{ true };
		bool                                                                _streamerMode{ false };
		bool                                                                _lastInWorld{ false };
		bool                                                                _togglesApplied{ false };
		bool                                                                _spiritAshOn{ false };
		bool                                                                _noMimicOn{ false };
		bool                                                                _wantSpiritAsh{ false };
		bool                                                                _wantNoMimic{ false };
		float                                                               _bellTimer{ 0.0f };     // seconds since the character was loaded
		bool                                                                _bellGiven{ false };    // given, not yet checked
		bool                                                                _bellDone{ false };     // nothing more to do for this character
		bool                                                                _bellFailed{ false };   // did not arrive: no more tries
		std::uint64_t                                                       _nextSerial{ 1 };
		std::uint64_t                                                       _triggerCount{ 0 };
		Effect*                                                             _lastEffect{ nullptr };
		std::size_t                                                         _testIndex{ 0 };
		std::array<bool, kHotkeyCount>                                      _hotkeyDown{};
		VoteRound                                                           _vote;
		std::uint64_t                                                       _voteRounds{ 0 };

		// shared state
		std::atomic<void*> _window{ nullptr };
		std::thread        _thread;
		std::mutex         _snapshotLock;
		std::condition_variable _streamChanged;
		HUDSnapshot        _snapshot;
		std::mutex         _toastLock;
		HUDToast           _toast;
	};
}
