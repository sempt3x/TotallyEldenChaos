#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace Chaos
{
	// What the HUD needs for one frame (copied from the controller thread to the render thread).
	struct HUDEntry
	{
		std::uint64_t serial{ 0 };
		std::string   name;
		bool          timed{ false };
		float         total{ 1.0f };
		float         remaining{ 0.0f };
	};

	struct HUDVoteOption
	{
		int         number{ 0 };  // what chat has to type
		std::string name;
		int         votes{ 0 };
	};

	enum class HUDLink : std::uint8_t
	{
		kConnecting,
		kConnected,
		kRetrying,
	};

	enum class HUDAuth : std::uint8_t
	{
		kNone,     // chat messages off: no login line
		kBusy,     // checking / waiting for the browser login
		kOk,       // signed in
		kProblem,  // signed out, expired, client ID missing
	};

	struct HUDVote
	{
		bool                       shown{ false };
		std::uint64_t              round{ 0 };  // changes with every new set of options
		std::vector<HUDVoteOption> options;
		int                        totalVotes{ 0 };
		bool                       proportional{ false };
		HUDLink                    link{ HUDLink::kConnecting };
		std::string                channel;
		int                        retryIn{ 0 };
		HUDAuth                    auth{ HUDAuth::kNone };
		std::string                authText;  // in the HUD language, ready to draw
	};

	// a short message in the middle of the screen (toggle switched, reset, problems at start)
	struct HUDToast
	{
		std::uint64_t serial{ 0 };  // changes with every new message
		std::string   title;
		std::string   text;
		bool          warning{ false };
	};

	struct HUDSnapshot
	{
		bool                  streamerMode{ false };
		std::chrono::system_clock::time_point published{};
		float                 triggerAge{ 0.0f };
		bool                  visible{ false };       // the player character is loaded (no title / loading screen)
		bool                  chaosEnabled{ true };   // the pause hotkey toggles this
		bool                  gamePaused{ false };    // timer stands still (player dead)
		float                 progress{ 0.0f };       // 0..1 until the next effect
		std::uint64_t         triggerCount{ 0 };      // increments on every new effect (HUD flash and banner)
		std::string           lastEffect;             // name of the effect that started last (banner)
		std::string           lastEffectDescription;
		std::vector<HUDEntry> entries;                // newest first
		HUDVote               vote;
		HUDToast              toast;

		[[nodiscard]] bool InGame() const { return visible && !streamerMode; }
		[[nodiscard]] bool InStream() const { return visible && streamerMode; }
	};
}
