#pragma once

#include "HUDTypes.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

struct ImDrawList;
struct ImFont;

namespace Chaos
{
	// Match OBS.html. Only the screen resolution determines the size of the vote numbers.
	struct VoteLayout
	{
		VoteLayout(float a_width, float a_height, float a_zoom, bool a_right) :
			unit(a_height / 1080.0f),
			scale(std::min({ unit * a_zoom, a_width / 1070.0f, a_height / 620.0f })),
			right(a_right),
			edge(right ? a_width - 46.0f * scale : 46.0f * scale),
			// Keep the left column below Elden Ring's health, FP and stamina bars.
			top(right ? 100.0f * scale : 215.0f * unit),
			digitSize(36.0f * unit), nameSize(26.0f * scale),
			rowHeight(44.0f * std::max(scale, unit)), gap(8.0f * scale)
		{}

		[[nodiscard]] float Left(float a_width) const { return right ? edge - a_width : edge; }
		[[nodiscard]] float RowTop(std::size_t a_index) const { return top + static_cast<float>(a_index) * (rowHeight + gap); }

		[[nodiscard]] float Bottom(std::size_t a_count, int a_statusLines) const
		{
			if (!a_count) {
				return 0.0f;
			}
			const float status = a_statusLines ? gap + 24.0f * a_statusLines * scale : 0.0f;
			return RowTop(a_count - 1) + rowHeight + status;
		}

		// Right-aligned choices sit above the active effects. Keep their animation relative to the list.
		[[nodiscard]] float EffectOffset(std::size_t a_count, int a_statusLines = 0) const
		{
			return right && a_count ? Bottom(a_count, a_statusLines) + 24.0f * scale - 41.0f * scale : 0.0f;
		}

		float unit, scale;
		bool  right;
		float edge, top;
		float digitSize, nameSize, rowHeight, gap;
	};

	// Top timer, active effects on the right, compact Twitch choices and centered notifications.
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
		void DrawMessage(ImDrawList* a_drawList, float a_width, float a_y, float a_scale, std::string_view a_title,
			std::string_view a_text, float a_alpha, bool a_warning, bool a_banner);
		void DrawPausedBanner(ImDrawList* a_drawList, float a_width, float a_scale);
		void DrawEntries(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale, float a_delta, float a_offset);
		void DrawVotePanel(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, const VoteLayout& a_layout, float a_delta);

		ImFont*             _font{ nullptr };        // body text
		ImFont*             _fontHeader{ nullptr };  // headings
		ImFont*             _fontVote{ nullptr };    // bold vote numbers and names
		ImFont*             _fontEffect{ nullptr };  // custom font or the wider extra-bold face
		std::vector<Visual> _visuals;                // newest first
		float               _flash{ 0.0f };
		float               _time{ 0.0f };
		std::uint64_t       _lastTrigger{ 0 };

		std::uint64_t _toastSerial{ 0 };
		float         _toastAge{ 1000.0f };

		// vote panel animation
		std::uint64_t _voteRound{ 0 };
		float         _voteAge{ 0.0f };
	};
}
