#include "HUD.h"

#include "Config.h"
#include "Lang.h"
#include "Paths.h"

#include <imgui.h>

namespace Chaos
{
	namespace
	{
		constexpr float kAppearTime = 0.35f;
		constexpr float kFadeOutTime = 0.6f;
		constexpr float kFlashTime = 1.0f;
		constexpr float kBannerTime = 3.4f;
		constexpr float kToastTime = 4.0f;

		struct Color
		{
			float r, g, b;
		};

		// Elden Ring's interface: cream text, gold for titles and what is selected, warm greys, soft black behind.
		constexpr Color kCream{ 232.0f, 225.0f, 205.0f };
		constexpr Color kBright{ 250.0f, 246.0f, 232.0f };
		constexpr Color kGrey{ 168.0f, 160.0f, 141.0f };
		constexpr Color kDim{ 112.0f, 106.0f, 92.0f };
		constexpr Color kGoldLight{ 236.0f, 214.0f, 160.0f };
		constexpr Color kBlack{ 0.0f, 0.0f, 0.0f };
		constexpr Color kRed{ 190.0f, 58.0f, 44.0f };  // the red of the HP bar, for problems

		Color Gold()
		{
			const auto rgb = Config::Get().accentColor;
			return { static_cast<float>((rgb >> 16) & 0xFF), static_cast<float>((rgb >> 8) & 0xFF), static_cast<float>(rgb & 0xFF) };
		}

		Color Scale(Color a_color, float a_factor) { return { a_color.r * a_factor, a_color.g * a_factor, a_color.b * a_factor }; }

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

		float TextWidth(ImFont* a_font, float a_size, std::string_view a_text, float a_spacing = 0.0f)
		{
			if (a_spacing == 0.0f) {
				return a_font->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_text.data(), a_text.data() + a_text.size()).x;
			}
			float width = 0.0f;
			ForEachGlyph(a_text, [&](const char* a_begin, const char* a_end) {
				width += a_font->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_begin, a_end).x + a_spacing;
			});
			return a_text.empty() ? 0.0f : width - a_spacing;
		}

		// Text with the soft dark shadow of Elden Ring's HUD texts (readable on snow and in the dark,
		// without a hard outline). a_glow > 0 adds a warm glow around it (banners, fresh entries).
		void DrawLabel(ImDrawList* a_drawList, ImFont* a_font, float a_size, ImVec2 a_pos, Color a_color, float a_alpha,
			std::string_view a_text, float a_spacing, float a_halo, float a_glow = 0.0f, Color a_glowColor = kGoldLight)
		{
			const ImU32 shadow = Col(kBlack, 0.55f * a_alpha);
			const ImU32 halo = Col(kBlack, 0.28f * a_alpha);
			static constexpr std::array<ImVec2, 8> kDirs{ ImVec2{ -1, 0 }, ImVec2{ 1, 0 }, ImVec2{ 0, -1 }, ImVec2{ 0, 1 },
				ImVec2{ -0.7f, -0.7f }, ImVec2{ 0.7f, -0.7f }, ImVec2{ -0.7f, 0.7f }, ImVec2{ 0.7f, 0.7f } };
			const ImU32 color = Col(a_color, a_alpha);
			const ImU32 glow = Col(a_glowColor, 0.10f * a_glow * a_alpha);

			float x = a_pos.x;
			ForEachGlyph(a_text, [&](const char* a_begin, const char* a_end) {
				const float advance = a_font->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_begin, a_end).x;
				a_drawList->AddText(a_font, a_size, { x + a_halo * 0.5f, a_pos.y + a_halo * 1.4f }, shadow, a_begin, a_end);
				for (const auto& dir : kDirs) {
					a_drawList->AddText(a_font, a_size, { x + dir.x * a_halo, a_pos.y + dir.y * a_halo }, halo, a_begin, a_end);
				}
				if (a_glow > 0.0f) {
					const float r = a_halo * 3.2f;
					for (const auto& dir : kDirs) {
						a_drawList->AddText(a_font, a_size, { x + dir.x * r, a_pos.y + dir.y * r }, glow, a_begin, a_end);
					}
				}
				a_drawList->AddText(a_font, a_size, { x, a_pos.y }, color, a_begin, a_end);
				x += advance + a_spacing;
			});
		}

		void Diamond(ImDrawList* a_drawList, ImVec2 a_center, float a_radius, ImU32 a_color)
		{
			a_drawList->AddQuadFilled({ a_center.x, a_center.y - a_radius }, { a_center.x + a_radius, a_center.y },
				{ a_center.x, a_center.y + a_radius }, { a_center.x - a_radius, a_center.y }, a_color);
		}

		void DiamondOutline(ImDrawList* a_drawList, ImVec2 a_center, float a_radius, ImU32 a_color, float a_thickness)
		{
			a_drawList->AddQuad({ a_center.x, a_center.y - a_radius }, { a_center.x + a_radius, a_center.y },
				{ a_center.x, a_center.y + a_radius }, { a_center.x - a_radius, a_center.y }, a_color, a_thickness);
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

		void VGradient(ImDrawList* a_drawList, float a_x0, float a_x1, float a_ya, float a_yb, Color a_color, float a_alphaA, float a_alphaB)
		{
			const ImU32 a = Col(a_color, a_alphaA);
			const ImU32 b = Col(a_color, a_alphaB);
			a_drawList->AddRectFilledMultiColor({ a_x0, a_ya }, { a_x1, a_yb }, a, a, b, b);
		}

		// Elden Ring's separator: a thin golden line that fades out at both ends.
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

		// Soft black backdrop without hard edges: a_alphaLeft at the left edge, a_alphaRight at the right,
		// fading out over a_fade at the top and bottom (drawn in columns so no diagonal seam shows).
		void SoftPanel(ImDrawList* a_drawList, float a_x0, float a_x1, float a_y0, float a_y1, float a_alphaLeft, float a_alphaRight, float a_fade)
		{
			const float fade = std::min(a_fade, (a_y1 - a_y0) * 0.5f);
			a_drawList->AddRectFilledMultiColor({ a_x0, a_y0 + fade }, { a_x1, a_y1 - fade },
				Col(kBlack, a_alphaLeft), Col(kBlack, a_alphaRight), Col(kBlack, a_alphaRight), Col(kBlack, a_alphaLeft));
			constexpr int kColumns = 16;
			const ImU32   clear = Col(kBlack, 0.0f);
			for (int i = 0; i < kColumns; ++i) {
				const float t0 = static_cast<float>(i) / kColumns;
				const float t1 = static_cast<float>(i + 1) / kColumns;
				const float x0 = a_x0 + (a_x1 - a_x0) * t0;
				const float x1 = a_x0 + (a_x1 - a_x0) * t1;
				const ImU32 c0 = Col(kBlack, a_alphaLeft + (a_alphaRight - a_alphaLeft) * t0);
				const ImU32 c1 = Col(kBlack, a_alphaLeft + (a_alphaRight - a_alphaLeft) * t1);
				a_drawList->AddRectFilledMultiColor({ x0, a_y0 }, { x1, a_y0 + fade }, clear, clear, c1, c0);
				a_drawList->AddRectFilledMultiColor({ x0, a_y1 - fade }, { x1, a_y1 }, c0, c1, clear, clear);
			}
		}

		// A band across a_cx +- a_half that is dark in the middle and fades out to both sides and vertically
		// (the backdrop of "GREAT ENEMY FELLED" / "YOU DIED").
		void CenterBand(ImDrawList* a_drawList, float a_cx, float a_half, float a_y0, float a_y1, float a_alpha, float a_fade)
		{
			SoftPanel(a_drawList, a_cx - a_half, a_cx, a_y0, a_y1, 0.0f, a_alpha, a_fade);
			SoftPanel(a_drawList, a_cx, a_cx + a_half, a_y0, a_y1, a_alpha, 0.0f, a_fade);
		}

		// Boss-health-bar style meter: dark trough, thin dark-gold frame with small end caps, a fill with
		// a lighter upper edge. Only [a_fillLeft, a_fillRight] is filled.
		void DrawMeter(ImDrawList* a_drawList, float a_left, float a_right, float a_top, float a_height, float a_fillLeft, float a_fillRight,
			Color a_fill, float a_alpha, float a_scale)
		{
			const float line = std::max(1.0f, a_scale);
			const float bottom = a_top + a_height;
			a_drawList->AddRectFilled({ a_left, a_top }, { a_right, bottom }, Col(kBlack, 0.62f * a_alpha));
			if (a_fillRight - a_fillLeft > 0.5f) {
				const float inset = std::max(1.0f, a_scale);
				const float y0 = a_top + inset;
				const float y1 = bottom - inset;
				VGradient(a_drawList, a_fillLeft, a_fillRight, y0, y1, Mix(a_fill, kBright, 0.25f), 0.95f * a_alpha, 0.95f * a_alpha);
				VGradient(a_drawList, a_fillLeft, a_fillRight, y0 + (y1 - y0) * 0.45f, y1, Scale(a_fill, 0.55f), 0.0f, 0.95f * a_alpha);
				a_drawList->AddLine({ a_fillLeft, y0 + 0.5f }, { a_fillRight, y0 + 0.5f }, Col(kBright, 0.35f * a_alpha), line);
			}
			const ImU32 frame = Col(Mix(Gold(), kBlack, 0.35f), 0.85f * a_alpha);
			a_drawList->AddRect({ a_left - line, a_top - line }, { a_right + line, bottom + line }, frame, 0.0f, 0, line);
			// end caps like the boss bar
			const float cap = a_height * 0.9f + 2.0f * a_scale;
			const ImU32 capColor = Col(Gold(), 0.75f * a_alpha);
			a_drawList->AddLine({ a_left - line, a_top - cap * 0.5f }, { a_left - line, bottom + cap * 0.5f }, capColor, line);
			a_drawList->AddLine({ a_right + line, a_top - cap * 0.5f }, { a_right + line, bottom + cap * 0.5f }, capColor, line);
		}

		// key hint: dark rounded square with a thin golden frame and the label inside
		void KeyIcon(ImDrawList* a_drawList, ImFont* a_font, ImVec2 a_center, float a_size, std::string_view a_label, Color a_frame,
			Color a_text, float a_alpha, float a_scale)
		{
			const float  half = a_size * 0.5f;
			const ImVec2 min{ a_center.x - half, a_center.y - half };
			const ImVec2 max{ a_center.x + half, a_center.y + half };
			a_drawList->AddRectFilled(min, max, Col(kBlack, 0.72f * a_alpha), 2.0f * a_scale);
			a_drawList->AddRect(min, max, Col(a_frame, 0.9f * a_alpha), 2.0f * a_scale, 0, std::max(1.0f, a_scale));
			const float labelSize = a_size * 0.68f;
			const auto  extent = a_font->CalcTextSizeA(labelSize, FLT_MAX, 0.0f, a_label.data(), a_label.data() + a_label.size());
			a_drawList->AddText(a_font, labelSize, { a_center.x - extent.x * 0.5f, a_center.y - extent.y * 0.52f }, Col(a_text, a_alpha),
				a_label.data(), a_label.data() + a_label.size());
		}

		// small ornament: a line, a hollow diamond with a dot, a line (the dividers of Elden Ring's menus)
		void Ornament(ImDrawList* a_drawList, float a_cx, float a_y, float a_halfWidth, float a_scale, Color a_color, float a_alpha)
		{
			const float r = 4.0f * a_scale;
			const float gap = r + 5.0f * a_scale;
			const float line = std::max(1.0f, a_scale);
			FadeLineFrom(a_drawList, a_cx - gap, a_cx - a_halfWidth, a_y, line, a_color, 0.8f * a_alpha);
			FadeLineFrom(a_drawList, a_cx + gap, a_cx + a_halfWidth, a_y, line, a_color, 0.8f * a_alpha);
			DiamondOutline(a_drawList, { a_cx, a_y }, r, Col(a_color, 0.9f * a_alpha), line);
			Diamond(a_drawList, { a_cx, a_y }, 1.6f * a_scale, Col(a_color, a_alpha));
		}
	}

	void HUD::LoadFonts()
	{
		auto&      io = ImGui::GetIO();
		const auto fonts = Paths::FontsDir();

		const auto load = [&](const std::filesystem::path& a_path) -> ImFont* {
			std::error_code ec;
			if (a_path.empty() || !std::filesystem::exists(a_path, ec)) {
				return nullptr;
			}
			return io.Fonts->AddFontFromFileTTF(Paths::ToUtf8(a_path).c_str(), 32.0f);
		};

		_title = load(fonts / "Cinzel-SemiBold.ttf");
		_caps = load(fonts / "Cinzel-Regular.ttf");
		_body = load(fonts / "EBGaramond-Regular.ttf");
		_emphasis = load(fonts / "EBGaramond-Medium.ttf");

		// sFontFile: the player's own font for the texts (a relative path starts at the mod folder)
		if (const auto& custom = Config::Get().fontFile; !custom.empty()) {
			auto path = std::filesystem::path(reinterpret_cast<const char8_t*>(custom.c_str()));
			if (path.is_relative()) {
				path = Paths::ModDir() / path;
			}
			if (const auto font = load(path)) {
				_body = _emphasis = font;
				logger::info("HUD font: {}", Paths::ToUtf8(path));
			} else {
				logger::warn("Font '{}' not found, using the mod's own fonts", custom);
			}
		}

		if (!_body) {
			logger::warn("The mod's fonts are missing ({}), using Georgia", Paths::ToUtf8(fonts));
			_body = load("C:\\Windows\\Fonts\\georgia.ttf");
		}
		if (!_body) {
			_body = io.Fonts->AddFontDefault();
		}
		_emphasis = _emphasis ? _emphasis : _body;
		_title = _title ? _title : _emphasis;
		_caps = _caps ? _caps : _title;
		logger::info("HUD fonts loaded from {}", Paths::ToUtf8(fonts));
	}

	void HUD::Draw(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_height, float a_delta)
	{
		_time += a_delta;
		if (!_body) {
			return;
		}
		const auto& config = Config::Get();
		const float scale = (a_height / 1080.0f) * config.uiScale;

		// Keep warnings (e.g. missing offsets) available to the player in both modes.
		if (!a_snapshot.streamerMode || a_snapshot.toast.warning) {
			DrawToast(a_drawList, a_snapshot, a_width, a_height, scale, a_delta);
		} else {
			_toastSerial = a_snapshot.toast.serial;
			_toastAge = 1000.0f;
		}

		if (!a_snapshot.InGame()) {
			_visuals.clear();
			_bannerAge = 1000.0f;
			_flash = 0.0f;
			_voteRound = 0;
			_lastTrigger = a_snapshot.triggerCount;
			return;
		}

		if (a_snapshot.triggerCount != _lastTrigger) {
			if (_lastTrigger != 0 || a_snapshot.triggerCount == 1) {
				_flash = 1.0f;
				_bannerAge = 0.0f;
				_bannerTitle = ToUpper(a_snapshot.lastEffect);
				_bannerText = a_snapshot.lastEffectDescription;
			}
			_lastTrigger = a_snapshot.triggerCount;
		}
		_flash = std::max(0.0f, _flash - a_delta / kFlashTime);

		if (config.showTimerBar) {
			DrawTimerBar(a_drawList, a_snapshot, a_width, scale);
		}
		if (!a_snapshot.chaosEnabled) {
			DrawPausedBanner(a_drawList, a_width, scale);
		}
		if (config.showEffectList) {
			DrawEntries(a_drawList, a_snapshot, a_width, scale, a_delta);
		}
		if (config.showEffectBanner) {
			DrawBanner(a_drawList, a_snapshot, a_width, a_height, scale, a_delta);
		}
		if (a_snapshot.vote.shown) {
			DrawVotePanel(a_drawList, a_snapshot, scale, a_delta);
		} else {
			_voteRound = 0;
		}
	}

	// ---------------------------------------------------------------------------------------------
	// top edge: time until the next effect, across the whole screen in the look of a boss health bar
	// ---------------------------------------------------------------------------------------------

	void HUD::DrawTimerBar(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale)
	{
		const float s = a_scale;
		const float height = std::max(5.0f, 8.0f * s);
		const float top = 9.0f * s;
		const float bottom = top + height;
		const float left = 30.0f * s;
		const float right = a_width - 30.0f * s;
		const float dim = a_snapshot.gamePaused ? 0.75f : 1.0f;
		const Color gold = Gold();
		const Color fill = a_snapshot.chaosEnabled ? gold : kDim;

		// dark band along the top edge, so the bar reads in front of a bright sky
		VGradient(a_drawList, 0.0f, a_width, 0.0f, bottom + height * 2.2f, kBlack, 0.50f * dim, 0.0f);

		const float fillRight = left + (right - left) * a_snapshot.progress;
		DrawMeter(a_drawList, left, right, top, height, left, fillRight, fill, dim, s);

		// leading edge: a bright notch
		if (a_snapshot.progress > 0.002f) {
			const float pulse = 0.7f + 0.3f * std::sin(_time * 4.0f);
			a_drawList->AddLine({ fillRight, top }, { fillRight, bottom }, Col(kBright, 0.9f * pulse * dim), std::max(1.5f, 2.0f * s));
		}

		// a new effect: the frame lights up in gold and a soft glow falls from the bar
		if (_flash > 0.0f) {
			const float glow = _flash * _flash;
			a_drawList->AddRect({ left - 2.0f * s, top - 2.0f * s }, { right + 2.0f * s, bottom + 2.0f * s }, Col(kGoldLight, 0.85f * glow), 0.0f, 0,
				std::max(1.5f, 2.0f * s));
			VGradient(a_drawList, 0.0f, a_width, bottom, bottom + 70.0f * s, fill, 0.18f * glow, 0.0f);
		}
	}

	// ---------------------------------------------------------------------------------------------
	// right, below the timer bar: active effects, newest first
	// ---------------------------------------------------------------------------------------------

	void HUD::SyncVisuals(const HUDSnapshot& a_snapshot, float a_delta)
	{
		for (auto& visual : _visuals) {
			visual.present = false;
		}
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

	void HUD::DrawEntries(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_scale, float a_delta)
	{
		SyncVisuals(a_snapshot, a_delta);

		const float s = a_scale;
		const float fontSize = 25.0f * s;
		const float rightX = a_width - 46.0f * s;
		const float startY = 48.0f * s;
		const float rowHeight = fontSize + 30.0f * s;
		const float barHeight = std::max(4.0f, 5.0f * s);
		const Color gold = Gold();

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
			const float fresh = 1.0f - Clamp01((visual.age - 0.4f) / 1.6f);  // 1 right after the start

			const auto& text = visual.entry.name;
			const float textWidth = TextWidth(_emphasis, fontSize, text);
			const float barWidth = std::max(textWidth, 170.0f * s);
			const float x = rightX - textWidth + slide;
			const float y = visual.y;

			const float bandLeft = rightX - barWidth - 80.0f * s + slide;
			const float bandTop = y - 7.0f * s;
			const float bandBottom = y + fontSize + 23.0f * s;
			SoftPanel(a_drawList, bandLeft, a_width, bandTop, bandBottom, 0.0f, 0.42f * alpha, 10.0f * s);
			if (fresh > 0.0f) {
				// a new effect is highlighted like the selected entry of the game's menus, then settles
				HGradient(a_drawList, bandLeft, a_width, bandTop + 3.0f * s, bandBottom - 3.0f * s, gold, 0.0f, 0.14f * fresh * alpha);
				FadeLineFrom(a_drawList, a_width, bandLeft, bandTop + 3.0f * s, std::max(1.0f, s), kGoldLight, 0.5f * fresh * alpha);
				FadeLineFrom(a_drawList, a_width, bandLeft, bandBottom - 3.0f * s, std::max(1.0f, s), kGoldLight, 0.5f * fresh * alpha);
			}

			DrawLabel(a_drawList, _emphasis, fontSize, { x, y }, Mix(kCream, kGoldLight, fresh), alpha, text, 0.0f, 1.2f * s, fresh);

			const float barLeft = rightX - barWidth + slide;
			const float barRight = rightX + slide;
			const float barY = y + fontSize + 7.0f * s;

			if (visual.entry.timed) {
				const float fraction = Clamp01(visual.entry.remaining / std::max(0.01f, visual.entry.total));
				// the remaining time shrinks toward the middle of the bar
				const float middle = (barLeft + barRight) * 0.5f;
				const float half = (barRight - barLeft) * 0.5f * fraction;
				DrawMeter(a_drawList, barLeft, barRight, barY, barHeight, middle - half, middle + half, gold, alpha, s);
			} else {
				// instant effects: a golden divider that fades while the entry is shown
				const float life = Clamp01(visual.entry.remaining / std::max(0.01f, visual.entry.total));
				const float lineAlpha = alpha * (0.25f + 0.6f * life);
				FadeLine(a_drawList, barLeft, barRight, barY + barHeight * 0.5f, std::max(1.0f, s), gold, lineAlpha);
				DiamondOutline(a_drawList, { (barLeft + barRight) * 0.5f, barY + barHeight * 0.5f }, 3.5f * s, Col(gold, lineAlpha), std::max(1.0f, s));
			}
		}
	}

	// ---------------------------------------------------------------------------------------------
	// center: banner when an effect starts (like "GREAT ENEMY FELLED")
	// ---------------------------------------------------------------------------------------------

	void HUD::DrawBanner(ImDrawList* a_drawList, const HUDSnapshot&, float a_width, float a_height, float a_scale, float a_delta)
	{
		_bannerAge += a_delta;
		const float alpha = Envelope(_bannerAge, kBannerTime, 0.45f, 0.9f);
		if (alpha <= 0.005f || _bannerTitle.empty()) {
			return;
		}
		const float s = a_scale;
		const float cx = a_width * 0.5f;
		const float cy = a_height * 0.30f;
		const Color gold = Gold();

		// the title grows very slowly while it is shown, like the game's banners
		const float grow = 1.0f + 0.035f * Clamp01(_bannerAge / kBannerTime);
		const float size = 46.0f * s * grow;
		const float spacing = 2.5f * s * grow;
		float       titleWidth = TextWidth(_title, size, _bannerTitle, spacing);
		float       titleSize = size;
		if (titleWidth > a_width * 0.8f) {
			titleSize = size * a_width * 0.8f / titleWidth;
			titleWidth = TextWidth(_title, titleSize, _bannerTitle, spacing);
		}

		const float bandHalf = std::max(titleWidth * 0.5f + 260.0f * s, 520.0f * s);
		const float bandTop = cy - titleSize * 0.85f;
		const float bandBottom = cy + titleSize * 0.85f + (_bannerText.empty() ? 0.0f : 30.0f * s);
		CenterBand(a_drawList, cx, bandHalf, bandTop, bandBottom, 0.62f * alpha, 30.0f * s);

		// thin golden lines above and below the band, fading at both ends
		const float lineHalf = bandHalf * 0.75f;
		FadeLine(a_drawList, cx - lineHalf, cx + lineHalf, bandTop + 10.0f * s, std::max(1.0f, s), gold, 0.55f * alpha);
		FadeLine(a_drawList, cx - lineHalf, cx + lineHalf, bandBottom - 10.0f * s, std::max(1.0f, s), gold, 0.55f * alpha);

		DrawLabel(a_drawList, _title, titleSize, { cx - titleWidth * 0.5f, cy - titleSize * 0.62f }, Mix(gold, kGoldLight, 0.45f), alpha, _bannerTitle,
			spacing, 1.6f * s, 1.0f, kGoldLight);

		if (!_bannerText.empty()) {
			const float textSize = 21.0f * s;
			const float textWidth = TextWidth(_body, textSize, _bannerText);
			DrawLabel(a_drawList, _body, textSize, { cx - textWidth * 0.5f, cy + titleSize * 0.52f }, kCream, 0.92f * alpha, _bannerText, 0.0f, 1.0f * s);
		}
	}

	// ---------------------------------------------------------------------------------------------
	// center: messages (toggle switched, reset, problems)
	// ---------------------------------------------------------------------------------------------

	void HUD::DrawToast(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_width, float a_height, float a_scale, float a_delta)
	{
		const auto& toast = a_snapshot.toast;
		if (toast.serial != _toastSerial) {
			_toastSerial = toast.serial;
			_toastAge = 0.0f;
		}
		_toastAge += a_delta;
		const float total = toast.warning ? kToastTime * 2.0f : kToastTime;
		const float alpha = Envelope(_toastAge, total, 0.3f, 0.8f);
		if (alpha <= 0.005f || toast.serial == 0) {
			return;
		}
		const float s = a_scale;
		const float cx = a_width * 0.5f;
		const float y = a_height * 0.155f;
		const Color titleColor = toast.warning ? Mix(kRed, kCream, 0.35f) : Gold();

		const auto  title = ToUpper(toast.title);
		const float titleSize = 24.0f * s;
		const float titleWidth = TextWidth(_title, titleSize, title, 2.0f * s);
		const float textSize = 19.0f * s;
		const float textWidth = TextWidth(_body, textSize, toast.text);
		const float half = std::max(titleWidth, textWidth) * 0.5f + 180.0f * s;

		CenterBand(a_drawList, cx, half, y - 16.0f * s, y + titleSize + textSize + 34.0f * s, 0.6f * alpha, 18.0f * s);
		DrawLabel(a_drawList, _title, titleSize, { cx - titleWidth * 0.5f, y }, titleColor, alpha, title, 2.0f * s, 1.2f * s, 0.6f);
		Ornament(a_drawList, cx, y + titleSize + 9.0f * s, std::max(titleWidth, 160.0f * s) * 0.5f + 40.0f * s, s, titleColor, alpha);
		DrawLabel(a_drawList, _body, textSize, { cx - textWidth * 0.5f, y + titleSize + 17.0f * s }, kCream, alpha, toast.text, 0.0f, 1.0f * s);
	}

	void HUD::DrawPausedBanner(ImDrawList* a_drawList, float a_width, float a_scale)
	{
		const float s = a_scale;
		const auto  text = ToUpper(Tr("Chaos pausiert", "Chaos paused"));
		const float size = 26.0f * s;
		const float spacing = 3.0f * s;
		const float textWidth = TextWidth(_title, size, text, spacing);
		const float cx = a_width * 0.5f;
		const float y = 104.0f * s;  // below the compass
		const float pulse = 0.78f + 0.22f * std::sin(_time * 2.2f);

		CenterBand(a_drawList, cx, textWidth * 0.5f + 220.0f * s, y - 14.0f * s, y + size + 40.0f * s, 0.55f, 16.0f * s);
		DrawLabel(a_drawList, _title, size, { cx - textWidth * 0.5f, y }, Gold(), pulse, text, spacing, 1.2f * s, 0.5f);
		Ornament(a_drawList, cx, y + size + 8.0f * s, textWidth * 0.5f + 60.0f * s, s, Gold(), 0.9f * pulse);

		const auto& hotkey = Config::Get().hotkeyToggle;
		if (hotkey.IsBound()) {
			const auto  hint = TrFormat("[{}] zum Fortsetzen", "[{}] to resume", hotkey.DisplayName(IsEnglish()));
			const float hintSize = 17.0f * s;
			const float hintWidth = TextWidth(_body, hintSize, hint);
			DrawLabel(a_drawList, _body, hintSize, { cx - hintWidth * 0.5f, y + size + 16.0f * s }, kGrey, 0.95f, hint, 0.0f, 1.0f * s);
		}
	}

	// ---------------------------------------------------------------------------------------------
	// left: Twitch vote, styled like a menu of the game
	// ---------------------------------------------------------------------------------------------

	void HUD::DrawVotePanel(ImDrawList* a_drawList, const HUDSnapshot& a_snapshot, float a_scale, float a_delta)
	{
		const auto& vote = a_snapshot.vote;
		if (vote.options.empty()) {
			return;
		}
		if (vote.round != _voteRound) {
			_voteRound = vote.round;
			_voteAge = 0.0f;
			_voteShare.fill(0.0f);
		}
		_voteAge += a_delta;

		const Color gold = Gold();
		const float dim = a_snapshot.gamePaused ? 0.8f : 1.0f;
		const float s = a_scale;

		// below the HP / FP / stamina bars and the buff icons
		const float panelX = 40.0f * s;
		const float panelY = 215.0f * s;
		const float panelW = 430.0f * s;
		const float headerSize = 21.0f * s;
		const float rowH = 40.0f * s;
		const float rowGap = 4.0f * s;
		const float statusSize = 15.0f * s;
		const bool  showAuth = vote.auth != HUDAuth::kNone && !vote.authText.empty();
		const auto  count = std::min(vote.options.size(), _voteShare.size());

		std::string numbers;
		for (std::size_t i = 0; i < count; ++i) {
			const bool last = i + 1 == count;
			numbers += std::format("{}{}", i == 0 ? "" : (last ? std::string(Tr(" oder ", " or ")) : ", "s), vote.options[i].number);
		}
		const auto  hint = TrFormat("Schreibe {} in den Chat", "Type {} in chat", numbers);
		const float hintSize = 17.0f * s;

		Color       statusColor = kGrey;
		Color       markColor = kGrey;
		float       statusAlpha = 0.9f;
		std::string status;
		switch (vote.link) {
		case HUDLink::kConnected:
			markColor = gold;
			status = std::format("Twitch · #{}", vote.channel);
			break;
		case HUDLink::kRetrying:
			statusColor = kRed;
			markColor = kRed;
			status = TrFormat("Keine Verbindung zu Twitch · neuer Versuch in {} s", "No connection to Twitch · retrying in {} s", vote.retryIn);
			break;
		case HUDLink::kConnecting:
		default:
			statusAlpha = 0.5f + 0.4f * (0.5f + 0.5f * std::sin(_time * 5.0f));
			status = Tr("Verbinde mit Twitch …", "Connecting to Twitch …");
			break;
		}
		const float statusMarkW = 16.0f * s;
		const float statusWidth = statusMarkW + TextWidth(_body, statusSize, status);
		const float hintWidth = TextWidth(_body, hintSize, hint);
		const bool  footerOneLine = hintWidth + 24.0f * s + statusWidth <= panelW;

		const float lineY = panelY + headerSize + 10.0f * s;
		const float listTop = lineY + 12.0f * s;
		const float footerTop = listTop + static_cast<float>(count) * (rowH + rowGap) + 6.0f * s;
		const float footerBottom = footerOneLine ? footerTop + hintSize : footerTop + 24.0f * s + statusSize;
		const float panelBottom = footerBottom + (showAuth ? 10.0f * s + statusSize : 0.0f);

		const float headerAlpha = EaseOutCubic(_voteAge / 0.3f) * dim;

		// soft black backdrop like the game's menus: dark behind the text, fading out to the right
		const float backdropTop = panelY - 26.0f * s;
		const float backdropBottom = panelBottom + 20.0f * s;
		const float solidRight = panelX + panelW * 0.75f;
		SoftPanel(a_drawList, 0.0f, solidRight, backdropTop, backdropBottom, 0.72f * headerAlpha, 0.62f * headerAlpha, 26.0f * s);
		SoftPanel(a_drawList, solidRight, panelX + panelW + 160.0f * s, backdropTop, backdropBottom, 0.62f * headerAlpha, 0.0f, 26.0f * s);

		// --- header -------------------------------------------------------------------------------
		const auto header = ToUpper(Tr("Abstimmung", "Vote"));
		DrawLabel(a_drawList, _title, headerSize, { panelX, panelY }, gold, headerAlpha, header, 2.6f * s, 1.0f * s, 0.4f);

		const auto  votesText = vote.totalVotes == 1 ? std::string(Tr("1 Stimme", "1 vote")) : TrFormat("{} Stimmen", "{} votes", vote.totalVotes);
		const float votesSize = 17.0f * s;
		const float votesWidth = TextWidth(_body, votesSize, votesText);
		DrawLabel(a_drawList, _body, votesSize, { panelX + panelW - votesWidth, panelY + (headerSize - votesSize) * 0.4f }, kGrey, headerAlpha, votesText,
			0.0f, 1.0f * s);

		FadeLineFrom(a_drawList, panelX, panelX + panelW + 50.0f * s, lineY, std::max(1.0f, s), gold, 0.7f * headerAlpha);
		DiamondOutline(a_drawList, { panelX, lineY }, 3.5f * s, Col(gold, 0.9f * headerAlpha), std::max(1.0f, s));

		// --- options ------------------------------------------------------------------------------
		int maxVotes = 0;
		for (const auto& option : vote.options) {
			maxVotes = std::max(maxVotes, option.votes);
		}

		float y = listTop;
		for (std::size_t i = 0; i < count; ++i) {
			const auto& option = vote.options[i];
			const float appear = EaseOutCubic((_voteAge - 0.08f * static_cast<float>(i)) / 0.35f);
			const float alpha = appear * dim;
			const float x = panelX - (1.0f - appear) * 50.0f * s;

			const float share = vote.totalVotes > 0 ? static_cast<float>(option.votes) / static_cast<float>(vote.totalVotes) : 0.0f;
			_voteShare[i] += (share - _voteShare[i]) * std::min(1.0f, a_delta * 8.0f);
			const bool leader = option.votes > 0 && option.votes == maxVotes;

			// the leading option looks like the selected entry of a menu: a soft light band with thin
			// lines above and below that fade out at both ends
			if (leader) {
				const float x0 = x - 20.0f * s;
				const float x1 = x + panelW + 40.0f * s;
				const float mid = (x0 + x1) * 0.45f;
				HGradient(a_drawList, x0, mid, y, y + rowH, kGoldLight, 0.0f, 0.13f * alpha);
				HGradient(a_drawList, mid, x1, y, y + rowH, kGoldLight, 0.13f * alpha, 0.0f);
				FadeLine(a_drawList, x0, x1, y, std::max(1.0f, s), kGoldLight, 0.55f * alpha);
				FadeLine(a_drawList, x0, x1, y + rowH, std::max(1.0f, s), kGoldLight, 0.55f * alpha);
			}

			const Color textColor = leader ? kBright : kCream;
			KeyIcon(a_drawList, _caps, { x + 13.0f * s, y + rowH * 0.5f - 1.0f * s }, 25.0f * s, std::to_string(option.number), leader ? kGoldLight : gold,
				leader ? kBright : kCream, alpha, s);

			const auto  percent = std::format("{}%", static_cast<int>(std::lround(share * 100.0f)));
			const float percentSize = 19.0f * s;
			const float percentWidth = TextWidth(_body, percentSize, percent);
			const float percentX = x + panelW - percentWidth;
			DrawLabel(a_drawList, _body, percentSize, { percentX, y + 5.0f * s }, leader ? kGoldLight : kGrey, alpha, percent, 0.0f, 1.0f * s);

			// effect name, shrunk to fit between key and percentage
			const float nameX = x + 40.0f * s;
			const float available = percentX - nameX - 12.0f * s;
			float       size = 21.0f * s;
			const float width = TextWidth(_emphasis, size, option.name);
			if (width > available && width > 0.0f) {
				size = std::max(13.0f * s, size * available / width);
			}
			DrawLabel(a_drawList, _emphasis, size, { nameX, y + 4.0f * s + (21.0f * s - size) * 0.5f }, textColor, alpha, option.name, 0.0f, 1.1f * s);

			// vote share as a thin golden bar under the name
			const float barY = y + rowH - 8.0f * s;
			const float barH = std::max(2.0f, 3.0f * s);
			const float barRight = x + panelW;
			a_drawList->AddRectFilled({ nameX, barY }, { barRight, barY + barH }, Col(kCream, 0.08f * alpha));
			if (_voteShare[i] > 0.002f) {
				const float fillRight = nameX + (barRight - nameX) * Clamp01(_voteShare[i]);
				HGradient(a_drawList, nameX, fillRight, barY, barY + barH, leader ? kGoldLight : gold, (leader ? 0.95f : 0.55f) * alpha,
					(leader ? 0.75f : 0.4f) * alpha);
			}

			y += rowH + rowGap;
		}

		// --- footer: how to vote + connection state -----------------------------------------------
		const float footerAlpha = headerAlpha;
		DrawLabel(a_drawList, _body, hintSize, { panelX, footerTop }, kCream, 0.9f * footerAlpha, hint, 0.0f, 1.0f * s);

		const float statusX = footerOneLine ? panelX + panelW - statusWidth : panelX;
		const float statusY = footerOneLine ? footerTop + (hintSize - statusSize) * 0.6f : footerTop + 24.0f * s;
		Diamond(a_drawList, { statusX + 5.0f * s, statusY + statusSize * 0.6f }, 4.0f * s, Col(markColor, statusAlpha * footerAlpha));
		DrawLabel(a_drawList, _body, statusSize, { statusX + statusMarkW, statusY }, statusColor, statusAlpha * footerAlpha, status, 0.0f, 1.0f * s);

		if (showAuth) {
			y = footerBottom + 10.0f * s;
			Color authColor = kGrey;
			float authAlpha = 0.85f;
			switch (vote.auth) {
			case HUDAuth::kBusy:
				authColor = kCream;
				authAlpha = 0.5f + 0.4f * (0.5f + 0.5f * std::sin(_time * 4.0f));
				break;
			case HUDAuth::kProblem:
				authColor = kRed;
				authAlpha = 0.95f;
				break;
			default:
				break;
			}
			Diamond(a_drawList, { panelX + 5.0f * s, y + statusSize * 0.6f }, 4.0f * s, Col(vote.auth == HUDAuth::kOk ? gold : authColor, authAlpha * footerAlpha));
			DrawLabel(a_drawList, _body, statusSize, { panelX + 16.0f * s, y }, authColor, authAlpha * footerAlpha, vote.authText, 0.0f, 1.0f * s);
		}
	}
}
