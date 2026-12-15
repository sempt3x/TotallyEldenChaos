#pragma once

#include "HUDTypes.h"

#include <array>

struct ImDrawList;
struct ImFont;

namespace Chaos
{
	// Draws the chaos UI with the layout of Totally Skyrim Chaos in the look of Elden Ring's own interface:
	// cream and gold serif text on soft black gradients, thin golden lines that fade out at both ends,
	// boss-health-bar style meters and the highlight band of the game's menus.
	//   top:    timer bar until the next effect, across the whole screen
	//   right:  active effects with their remaining time
	//   left:   Twitch vote (only with a channel), below the player's HP / FP / stamina bars
	//   center: messages (toggles, reset) and, if switched on, a golden banner when an effect starts
	class HUD
	{
	public:
		void LoadFonts();  // needs a current ImGui context
		void Draw(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_height, float a_delta);

	private:
		struct Visual
		{
			HUDEntry entry;
			float    age{ 0.0f };
			float    fadeOut{ 0.0f };  // > 0 once the effect left the list
			float    y{ -1.0f };
			bool     present{ true };
		};

		void SyncVisuals(const HUDSnapshot& a_snapshot, float a_delta);
		void DrawTimerBar(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale);
		void DrawEntries(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale, float a_delta);
		void DrawBanner(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_height, float a_scale, float a_delta);
		void DrawToast(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_height, float a_scale, float a_delta);
		void DrawPausedBanner(ImDrawList* a_drawList, float a_width, float a_scale);
		void DrawVotePanel(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_scale, float a_delta);

		ImFont* _title{ nullptr };     // Cinzel SemiBold: banners, headings (the capitals of Elden Ring's titles)
		ImFont* _caps{ nullptr };      // Cinzel Regular: small labels
		ImFont* _body{ nullptr };      // EB Garamond: descriptions, numbers
		ImFont* _emphasis{ nullptr };  // EB Garamond Medium: effect names

		std::vector<Visual> _visuals;  // newest first
		float               _flash{ 0.0f };
		float               _time{ 0.0f };
		std::uint64_t       _lastTrigger{ 0 };

		// banner when an effect starts
		float       _bannerAge{ 1000.0f };
		std::string _bannerTitle;
		std::string _bannerText;

		// messages
		std::uint64_t _toastSerial{ 0 };
		float         _toastAge{ 1000.0f };

		// vote panel animation
		std::uint64_t        _voteRound{ 0 };
		float                _voteAge{ 0.0f };
		std::array<float, 8> _voteShare{};  // displayed share per option, eases toward the real value
	};
}
