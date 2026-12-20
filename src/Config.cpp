#include "Config.h"

#include "Paths.h"

#include <Windows.h>

#include <fstream>

namespace Chaos
{
	namespace
	{
		std::string Trim(std::string_view a_str)
		{
			const auto first = a_str.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_str.find_last_not_of(" \t\r\n");
			return std::string(a_str.substr(first, last - first + 1));
		}

		std::string Lower(std::string a_str)
		{
			std::ranges::transform(a_str, a_str.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_str;
		}

		std::optional<float> ParseFloat(const std::string& a_value)
		{
			try {
				std::string value = a_value;
				std::ranges::replace(value, ',', '.');  // "1,5" written by hand on a German system
				const float parsed = std::stof(value);
				if (std::isfinite(parsed)) {
					return parsed;
				}
				return std::nullopt;
			} catch (...) {
				return std::nullopt;
			}
		}

		std::optional<int> ParseInt(const std::string& a_value)
		{
			try {
				// Match the config tool: 08 is decimal, only an explicit 0x prefix selects hex.
				const bool hex = a_value.starts_with("0x") || a_value.starts_with("0X");
				return std::stoi(a_value, nullptr, hex ? 16 : 10);
			} catch (...) {
				return std::nullopt;
			}
		}

		std::optional<bool> ParseBool(const std::string& a_value)
		{
			const auto v = Lower(a_value);
			if (v == "1" || v == "true" || v == "yes" || v == "on" || v == "ja") {
				return true;
			}
			if (v == "0" || v == "false" || v == "no" || v == "off" || v == "nein") {
				return false;
			}
			return std::nullopt;
		}

		// "MeinKanal", "#meinkanal" or "https://www.twitch.tv/meinkanal" -> "meinkanal"
		std::string NormalizeChannel(std::string a_value)
		{
			a_value = Lower(Trim(a_value));
			if (const auto slash = a_value.find_last_of('/'); slash != std::string::npos) {
				a_value.erase(0, slash + 1);
			}
			if (a_value.starts_with('#') || a_value.starts_with('@')) {
				a_value.erase(0, 1);
			}
			const bool valid = !a_value.empty() && a_value.size() <= 25 &&
			                   std::ranges::all_of(a_value, [](unsigned char c) { return std::isalnum(c) || c == '_'; });
			return valid ? a_value : std::string{};
		}

		// "de", "deutsch", "en", "english", ... -> "de" / "en" / "auto"
		std::string ParseLanguage(const std::string& a_value)
		{
			const auto v = Lower(a_value);
			if (v == "de" || v == "deutsch" || v == "german" || v == "ger") {
				return "de";
			}
			if (v == "en" || v == "english" || v == "englisch" || v == "eng") {
				return "en";
			}
			if (!v.empty() && v != "auto") {
				logger::warn("INI: unknown sLanguage '{}', using the Windows language", a_value);
			}
			return "auto";
		}

		bool WindowsIsGerman()
		{
			return PRIMARYLANGID(::GetUserDefaultUILanguage()) == LANG_GERMAN;
		}

		std::optional<std::uint32_t> ParseColor(std::string a_value)
		{
			if (a_value.starts_with('#')) {
				a_value.erase(0, 1);
			} else if (a_value.starts_with("0x") || a_value.starts_with("0X")) {
				a_value.erase(0, 2);
			}
			try {
				return static_cast<std::uint32_t>(std::stoul(a_value, nullptr, 16)) & 0xFFFFFF;
			} catch (...) {
				return std::nullopt;
			}
		}
	}

	Config& Config::Get()
	{
		static Config singleton;
		return singleton;
	}

	void Config::Load()
	{
		const auto path = Paths::IniFile();

		std::ifstream file(path);
		if (!file) {
			logger::warn("Config {} not found, using defaults", Paths::ToUtf8(path));
		}

		std::string section;
		std::string line;
		bool        first = true;
		while (file && std::getline(file, line)) {
			if (first && line.starts_with("\xEF\xBB\xBF")) {
				line.erase(0, 3);
			}
			first = false;
			auto text = Trim(line);
			if (text.empty() || text[0] == ';' || text[0] == '#') {
				continue;
			}
			if (text.front() == '[' && text.back() == ']') {
				section = Lower(Trim(std::string_view(text).substr(1, text.size() - 2)));
				continue;
			}

			const auto eq = text.find('=');
			if (eq == std::string::npos) {
				continue;
			}
			const auto key = Lower(Trim(std::string_view(text).substr(0, eq)));
			// Split before trimming so "key = ; comment" has an empty value.
			const auto raw = std::string_view(text).substr(eq + 1);
			const auto value = Trim(raw.substr(0, raw.find(" ;")));

			if (section == "general") {
				if (key == "feffectinterval") {
					effectInterval = std::max(3.0f, ParseFloat(value).value_or(effectInterval));
				} else if (key == "ftimedduration") {
					timedDuration = std::max(1.0f, ParseFloat(value).value_or(timedDuration));
				} else if (key == "fshortduration") {
					shortDuration = std::max(1.0f, ParseFloat(value).value_or(shortDuration));
				} else if (key == "finstantdisplaytime") {
					instantDisplayTime = std::max(1.0f, ParseFloat(value).value_or(instantDisplayTime));
				} else if (key == "bstartenabled") {
					startEnabled = ParseBool(value).value_or(startEnabled);
				} else if (key == "slanguage") {
					language = ParseLanguage(value);
				} else if (key == "bbackupsave") {
					backupSave = ParseBool(value).value_or(backupSave);
				} else if (key == "ibackupstokeep") {
					backupsToKeep = std::clamp(ParseInt(value).value_or(backupsToKeep), 1, 100);
				} else if (key == "bresetwarptostart") {
					resetWarpToStart = ParseBool(value).value_or(resetWarpToStart);
				}
			} else if (section == "hotkeys") {
				Hotkey* target = key == "stoggle"            ? &hotkeyToggle :
				                 key == "snexteffect"        ? &hotkeyNext :
				                 key == "stestmode"          ? &hotkeyTest :
				                 key == "stwitchlogin"       ? &hotkeyLogin :
				                 key == "sreset"             ? &hotkeyReset :
				                 key == "sspiritashanywhere" ? &hotkeySpiritAsh :
				                 key == "snomimic"           ? &hotkeyNoMimic :
				                 key == "sstreamermode"      ? &hotkeyStreamerMode :
				                                               nullptr;
				if (target) {
					if (const auto hotkey = Hotkey::Parse(value)) {
						*target = *hotkey;
					} else {
						logger::warn("INI: unknown key '{}' for {}, keeping {}", value, key, target->DisplayName());
					}
				}
			} else if (section == "twitch") {
				if (key == "benabled") {
					twitchEnabled = ParseBool(value).value_or(twitchEnabled);
				} else if (key == "schannel") {
					twitchChannel = NormalizeChannel(value);
					if (!value.empty() && twitchChannel.empty()) {
						logger::warn("INI: '{}' is not a valid Twitch channel name", value);
					}
				} else if (key == "bproportionalvoting") {
					proportionalVoting = ParseBool(value).value_or(proportionalVoting);
				} else if (key == "brandomeffectoption") {
					randomEffectOption = ParseBool(value).value_or(randomEffectOption);
				} else if (key == "balternatevotenumbers") {
					alternateVoteNumbers = ParseBool(value).value_or(alternateVoteNumbers);
				} else if (key == "brandomvotenumbers") {
					randomVoteNumbers = ParseBool(value).value_or(randomVoteNumbers);
				} else if (key == "bchatmessages") {
					chatMessages = ParseBool(value).value_or(chatMessages);
				} else if (key == "bchatwinnermessage") {
					chatWinnerMessage = ParseBool(value).value_or(chatWinnerMessage);
				} else if (key == "bopenbrowserforlogin") {
					openBrowserForLogin = ParseBool(value).value_or(openBrowserForLogin);
				} else if (key == "sclientid") {
					// empty = keep the mod's own Client ID; players may use their own Twitch app instead
					if (const auto id = Trim(value); !id.empty()) {
						if (std::ranges::all_of(id, [](unsigned char c) { return std::isalnum(c); })) {
							clientId = id;
						} else {
							logger::warn("INI: sClientId contains invalid characters, using the mod's own Client ID");
						}
					}
				}
			} else if (section == "ui") {
				if (key == "bstreamermode") {
					streamerMode = ParseBool(value).value_or(streamerMode);
				} else if (key == "fscale") {
					uiScale = std::clamp(ParseFloat(value).value_or(uiScale), 0.25f, 4.0f);
				} else if (key == "sfontfile") {
					fontFile = value;
				} else if (key == "bshowtimerbar") {
					showTimerBar = ParseBool(value).value_or(showTimerBar);
				} else if (key == "bshoweffectlist") {
					showEffectList = ParseBool(value).value_or(showEffectList);
				} else if (key == "bshowvotepanel") {
					showVotePanel = ParseBool(value).value_or(showVotePanel);
				} else if (key == "bvotepanelright") {
					votePanelRight = ParseBool(value).value_or(votePanelRight);
				} else if (key == "bshowvotedetails") {
					showVoteDetails = ParseBool(value).value_or(showVoteDetails);
				} else if (key == "bshoweffectbanner") {
					showEffectBanner = ParseBool(value).value_or(showEffectBanner);
				} else if (key == "saccentcolor") {
					accentColor = ParseColor(value).value_or(accentColor);
				}
			} else if (section == "toggles") {
				if (key == "bspiritashanywhere") {
					spiritAshAnywhere = ParseBool(value).value_or(spiritAshAnywhere);
				} else if (key == "bnomimic") {
					noMimic = ParseBool(value).value_or(noMimic);
				} else if (key == "bgivespiritbell") {
					giveSpiritBell = ParseBool(value).value_or(giveSpiritBell);
				}
			} else if (section == "effects") {
				if (const auto weight = ParseInt(value)) {
					effectWeights[key] = std::max(0, *weight);
				}
			} else if (section == "cooldowns") {
				if (const auto seconds = ParseFloat(value)) {
					effectCooldowns[key] = std::max(0.0f, *seconds);
				}
			} else if (section == "durations") {
				if (const auto seconds = ParseFloat(value)) {
					effectDurations[key] = std::max(1.0f, *seconds);
				}
			}
		}

		english = language == "en" || (language == "auto" && !WindowsIsGerman());
		logger::info("Language: {} (sLanguage = {})", english ? "English" : "German", language);

		logger::info("Config loaded: interval {}s, normal effects {}s, short effects {}s, {} weight / {} cooldown / {} duration overrides",
			effectInterval, timedDuration, shortDuration, effectWeights.size(), effectCooldowns.size(), effectDurations.size());
		logger::info("Hotkeys: pause [{}], next [{}], test [{}], Twitch login [{}], reset [{}], spirit ashes [{}], no mimic [{}], streamer mode [{}]",
			hotkeyToggle.DisplayName(), hotkeyNext.DisplayName(), hotkeyTest.DisplayName(), hotkeyLogin.DisplayName(),
			hotkeyReset.DisplayName(), hotkeySpiritAsh.DisplayName(), hotkeyNoMimic.DisplayName(), hotkeyStreamerMode.DisplayName());
		if (VotingEnabled()) {
			logger::info("Twitch voting: channel #{}, {} voting{}{}", twitchChannel,
				proportionalVoting ? "proportional" : "majority",
				randomEffectOption ? ", random-effect option" : "",
				randomVoteNumbers ? ", random numbers" : alternateVoteNumbers ? ", alternating numbers" : ", fixed numbers");
		} else {
			logger::info("Twitch voting off ({})", twitchEnabled ? "no channel set" : "disabled");
		}
	}

	int Config::WeightFor(std::string_view a_id, int a_default) const
	{
		const auto it = effectWeights.find(Lower(std::string(a_id)));
		return it != effectWeights.end() ? it->second : a_default;
	}

	std::optional<float> Config::CooldownFor(std::string_view a_id) const
	{
		const auto it = effectCooldowns.find(Lower(std::string(a_id)));
		return it != effectCooldowns.end() ? std::optional(it->second) : std::nullopt;
	}

	std::optional<float> Config::DurationFor(std::string_view a_id) const
	{
		const auto it = effectDurations.find(Lower(std::string(a_id)));
		return it != effectDurations.end() ? std::optional(it->second) : std::nullopt;
	}
}
