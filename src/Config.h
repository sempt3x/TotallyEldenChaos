#pragma once

#include "Hotkey.h"

namespace Chaos
{
	// Settings from TotallyEldenChaos.ini (next to TotallyEldenChaos.dll). The config tool edits the same file.
	struct Config
	{
		// [General]
		float effectInterval{ 30.0f };      // seconds between two effects
		float timedDuration{ 90.0f };       // "normal" timed effects
		float shortDuration{ 30.0f };       // "short" timed effects
		float instantDisplayTime{ 12.0f };  // how long instant effects stay in the list
		bool  startEnabled{ true };
		// Language of the HUD and chat messages: "auto" (Windows language), "de" or "en"
		std::string language{ "auto" };
		bool        english{ false };       // resolved from language when the INI is loaded
		bool        backupSave{ true };     // copy ER0000.sl2 into a backup folder when the game starts
		int         backupsToKeep{ 10 };
		bool        resetWarpToStart{ true };  // the reset hotkey also warps to "The First Step"

		// [Hotkeys] - defaults avoid Elden Ring's own keys and anything a player presses while playing
		Hotkey hotkeyToggle{ 0x23 };                      // Ende: pause / resume chaos
		Hotkey hotkeyNext{ 0x22 };                        // Bild ab: next effect now (ends the vote early)
		Hotkey hotkeyTest{ 0x21 };                        // Bild auf: test mode, effects in fixed order
		Hotkey hotkeyLogin{ 0x2D };                       // Einfg: Twitch login / switch account
		Hotkey hotkeyReset{ 0x23, true };                 // Strg+Ende: stop everything, reset cooldowns (and warp)
		Hotkey hotkeySpiritAsh{ 0x77, true };             // Strg+F8: toggle "spirit ashes anywhere"
		Hotkey hotkeyNoMimic{ 0x78, true };               // Strg+F9: toggle "no Mimic Tear"
		Hotkey hotkeyStreamerMode{ 0x79, true };          // Strg+F10: switch the HUD between game and OBS

		// [Twitch]
		bool        twitchEnabled{ true };
		std::string twitchChannel;                 // login name, empty = no voting
		bool        proportionalVoting{ false };   // false: most votes wins, true: chance = share of votes
		bool        randomEffectOption{ false };   // adds "Zufälliger Effekt" as an extra option
		bool        alternateVoteNumbers{ false };  // every other vote uses 4-6 so late votes don't count for the wrong round
		bool        randomVoteNumbers{ false };    // random digits excluding the last round, overrides alternation
		bool        chatMessages{ false };         // post vote options into chat (needs a login)
		bool        chatWinnerMessage{ true };     // also post the winner
		std::string clientId{ "j9cmefqswt6ukk7caoy63k2ffbvixg" };  // Client ID of the mod's Twitch application (public, not a secret)
		bool        openBrowserForLogin{ true };

		[[nodiscard]] bool VotingEnabled() const { return twitchEnabled && !twitchChannel.empty(); }
		[[nodiscard]] bool ChatMessagesEnabled() const { return VotingEnabled() && chatMessages; }

		// [UI]
		bool          streamerMode{ false };
		float         uiScale{ 1.2f };
		std::string   fontFile;  // empty = the mod's own fonts (Fonts folder next to the DLL)
		bool          showTimerBar{ true };
		bool          showEffectList{ true };
		bool          showVotePanel{ true };
		bool          votePanelRight{ false };
		bool          showVoteDetails{ false };
		bool          showEffectBanner{ false };
		std::uint32_t accentColor{ kDefaultAccent };  // RRGGBB

		static constexpr std::uint32_t kDefaultAccent{ 0xC9A962 };  // Elden Ring gold

		// [Toggles] permanent changes while the game runs
		bool spiritAshAnywhere{ false };
		bool noMimic{ false };
		bool giveSpiritBell{ false };  // give the Spirit Calling Bell if the character does not have it

		// [Effects] effect id -> weight (0 = disabled), [Cooldowns] id -> seconds, [Durations] id -> seconds
		std::unordered_map<std::string, int>   effectWeights;
		std::unordered_map<std::string, float> effectCooldowns;
		std::unordered_map<std::string, float> effectDurations;

		static Config& Get();

		void Load();

		[[nodiscard]] int                  WeightFor(std::string_view a_id, int a_default) const;
		[[nodiscard]] std::optional<float> CooldownFor(std::string_view a_id) const;
		[[nodiscard]] std::optional<float> DurationFor(std::string_view a_id) const;
	};
}
