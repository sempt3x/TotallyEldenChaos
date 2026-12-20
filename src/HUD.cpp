#include "HUD.h"

#include "Config.h"
#include "Lang.h"
#include "Paths.h"

#include <array>
#include <imgui.h>

namespace Chaos
{
	namespace
	{
		constexpr float kAppearTime = 0.35f;
		constexpr float kFadeOutTime = 0.5f;
		constexpr float kFlashTime = 0.9f;
		constexpr float kToastTime = 4.0f;

		struct Color
		{
			float r, g, b;
		};

		constexpr Color FromRgb(std::uint32_t rgb)
		{
			return { static_cast<float>((rgb >> 16) & 0xFF), static_cast<float>((rgb >> 8) & 0xFF), static_cast<float>(rgb & 0xFF) };
		}

		// Match OBS.html. Only the meter fill follows the user's accent setting.
		constexpr Color kIvory = FromRgb(0xF7F1DE);
		constexpr Color kText = FromRgb(0xE2D9C1);
		constexpr Color kMuted = FromRgb(0xBEB39A);
		constexpr Color kDim = FromRgb(0x786F59);
		constexpr Color kGold = FromRgb(Config::kDefaultAccent);
		constexpr Color kGoldBright = FromRgb(0xF2D58A);
		constexpr Color kWarning = FromRgb(0xFF977F);
		constexpr Color kPanel = FromRgb(0x0B0B08);
		constexpr Color kBlack = FromRgb(0x000000);

		Color Scale(Color a_color, float a_factor)
		{
			return { a_color.r * a_factor, a_color.g * a_factor, a_color.b * a_factor };
		}

		Color Mix(Color a_from, Color a_to, float a_t)
		{
			return { a_from.r + (a_to.r - a_from.r) * a_t, a_from.g + (a_to.g - a_from.g) * a_t, a_from.b + (a_to.b - a_from.b) * a_t };
		}

		ImU32 Col(Color a_color, float a_alpha)
		{
			const auto c = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 255.0f)); };
			return IM_COL32(c(a_color.r), c(a_color.g), c(a_color.b), c(a_alpha * 255.0f));
		}

		float Clamp01(float a_value) { return std::clamp(a_value, 0.0f, 1.0f); }

		float EaseOutCubic(float a_t)
		{
			const float t = 1.0f - Clamp01(a_t);
			return 1.0f - t * t * t;
		}

		float SmoothStep(float a_t)
		{
			const float t = Clamp01(a_t);
			return t * t * (3.0f - 2.0f * t);
		}

		// fade in over a_in, hold, fade out over the last a_out seconds of a_total
		float Envelope(float a_age, float a_total, float a_in, float a_out)
		{
			if (a_age < 0.0f || a_age > a_total) {
				return 0.0f;
			}
			return SmoothStep(a_age / a_in) * SmoothStep((a_total - a_age) / a_out);
		}

		// Upper-case for UTF-8 text incl. German umlauts (Latin-1 range), ß -> SS.
		std::string ToUpper(std::string_view a_text)
		{
			std::string result;
			result.reserve(a_text.size() + 4);
			for (std::size_t i = 0; i < a_text.size(); ++i) {
				const auto c = static_cast<unsigned char>(a_text[i]);
				if (c < 0x80) {
					result.push_back(static_cast<char>(std::toupper(c)));
				} else if (c == 0xC3 && i + 1 < a_text.size()) {
					const auto next = static_cast<unsigned char>(a_text[i + 1]);
					if (next == 0x9F) {  // ß
						result += "SS";
					} else if (next >= 0xA0 && next <= 0xBE && next != 0xB7) {  // à..þ (without ÷)
						result.push_back(static_cast<char>(c));
						result.push_back(static_cast<char>(next - 0x20));
					} else {
						result.push_back(static_cast<char>(c));
						result.push_back(static_cast<char>(next));
					}
					++i;
				} else {
					result.push_back(static_cast<char>(c));
				}
			}
			return result;
		}

		std::size_t Utf8Length(unsigned char a_lead)
		{
			if (a_lead < 0x80) {
				return 1;
			}
			if ((a_lead >> 5) == 0x6) {
				return 2;
			}
			if ((a_lead >> 4) == 0xE) {
				return 3;
			}
			if ((a_lead >> 3) == 0x1E) {
				return 4;
			}
			return 1;
		}

		template <class F>
		void ForEachGlyph(std::string_view a_text, F&& a_fn)
		{
			for (std::size_t i = 0; i < a_text.size();) {
				const auto length = std::min(Utf8Length(static_cast<unsigned char>(a_text[i])), a_text.size() - i);
				a_fn(a_text.data() + i, a_text.data() + i + length);
				i += length;
			}
		}

		float SpacedTextWidth(ImFont* a_font, float a_size, std::string_view a_text, float a_spacing)
		{
			float width = 0.0f;
			ForEachGlyph(a_text, [&](const char* a_begin, const char* a_end) {
				width += a_font->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_begin, a_end).x + a_spacing;
			});
			return a_text.empty() ? 0.0f : width - a_spacing;
		}

		// Keep text legible against bright scenery with a dark halo and drop shadow.
		void DrawSpacedText(ImDrawList* a_drawList, ImFont* a_font, float a_size, ImVec2 a_pos, ImU32 a_color,
			float a_alpha, std::string_view a_text, float a_spacing, float a_halo)
		{
			const ImU32 shadow = Col(kBlack, 0.60f * a_alpha);
			const ImU32 halo = Col(kBlack, 0.32f * a_alpha);
			static constexpr std::array<ImVec2, 8> kDirs{ ImVec2{ -1, 0 }, ImVec2{ 1, 0 }, ImVec2{ 0, -1 }, ImVec2{ 0, 1 },
				ImVec2{ -0.7f, -0.7f }, ImVec2{ 0.7f, -0.7f }, ImVec2{ -0.7f, 0.7f }, ImVec2{ 0.7f, 0.7f } };

			float x = a_pos.x;
			ForEachGlyph(a_text, [&](const char* a_begin, const char* a_end) {
				const float advance = a_font->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_begin, a_end).x;
				a_drawList->AddText(a_font, a_size, { x + a_halo * 0.6f, a_pos.y + a_halo * 1.5f }, shadow, a_begin, a_end);
				for (const auto& dir : kDirs) {
					a_drawList->AddText(a_font, a_size, { x + dir.x * a_halo, a_pos.y + dir.y * a_halo }, halo, a_begin, a_end);
				}
				a_drawList->AddText(a_font, a_size, { x, a_pos.y }, a_color, a_begin, a_end);
				x += advance + a_spacing;
			});
		}

		void Diamond(ImDrawList* a_drawList, ImVec2 a_center, float a_radius, ImU32 a_color)
		{
			a_drawList->AddQuadFilled(
				{ a_center.x, a_center.y - a_radius },
				{ a_center.x + a_radius, a_center.y },
				{ a_center.x, a_center.y + a_radius },
				{ a_center.x - a_radius, a_center.y },
				a_color);
		}

		// Horizontal gradient of one color: a_alphaA at a_xa, a_alphaB at a_xb (either order).
		void HGradient(ImDrawList* a_drawList, float a_xa, float a_xb, float a_y0, float a_y1, Color a_color, float a_alphaA, float a_alphaB)
		{
			if (a_xa > a_xb) {
				std::swap(a_xa, a_xb);
				std::swap(a_alphaA, a_alphaB);
			}
			const ImU32 a = Col(a_color, a_alphaA);
			const ImU32 b = Col(a_color, a_alphaB);
			a_drawList->AddRectFilledMultiColor({ a_xa, a_y0 }, { a_xb, a_y1 }, a, b, b, a);
		}

		// A thin separator that fades out at both ends.
		void FadeLine(ImDrawList* a_drawList, float a_x0, float a_x1, float a_y, float a_thickness, Color a_color, float a_alpha)
		{
			const float mid = (a_x0 + a_x1) * 0.5f;
			const float half = a_thickness * 0.5f;
			HGradient(a_drawList, a_x0, mid, a_y - half, a_y + half, a_color, 0.0f, a_alpha);
			HGradient(a_drawList, mid, a_x1, a_y - half, a_y + half, a_color, a_alpha, 0.0f);
		}

		// A line that is solid at a_xSolid and fades out toward a_xClear.
		void FadeLineFrom(ImDrawList* a_drawList, float a_xSolid, float a_xClear, float a_y, float a_thickness, Color a_color, float a_alpha)
		{
			HGradient(a_drawList, a_xSolid, a_xClear, a_y - a_thickness * 0.5f, a_y + a_thickness * 0.5f, a_color, a_alpha, 0.0f);
		}

		// Soft panel behind labels and messages:
		// a_alphaLeft at the left edge, a_alphaRight at the right, fading out over a_fade at the top and bottom.
		void SoftPanel(ImDrawList* a_drawList, float a_x0, float a_x1, float a_y0, float a_y1, float a_alphaLeft, float a_alphaRight, float a_fade)
		{
			const float fade = std::min(a_fade, (a_y1 - a_y0) * 0.5f);
			a_drawList->AddRectFilledMultiColor({ a_x0, a_y0 + fade }, { a_x1, a_y1 - fade },
				Col(kPanel, a_alphaLeft), Col(kPanel, a_alphaRight), Col(kPanel, a_alphaRight), Col(kPanel, a_alphaLeft));

			// The top and bottom fades change in both directions. A rectangle is two triangles, so one
			// gradient over the whole width would show a diagonal seam: draw them in narrow columns instead.
			constexpr int kColumns = 16;
			const ImU32   clear = Col(kPanel, 0.0f);
			for (int i = 0; i < kColumns; ++i) {
				const float t0 = static_cast<float>(i) / kColumns;
				const float t1 = static_cast<float>(i + 1) / kColumns;
				const float x0 = a_x0 + (a_x1 - a_x0) * t0;
				const float x1 = a_x0 + (a_x1 - a_x0) * t1;
				const ImU32 c0 = Col(kPanel, a_alphaLeft + (a_alphaRight - a_alphaLeft) * t0);
				const ImU32 c1 = Col(kPanel, a_alphaLeft + (a_alphaRight - a_alphaLeft) * t1);
				a_drawList->AddRectFilledMultiColor({ x0, a_y0 }, { x1, a_y0 + fade }, clear, clear, c1, c0);
				a_drawList->AddRectFilledMultiColor({ x0, a_y1 - fade }, { x1, a_y1 }, c0, c1, clear, clear);
			}
		}

		// Flat top and bottom with pointed ends.
		void MeterShape(std::array<ImVec2, 6>& a_points, float a_left, float a_right, float a_cy, float a_height)
		{
			const float half = a_height * 0.5f;
			const float tip = std::min(a_height * 0.9f, (a_right - a_left) * 0.25f);
			a_points = { ImVec2{ a_left, a_cy }, ImVec2{ a_left + tip, a_cy - half }, ImVec2{ a_right - tip, a_cy - half },
				ImVec2{ a_right, a_cy }, ImVec2{ a_right - tip, a_cy + half }, ImVec2{ a_left + tip, a_cy + half } };
		}

		// Gold frame around a two-tone fill clipped to [a_fillLeft, a_fillRight].
		void DrawMeter(ImDrawList* a_drawList, float a_left, float a_right, float a_cy, float a_height,
			float a_fillLeft, float a_fillRight, Color a_fill, float a_alpha, float a_scale, float a_frameAlpha = 0.55f)
		{
			const float line = std::max(1.0f, a_scale);
			std::array<ImVec2, 6> shape;
			MeterShape(shape, a_left, a_right, a_cy, a_height);
			a_drawList->AddConvexPolyFilled(shape.data(), static_cast<int>(shape.size()), Col(kPanel, 0.55f * a_alpha));

			if (a_fillRight - a_fillLeft > 0.5f) {
				const float inset = std::max(1.5f, 1.6f * a_scale);
				std::array<ImVec2, 6> inner;
				MeterShape(inner, a_left + inset, a_right - inset, a_cy, a_height - 2.0f * inset);
				const float innerHalf = (a_height - 2.0f * inset) * 0.5f;

				a_drawList->PushClipRect({ a_fillLeft, a_cy - a_height }, { a_fillRight, a_cy + a_height }, true);
				a_drawList->AddConvexPolyFilled(inner.data(), static_cast<int>(inner.size()), Col(Scale(a_fill, 0.70f), 0.95f * a_alpha));
				a_drawList->PushClipRect({ a_fillLeft, a_cy - a_height }, { a_fillRight, a_cy - innerHalf * 0.1f }, true);
				a_drawList->AddConvexPolyFilled(inner.data(), static_cast<int>(inner.size()), Col(Mix(a_fill, kIvory, 0.2f), 0.9f * a_alpha));
				a_drawList->PopClipRect();
				a_drawList->AddLine({ a_left, a_cy - innerHalf * 0.45f }, { a_right, a_cy - innerHalf * 0.45f }, Col(kIvory, 0.40f * a_alpha), line);
				a_drawList->PopClipRect();
			}

			const ImU32 frame = Col(kGold, a_frameAlpha * a_alpha);
			a_drawList->AddPolyline(shape.data(), static_cast<int>(shape.size()), frame, ImDrawFlags_Closed, line);
			const float spike = std::max(4.0f, a_height * 1.1f);
			const ImU32 spikeColor = Col(kGold, a_frameAlpha * 0.8f * a_alpha);
			a_drawList->AddLine({ a_left - spike, a_cy }, { a_left, a_cy }, spikeColor, line);
			a_drawList->AddLine({ a_right, a_cy }, { a_right + spike, a_cy }, spikeColor, line);
		}

		// Use the same scale as ImGui when a fractional size uses a rounded font atlas entry.
		float FontAscent(ImFont* a_font, float a_size)
		{
			const auto* baked = a_font->GetFontBaked(a_size);
			return std::round(baked->Ascent * (a_size / baked->Size));
		}

		bool ShowLogin(const HUDVote& a_vote)
		{
			// A pending sign-in still needs the player's attention in compact mode.
			return !a_vote.authText.empty() && (Config::Get().showVoteDetails || a_vote.auth != HUDAuth::kOk);
		}
	}

	void HUD::LoadFonts()
	{
		// A recreated swap chain can bring a new ImGui context and invalidate every font.
		_font = _fontHeader = _fontVote = _fontEffect = nullptr;
		auto&      io = ImGui::GetIO();
		const auto fonts = Paths::FontsDir();

		const auto load = [&](const std::filesystem::path& a_path) -> ImFont* {
			std::error_code ec;
			if (a_path.empty() || !std::filesystem::exists(a_path, ec)) {
				return nullptr;
			}
			return io.Fonts->AddFontFromFileTTF(Paths::ToUtf8(a_path).c_str(), 32.0f);
		};

		// Vote options use a dedicated bold face even with a custom text font.
		if (const auto& custom = Config::Get().fontFile; !custom.empty()) {
			auto path = std::filesystem::path(reinterpret_cast<const char8_t*>(custom.c_str()));
			if (path.is_relative()) {
				path = Paths::ModDir() / path;
			}
			if ((_font = load(path))) {
				_fontHeader = _font;
				_fontEffect = _font;
				logger::info("HUD font: {}", Paths::ToUtf8(path));
			} else {
				logger::warn("Font '{}' not found, using the mod's own font", custom);
			}
		}

		// Bundled Barlow fonts (SIL Open Font License).
		if (!_font) {
			_font = load(fonts / "BarlowCondensed-Regular.ttf");
			_fontHeader = load(fonts / "BarlowCondensed-Medium.ttf");
			_fontEffect = load(fonts / "BarlowSemiCondensed-ExtraBold.ttf");
			if (_font) {
				logger::info("HUD font: Barlow Condensed ({})", Paths::ToUtf8(fonts));
			}
		}
		if (!_font) {
			logger::warn("Missing HUD fonts ({}), using Bahnschrift", Paths::ToUtf8(fonts));
			_font = load("C:\\Windows\\Fonts\\bahnschrift.ttf");
		}
		if (!_font) {
			logger::warn("No font found, using ImGui's default font");
			_font = io.Fonts->AddFontDefault();
		}
		if (!_fontHeader) {
			_fontHeader = _font;
		}
		_fontVote = load(fonts / "BarlowCondensed-Bold.ttf");
		if (!_fontVote) {
			_fontVote = _fontHeader;
		}
		if (!_fontEffect) {
			_fontEffect = _fontVote;
		}
	}

	void HUD::Draw(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_height, float a_delta)
	{
		if (!_font || a_width <= 0.0f || a_height <= 0.0f) {
			return;
		}
		_time += a_delta;
		const auto& config = Config::Get();
		const VoteLayout layout{ a_width, a_height, config.uiScale, config.votePanelRight };
		const float scale = layout.scale;

		// Startup warnings also appear on the title screen and in streamer mode.
		const auto& toast = a_snapshot.toast;
		if (toast.serial != _toastSerial) {
			_toastSerial = toast.serial;
			_toastAge = a_snapshot.streamerMode && !toast.warning ? 1000.0f : 0.0f;
		}
		_toastAge += a_delta;
		const float toastAlpha = Envelope(_toastAge, toast.warning ? kToastTime * 2.0f : kToastTime, 0.3f, 0.8f);
		if (toast.serial && (!a_snapshot.streamerMode || toast.warning) && toastAlpha > 0.005f) {
			DrawMessage(a_drawList, a_width, a_height * 0.175f, scale, toast.title, toast.text, toastAlpha, toast.warning, false);
		}
		if (!a_snapshot.InGame()) {
			_visuals.clear();
			_voteRound = 0;
			_lastTrigger = a_snapshot.triggerCount;
			_flash = 0.0f;
			return;
		}
		if (a_snapshot.triggerCount != _lastTrigger) {
			_flash = 1.0f;
			_lastTrigger = a_snapshot.triggerCount;
		}
		_flash = std::max(0.0f, _flash - a_delta / kFlashTime);

		// Keep the full zoom range for the timer and effects, even when the choices hit their size limit.
		const float zoom = layout.unit * config.uiScale;
		if (config.showTimerBar) {
			DrawTimerBar(a_drawList, a_snapshot, a_width, zoom);
		}
		if (!a_snapshot.chaosEnabled) {
			DrawPausedBanner(a_drawList, a_width, scale);
		}
		const auto& vote = a_snapshot.vote;
		const auto count = vote.shown ? vote.options.size() : 0;
		const int statusLines = static_cast<int>(config.showVoteDetails) + static_cast<int>(ShowLogin(vote));
		if (config.showEffectList) {
			DrawEntries(a_drawList, a_snapshot, a_width, zoom, a_delta, layout.EffectOffset(count, statusLines));
		}
		if (config.showEffectBanner && !a_snapshot.lastEffect.empty()) {
			const auto alpha = Envelope(a_snapshot.triggerAge, 3.4f, 0.45f, 0.9f);
			if (alpha > 0.005f) {
				const float y = std::max(0.30f * a_height, layout.Bottom(count, statusLines) + 76.0f * scale);
				DrawMessage(a_drawList, a_width, y, scale, a_snapshot.lastEffect, a_snapshot.lastEffectDescription, alpha, false, true);
			}
		}
		if (a_snapshot.vote.shown) {
			DrawVotePanel(a_drawList, a_snapshot, layout, a_delta);
		} else {
			_voteRound = 0;
		}
	}

	void HUD::DrawTimerBar(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale)
	{
		const float s = a_scale;
		const float height = std::max(7.0f, 10.0f * s);
		const float cy = 8.0f * s + height * 0.5f;
		const float left = 30.0f * s;
		const float right = a_width - 30.0f * s;
		const float dim = a_snapshot.gamePaused ? 0.75f : 1.0f;
		const Color fill = a_snapshot.chaosEnabled ? FromRgb(Config::Get().accentColor) : kDim;

		// dark band along the top edge, so the meter reads in front of a bright sky
		a_drawList->AddRectFilledMultiColor({ 0.0f, 0.0f }, { a_width, cy + height * 2.2f },
			Col(kPanel, 0.50f * dim), Col(kPanel, 0.50f * dim), Col(kPanel, 0.0f), Col(kPanel, 0.0f));

		const float fillRight = left + (right - left) * a_snapshot.progress;
		DrawMeter(a_drawList, left, right, cy, height, left, fillRight, fill, dim, s);

		// leading edge: a bright notch
		if (a_snapshot.progress > 0.002f) {
			const float pulse = 0.7f + 0.3f * std::sin(_time * 4.0f);
			a_drawList->AddLine({ fillRight, cy - height * 0.5f + s }, { fillRight, cy + height * 0.5f - s },
				Col(kIvory, 0.9f * pulse * dim), std::max(1.5f, 2.0f * s));
		}

		// a new effect: the frame lights up and a soft glow falls from the meter
		if (_flash > 0.0f) {
			std::array<ImVec2, 6> shape;
			MeterShape(shape, left, right, cy, height);
			a_drawList->AddPolyline(shape.data(), static_cast<int>(shape.size()), Col(kGoldBright, 0.85f * _flash), ImDrawFlags_Closed, std::max(1.5f, 2.0f * s));
			a_drawList->AddRectFilledMultiColor({ 0.0f, cy }, { a_width, cy + 70.0f * s },
				Col(fill, 0.16f * _flash), Col(fill, 0.16f * _flash), Col(fill, 0.0f), Col(fill, 0.0f));
		}
	}

	void HUD::DrawMessage(ImDrawList* a_drawList, float a_width, float a_y, float a_scale, std::string_view a_title,
		std::string_view a_text, float a_alpha, bool a_warning, bool a_banner)
	{
		const float cx = a_width * 0.5f;
		const float s = a_scale;
		const float halfHeight = (a_banner ? 61.0f : 49.0f) * s;
		const auto title = ToUpper(a_title);
		const auto color = a_warning ? kWarning : kGoldBright;
		const float titleSize = (a_banner ? 44.0f : 26.0f) * s;
		const float spacing = 2.5f * s;
		const float width = SpacedTextWidth(_fontHeader, titleSize, title, spacing);
		const float bodyWidth = SpacedTextWidth(_font, 21.0f * s, a_text, 0.0f);
		const float halfWidth = std::min(cx, std::max(width, bodyWidth) * 0.5f + 220.0f * s);
		const float top = a_y - halfHeight;
		const float bottom = a_y + halfHeight;
		SoftPanel(a_drawList, cx - halfWidth, cx, top, bottom, 0.0f, 0.72f * a_alpha, 16.0f * s);
		SoftPanel(a_drawList, cx, cx + halfWidth, top, bottom, 0.72f * a_alpha, 0.0f, 16.0f * s);
		for (const float y : { top + 8.0f * s, bottom - 8.0f * s }) {
			FadeLine(a_drawList, cx - halfWidth, cx + halfWidth, y, std::max(1.0f, s), kGold, 0.7f * a_alpha);
			Diamond(a_drawList, { cx, y }, 3.0f * s, Col(kGoldBright, a_alpha));
		}
		const float fit = std::min(1.0f, a_width * 0.8f / std::max(width, 1.0f));
		const float offset = a_text.empty() ? 0.0f : 13.0f * s;
		DrawSpacedText(a_drawList, _fontHeader, titleSize * fit, { cx - width * fit * 0.5f, a_y - titleSize * fit * 0.5f - offset },
			Col(color, a_alpha), a_alpha, title, spacing * fit, 1.2f * s);
		if (!a_text.empty()) {
			const float bodyFit = std::min(1.0f, a_width * 0.84f / std::max(bodyWidth, 1.0f));
			DrawSpacedText(a_drawList, _font, 21.0f * s * bodyFit, { cx - bodyWidth * bodyFit * 0.5f, a_y + titleSize * 0.5f - 6.0f * s },
				Col(kText, a_alpha), a_alpha, a_text, 0.0f, s);
		}
	}

	void HUD::DrawPausedBanner(ImDrawList* a_drawList, float a_width, float a_scale)
	{
		const float s = a_scale;
		const auto  text = ToUpper(Tr("Chaos pausiert", "Chaos paused"));
		const float size = 25.0f * s;
		const float spacing = 4.0f * s;
		const float textWidth = SpacedTextWidth(_fontHeader, size, text, spacing);
		const float cx = a_width * 0.5f;
		const float x = cx - textWidth * 0.5f;
		const float y = 104.0f * s;  // below the compass
		const float pulse = 0.75f + 0.25f * std::sin(_time * 2.5f);

		// Darken the area behind the pause message.
		const float bandHalf = textWidth * 0.5f + 230.0f * s;
		SoftPanel(a_drawList, cx - bandHalf, cx, y - 16.0f * s, y + size + 44.0f * s, 0.0f, 0.55f, 16.0f * s);
		SoftPanel(a_drawList, cx, cx + bandHalf, y - 16.0f * s, y + size + 44.0f * s, 0.55f, 0.0f, 16.0f * s);

		DrawSpacedText(a_drawList, _fontHeader, size, { x, y }, Col(kGoldBright, pulse), pulse, text, spacing, 1.2f * s);

		// lines on both sides that fade outward, a small diamond next to the text
		const float lineY = y + size * 0.55f;
		const float gap = 18.0f * s;
		const float lineLength = 150.0f * s;
		const float thickness = std::max(1.0f, 1.2f * s);
		FadeLineFrom(a_drawList, x - gap, x - gap - lineLength, lineY, thickness, kGold, 0.75f * pulse);
		FadeLineFrom(a_drawList, x + textWidth + gap, x + textWidth + gap + lineLength, lineY, thickness, kGold, 0.75f * pulse);
		Diamond(a_drawList, { x - gap, lineY }, 3.5f * s, Col(kGoldBright, 0.9f * pulse));
		Diamond(a_drawList, { x + textWidth + gap, lineY }, 3.5f * s, Col(kGoldBright, 0.9f * pulse));

		const auto& hotkey = Config::Get().hotkeyToggle;
		if (hotkey.IsBound()) {
			const auto  hint = ToUpper(TrFormat("[{}] zum Fortsetzen", "[{}] to resume", hotkey.DisplayName(IsEnglish())));
			const float hintSize = 15.0f * s;
			const float hintSpacing = 1.5f * s;
			const float hintWidth = SpacedTextWidth(_font, hintSize, hint, hintSpacing);
			DrawSpacedText(a_drawList, _font, hintSize, { cx - hintWidth * 0.5f, y + size + 10.0f * s },
				Col(kMuted, 0.95f), 0.95f, hint, hintSpacing, 1.0f * s);
		}
	}

	void HUD::DrawVotePanel(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, const VoteLayout& a_layout, float a_delta)
	{
		const auto& vote = a_snapshot.vote;
		if (vote.round != _voteRound) {
			_voteRound = vote.round;
			_voteAge = 0.0f;
		}
		_voteAge += a_delta;

		const float s = a_layout.scale;
		const bool details = Config::Get().showVoteDetails;
		const float padding = 14.0f * s;
		const float gap = 7.0f * s;
		const float spacing = 0.4f * s;
		const float digitAscent = FontAscent(_fontVote, a_layout.digitSize);
		const float lineSize = std::max(a_layout.digitSize, a_layout.nameSize);
		const float baselineOffset = (a_layout.rowHeight - lineSize) * 0.5f + FontAscent(_fontVote, lineSize);

		for (std::size_t i = 0; i < vote.options.size(); ++i) {
			const auto& option = vote.options[i];
			const float alpha = EaseOutCubic((_voteAge - 0.04f * static_cast<float>(i)) / 0.18f) * (a_snapshot.gamePaused ? 0.8f : 1.0f);
			const auto  number = std::format("{}:", option.number);
			const float digitWidth = SpacedTextWidth(_fontVote, a_layout.digitSize, number, 0.0f);
			const float width = SpacedTextWidth(_fontVote, a_layout.nameSize, option.name, spacing);
			const float extra = details ? 58.0f * s : 0.0f;
			const float available = 475.0f * s - digitWidth - gap - extra;
			const float fit = std::min(1.0f, std::max(1.0f, available) / std::max(1.0f, width));
			const float size = a_layout.nameSize * fit;
			const float rowWidth = padding * 2.0f + digitWidth + gap + width * fit + extra;
			const float x = a_layout.Left(rowWidth);
			const float y = a_layout.RowTop(i);
			const float baseline = std::round(y + baselineOffset);

			a_drawList->AddRectFilled({ x, y }, { x + rowWidth, y + a_layout.rowHeight }, Col(kPanel, 0.70f * alpha));
			DrawSpacedText(a_drawList, _fontVote, a_layout.digitSize, { x + padding, baseline - digitAscent },
				Col(kGoldBright, alpha), alpha, number, 0.0f, 1.0f * a_layout.unit);
			DrawSpacedText(a_drawList, _fontVote, size, { x + padding + digitWidth + gap, baseline - FontAscent(_fontVote, size) },
				Col(kIvory, alpha), alpha, option.name, spacing * fit, 1.0f * s);
			if (details) {
				const auto share = std::format("{:.0f}%", 100.0 * option.votes / std::max(1, vote.totalVotes));
				const float sizeShare = 20.0f * s;
				const float w = SpacedTextWidth(_fontHeader, sizeShare, share, 0.0f);
				DrawSpacedText(a_drawList, _fontHeader, sizeShare, { x + rowWidth - padding - w, baseline - FontAscent(_fontHeader, sizeShare) },
					Col(kText, alpha), alpha, share, 0.0f, s);
			}
		}

		float y = a_layout.RowTop(vote.options.size());
		const auto status = [&](std::string_view text, bool warning) {
			const float width = SpacedTextWidth(_fontHeader, 18.0f * s, text, 0.0f);
			const float fit = std::min(1.0f, 475.0f * s / std::max(1.0f, width));
			const float w = width * fit + 2.0f * padding;
			const float x = a_layout.Left(w);
			a_drawList->AddRectFilled({ x, y }, { x + w, y + 24.0f * s }, Col(kPanel, 0.70f));
			DrawSpacedText(a_drawList, _fontHeader, 18.0f * s * fit, { x + padding, y + 3.0f * s },
				Col(warning ? kWarning : kText, 1.0f), 1.0f, text, 0.0f, s);
			y += 24.0f * s;
		};
		if (details) {
			const auto total = vote.totalVotes == 1 ? std::string(Tr("1 Stimme", "1 vote")) : TrFormat("{} Stimmen", "{} votes", vote.totalVotes);
			const auto link = vote.link == HUDLink::kConnected ? std::format("Twitch · #{}", vote.channel) :
			                  vote.link == HUDLink::kRetrying ? TrFormat("Twitch getrennt · Versuch in {} s", "Twitch disconnected · retry in {} s", vote.retryIn) :
			                  std::string(Tr("Verbinde mit Twitch …", "Connecting to Twitch …"));
			status(std::format("{} · {}", total, link), vote.link == HUDLink::kRetrying);
		}
		if (ShowLogin(vote)) {
			status(vote.authText, vote.auth == HUDAuth::kProblem);
		}
	}

	void HUD::SyncVisuals(const HUDSnapshot& a_snapshot, float a_delta)
	{
		for (auto& visual : _visuals) {
			visual.present = false;
		}

		// new entries only ever appear at the front (snapshot is newest first)
		std::vector<Visual> added;
		for (const auto& entry : a_snapshot.entries) {
			const auto it = std::ranges::find_if(_visuals, [&](const Visual& v) { return v.entry.serial == entry.serial; });
			if (it != _visuals.end()) {
				it->entry = entry;
				it->present = true;
			} else {
				added.push_back(Visual{ entry });
			}
		}
		_visuals.insert(_visuals.begin(), added.begin(), added.end());

		for (auto& visual : _visuals) {
			visual.age += a_delta;
			if (!visual.present) {
				visual.fadeOut += a_delta;
			}
		}
		std::erase_if(_visuals, [](const Visual& v) { return v.fadeOut >= kFadeOutTime; });
	}

	void HUD::DrawEntries(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale, float a_delta, float a_offset)
	{
		SyncVisuals(a_snapshot, a_delta);

		const float s = a_scale;
		const float fontSize = 31.0f * s;
		const float spacing = 0.5f * s;
		const float rightX = a_width - 46.0f * s;
		// At high zoom, keep long names clear of the screen edge and any votes on the left.
		const float leftLimit = a_snapshot.vote.shown && !Config::Get().votePanelRight ? a_width * 0.5f : 0.0f;
		const float maxWidth = std::max(1.0f, rightX - leftLimit - 16.0f * s);
		const float startY = 41.0f * s;
		const float meterHeight = std::max(6.0f, 12.0f * s);
		const float rowHeight = fontSize + 22.0f * s + meterHeight;
		const Color accent = FromRgb(Config::Get().accentColor);

		for (std::size_t i = 0; i < _visuals.size(); ++i) {
			auto&       visual = _visuals[i];
			const float targetY = startY + static_cast<float>(i) * rowHeight;
			visual.y = visual.y < 0.0f ? targetY : visual.y + (targetY - visual.y) * std::min(1.0f, a_delta * 12.0f);

			const float appear = EaseOutCubic(visual.age / kAppearTime);
			const float leaving = Clamp01(visual.fadeOut / kFadeOutTime);
			const float alpha = appear * (1.0f - leaving) * (a_snapshot.gamePaused ? 0.8f : 1.0f);
			if (alpha <= 0.01f) {
				continue;
			}
			const float slide = (1.0f - appear) * 90.0f * s + leaving * 60.0f * s;
			const float fresh = 1.0f - Clamp01((visual.age - 0.3f) / 1.4f);  // 1 right after the start

			const auto& text = visual.entry.name;
			const float textWidth = SpacedTextWidth(_fontEffect, fontSize, text, spacing);
			const float fit = textWidth > maxWidth ? maxWidth / textWidth : 1.0f;
			const float barWidth = std::min(maxWidth, std::max(textWidth, 220.0f * s));
			const float x = rightX - textWidth * fit + slide;
			const float bandTop = visual.y + a_offset;
			const float bandBottom = bandTop + rowHeight;
			const float textY = bandTop + 5.0f * s + fontSize * (1.0f - fit) * 0.5f;
			const float barLeft = rightX - barWidth + slide;
			const float barRight = rightX + slide;
			const float barY = bandBottom - 8.0f * s - meterHeight * 0.5f;

			// Fade only outside the label so even the first word stays readable over snow.
			const float bandLeft = barLeft - 80.0f * s;
			SoftPanel(a_drawList, bandLeft, barLeft, bandTop, bandBottom, 0.0f, 0.66f * alpha, 8.0f * s);
			SoftPanel(a_drawList, barLeft, a_width, bandTop, bandBottom, 0.66f * alpha, 0.70f * alpha, 8.0f * s);
			if (fresh > 0.0f) {
				// Brief gold highlight for a newly active effect.
				HGradient(a_drawList, bandLeft, a_width, bandTop + 3.0f * s, bandBottom - 3.0f * s, kGoldBright, 0.0f, 0.08f * fresh * alpha);
			}

			DrawSpacedText(a_drawList, _fontEffect, fontSize * fit, { x, textY }, Col(kIvory, alpha), alpha,
				text, spacing * fit, std::max(1.0f, 1.3f * s * fit));

			if (visual.entry.timed) {
				// The meter shrinks toward its middle.
				const float fraction = Clamp01(visual.entry.remaining / std::max(0.01f, visual.entry.total));
				const float middle = (barLeft + barRight) * 0.5f;
				const float half = (barRight - barLeft) * 0.5f * fraction;
				DrawMeter(a_drawList, barLeft, barRight, barY, meterHeight, middle - half, middle + half, accent, alpha, s, 0.65f);
			} else {
				// instant effects: a separator that fades while the entry is shown
				const float life = Clamp01(visual.entry.remaining / std::max(0.01f, visual.entry.total));
				const float lineAlpha = alpha * (0.25f + 0.6f * life);
				FadeLine(a_drawList, barLeft, barRight, barY, std::max(1.0f, 2.0f * s), kGold, lineAlpha);
				Diamond(a_drawList, { (barLeft + barRight) * 0.5f, barY }, 4.0f * s, Col(kGoldBright, lineAlpha));
			}

			if (fresh > 0.0f) {
				// A glint runs out from the middle.
				const float reach = (barRight - barLeft) * 0.5f * EaseOutCubic(visual.age / 0.5f) + 30.0f * s;
				const float middle = (barLeft + barRight) * 0.5f;
				FadeLine(a_drawList, middle - reach, middle + reach, barY - 1.0f * s, std::max(1.5f, 2.0f * s), kGoldBright, fresh * alpha);
			}
		}
	}
}
