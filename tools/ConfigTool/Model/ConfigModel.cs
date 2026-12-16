using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Windows.Media;
using ChaosConfig.Core;

namespace ChaosConfig.Model
{
	public sealed class EffectGroup : ObservableObject
	{
		public string Key { get; set; }  // PLAYER, MOVEMENT, ..., MORE
		public string Title => Loc.T("Group." + Key);
		public List<EffectItem> Items { get; set; }
	}

	public sealed class EffectItem : ObservableObject
	{
		readonly ConfigModel _owner;
		int _lastWeight;
		double _defaultDuration;
		bool _ready;

		public EffectItem(ConfigModel a_owner, EffectInfo a_info, int a_weight, double a_duration, double a_cooldown, bool a_known)
		{
			_owner = a_owner;
			Info = a_info;
			Known = a_known;
			SliderMax = Math.Max(20, a_weight);
			_lastWeight = a_weight > 0 ? a_weight : Math.Max(1, a_info.DefaultWeight);
			Weight = a_weight;
			_defaultDuration = a_owner.DefaultDuration(a_info);
			Duration = a_duration;
			Cooldown = a_cooldown;
			_ready = true;
		}

		public EffectInfo Info { get; }
		public bool Known { get; }
		public bool Timed => Info.Timed;
		public string Name => Loc.English && !string.IsNullOrEmpty(Info.NameEn) ? Info.NameEn : Info.Name;

		public string Description
		{
			get {
				if (!Known) {
					return Loc.T("Effects.Unknown") + " · " + Info.Id;
				}
				var text = Loc.English && !string.IsNullOrEmpty(Info.DescriptionEn) ? Info.DescriptionEn : Info.Description;
				return Info.EnabledByDefault ? text : text + " · " + Loc.T("Effects.OffByDefault");
			}
		}

		public string Tooltip => Info.Id;
		public string WeightName => Loc.F("Effects.WeightOf", Name);
		public string DurationName => Loc.F("Effects.DurationOf", Name);
		public string CooldownName => Loc.F("Effects.CooldownOf", Name);
		public string DurationTip => Timed ? Loc.F("Effects.DurationTip", _defaultDuration.ToString("0.##", Loc.Culture)) : Loc.T("Effects.Instant");
		public string CooldownTip => Loc.F("Effects.CooldownTip", Info.Cooldown.ToString("0", Loc.Culture));

		public int Weight
		{
			get => Get(0);
			set => Set(Math.Max(0, Math.Min(1000, value)));
		}

		public bool Enabled
		{
			get => Weight > 0;
			set {
				if (value != Enabled) {
					Weight = value ? Math.Max(1, _lastWeight) : 0;
				}
			}
		}

		/// <summary>Seconds of a timed effect ([Durations]); equal to the default = no entry (it follows the General page).</summary>
		public double Duration
		{
			get => Get(0.0);
			set => Set(Timed ? Math.Max(1.0, Math.Min(3600.0, value)) : 0.0);
		}

		/// <summary>Seconds before it may come again ([Cooldowns]).</summary>
		public double Cooldown
		{
			get => Get(0.0);
			set => Set(Math.Max(0.0, Math.Min(36000.0, value)));
		}

		public bool HasOwnDuration => Timed && Math.Abs(Duration - _defaultDuration) > 0.0005;
		public bool HasOwnCooldown => Known && Math.Abs(Cooldown - Info.Cooldown) > 0.0005;

		public int SliderMax
		{
			get => Get(20);
			private set => Set(value);
		}

		public string Share
		{
			get => Get("");
			private set => Set(value);
		}

		internal void UpdateShare(long a_total) =>
			Share = Weight > 0 && a_total > 0 ? (100.0 * Weight / a_total).ToString("0.0", Loc.Culture) + " %" : "–";

		/// <summary>The length of long / short effects changed: follow it, unless this effect has its own duration.</summary>
		internal void UpdateDefaultDuration()
		{
			var own = HasOwnDuration;
			_defaultDuration = _owner.DefaultDuration(Info);
			if (Timed && !own) {
				Duration = _defaultDuration;
			}
			Raise(nameof(HasOwnDuration));
			Raise(nameof(DurationTip));
		}

		internal void ResetToDefault()
		{
			Weight = Info.StartWeight;
			if (Known) {
				Duration = _defaultDuration;
				Cooldown = Info.Cooldown;
			}
		}

		protected override void OnValueChanged(string a_name)
		{
			switch (a_name) {
			case nameof(Weight):
				if (Weight > 0) {
					_lastWeight = Weight;
				}
				if (Weight > SliderMax) {
					SliderMax = Weight;
				}
				Raise(nameof(Enabled));
				_owner.OnEffectWeightChanged();
				break;
			case nameof(Duration):
				Raise(nameof(HasOwnDuration));
				if (_ready) {
					_owner.OnEffectValueChanged();
				}
				break;
			case nameof(Cooldown):
				Raise(nameof(HasOwnCooldown));
				if (_ready) {
					_owner.OnEffectValueChanged();
				}
				break;
			}
		}
	}

	/// <summary>All settings of TotallyEldenChaos.ini. Defaults and limits mirror src/Config.h / Config.cpp.</summary>
	public sealed class ConfigModel : ObservableObject
	{
		static readonly CultureInfo s_inv = CultureInfo.InvariantCulture;
		static readonly HashSet<string> s_transient = new HashSet<string> {
			nameof(IsDirty), nameof(CapturingSlot), nameof(HotkeyWarnings), nameof(ChannelError), nameof(ClientIdError),
			nameof(AccentError), nameof(FontWarning), nameof(AccentBrush), nameof(MajorityVoting), nameof(ChatHint),
			nameof(EffectSummary), nameof(EffectGroups),
			nameof(LanguageAuto), nameof(LanguageGerman), nameof(LanguageEnglish),
		};

		bool _loading;

		public ConfigModel() => LoadDefaults();

		// ---------------- [General]

		/// <summary>sLanguage: "auto" (the language of Windows), "de" or "en". Also the language of this tool.</summary>
		public string Language { get => Get("auto"); set => Set(ParseLanguage(value)); }
		public bool LanguageAuto { get => Language == "auto"; set { if (value) Language = "auto"; } }
		public bool LanguageGerman { get => Language == "de"; set { if (value) Language = "de"; } }
		public bool LanguageEnglish { get => Language == "en"; set { if (value) Language = "en"; } }

		/// <summary>Same spellings as the DLL (src/Config.cpp ParseLanguage).</summary>
		public static string ParseLanguage(string a_value)
		{
			switch ((a_value ?? "").Trim().ToLowerInvariant()) {
			case "de": case "deutsch": case "german": case "ger": return "de";
			case "en": case "english": case "englisch": case "eng": return "en";
			default: return "auto";
			}
		}

		/// <summary>Texts computed in code follow the new language (the XAML texts update by themselves).</summary>
		public void RefreshLanguage()
		{
			_loading = true;
			try {
				foreach (var name in new[] { nameof(HotkeyToggle), nameof(Channel), nameof(ClientId), nameof(AccentColor), nameof(FontFile) }) {
					OnValueChanged(name);
				}
				OnEffectWeightChanged();
			} finally {
				_loading = false;
			}
			foreach (var group in EffectGroups ?? new List<EffectGroup>()) {
				group.RaiseAll();
				foreach (var effect in group.Items) {
					effect.RaiseAll();
				}
			}
			RaiseAll();
		}

		public double EffectInterval { get => Get(30.0); set => Set(Math.Max(3.0, value)); }
		public double TimedDuration { get => Get(90.0); set => Set(Math.Max(1.0, Math.Min(3600.0, value))); }
		public double ShortDuration { get => Get(30.0); set => Set(Math.Max(1.0, Math.Min(3600.0, value))); }
		public double InstantDisplayTime { get => Get(12.0); set => Set(Math.Max(1.0, value)); }
		public bool StartEnabled { get => Get(true); set => Set(value); }
		public bool BackupSave { get => Get(true); set => Set(value); }
		public int BackupsToKeep { get => Get(10); set => Set(Math.Max(1, Math.Min(100, value))); }
		public bool ResetWarpToStart { get => Get(true); set => Set(value); }

		// ---------------- [Hotkeys]

		public static readonly string[] HotkeySlots = { "Toggle", "Next", "Test", "Reset", "Login", "SpiritAsh", "NoMimic" };

		static readonly Dictionary<string, (string IniKey, string Default)> s_hotkeys = new Dictionary<string, (string, string)> {
			["Toggle"] = ("sToggle", "Ende"),
			["Next"] = ("sNextEffect", "Bild ab"),
			["Test"] = ("sTestMode", "Bild auf"),
			["Reset"] = ("sReset", "Strg+Ende"),
			["Login"] = ("sTwitchLogin", "Einfg"),
			["SpiritAsh"] = ("sSpiritAshAnywhere", "Strg+F8"),
			["NoMimic"] = ("sNoMimic", "Strg+F9"),
		};

		public string HotkeyToggle { get => Get("Ende"); set => Set(value ?? ""); }
		public string HotkeyNext { get => Get("Bild ab"); set => Set(value ?? ""); }
		public string HotkeyTest { get => Get("Bild auf"); set => Set(value ?? ""); }
		public string HotkeyReset { get => Get("Strg+Ende"); set => Set(value ?? ""); }
		public string HotkeyLogin { get => Get("Einfg"); set => Set(value ?? ""); }
		public string HotkeySpiritAsh { get => Get("Strg+F8"); set => Set(value ?? ""); }
		public string HotkeyNoMimic { get => Get("Strg+F9"); set => Set(value ?? ""); }

		public string HotkeyToggleText => HotkeyDisplay("Toggle");
		public string HotkeyNextText => HotkeyDisplay("Next");
		public string HotkeyTestText => HotkeyDisplay("Test");
		public string HotkeyResetText => HotkeyDisplay("Reset");
		public string HotkeyLoginText => HotkeyDisplay("Login");
		public string HotkeySpiritAshText => HotkeyDisplay("SpiritAsh");
		public string HotkeyNoMimicText => HotkeyDisplay("NoMimic");

		/// <summary>Slot that waits for a key press ("Toggle", "Next", ...), or null.</summary>
		public string CapturingSlot { get => Get<string>(null); set => Set(value); }

		public string HotkeyWarnings { get => Get(""); private set => Set(value); }

		public string GetHotkey(string a_slot) => (string)GetType().GetProperty("Hotkey" + a_slot).GetValue(this);

		public void SetHotkey(string a_slot, string a_text) => GetType().GetProperty("Hotkey" + a_slot).SetValue(this, a_text);

		string HotkeyDisplay(string a_slot) =>
			CapturingSlot == a_slot ? Loc.T("Keys.Press") : HotkeyText.Describe(GetHotkey(a_slot));

		// ---------------- [Toggles]

		public bool SpiritAshAnywhere { get => Get(false); set => Set(value); }
		public bool NoMimic { get => Get(false); set => Set(value); }
		public bool GiveSpiritBell { get => Get(false); set => Set(value); }

		// ---------------- [Twitch]

		public bool TwitchEnabled { get => Get(true); set => Set(value); }
		public string Channel { get => Get(""); set => Set(value ?? ""); }
		public bool ProportionalVoting { get => Get(false); set => Set(value); }
		public bool MajorityVoting { get => !ProportionalVoting; set => ProportionalVoting = !value; }
		public bool RandomEffectOption { get => Get(false); set => Set(value); }
		public bool AlternateVoteNumbers { get => Get(false); set => Set(value); }
		public bool ChatMessages { get => Get(false); set => Set(value); }
		public bool ChatWinnerMessage { get => Get(true); set => Set(value); }
		public string ClientId { get => Get(""); set => Set(value ?? ""); }
		public bool OpenBrowserForLogin { get => Get(true); set => Set(value); }

		public string ChannelError { get => Get(""); private set => Set(value); }
		public string ClientIdError { get => Get(""); private set => Set(value); }
		public string ChatHint { get => Get(""); private set => Set(value); }

		/// <summary>The Client ID the login uses: the INI's own one, or the mod's built-in one.</summary>
		public string EffectiveClientId => ClientIdError.Length == 0 && ClientId.Trim().Length > 0 ? ClientId.Trim() : TwitchLogin.DefaultClientId;

		/// <summary>Same rules as the DLL: "MeinKanal", "#meinkanal" or a twitch.tv link -> "meinkanal"; null if invalid.</summary>
		public static string NormalizeChannel(string a_value)
		{
			var value = (a_value ?? "").Trim().ToLowerInvariant();
			var slash = value.LastIndexOf('/');
			if (slash >= 0) {
				value = value.Substring(slash + 1);
			}
			if (value.StartsWith("#", StringComparison.Ordinal) || value.StartsWith("@", StringComparison.Ordinal)) {
				value = value.Substring(1);
			}
			return Regex.IsMatch(value, "^[a-z0-9_]{1,25}$") ? value : null;
		}

		// ---------------- [UI]

		public double Scale { get => Get(1.0); set => Set(Math.Max(0.25, Math.Min(4.0, value))); }
		public string FontFile { get => Get(""); set => Set(value ?? ""); }  // empty = the mod's own fonts
		public bool ShowTimerBar { get => Get(true); set => Set(value); }
		public bool ShowEffectList { get => Get(true); set => Set(value); }
		public bool ShowVotePanel { get => Get(true); set => Set(value); }
		public bool ShowEffectBanner { get => Get(false); set => Set(value); }
		public const string DefaultAccent = "C9A962";  // the gold of Elden Ring's menus (src/Config.h kDefaultAccent)
		public string AccentColor { get => Get(DefaultAccent); set => Set((value ?? "").Trim()); }

		public string AccentError { get => Get(""); private set => Set(value); }
		public string FontWarning { get => Get(""); private set => Set(value); }
		public Brush AccentBrush { get => Get<Brush>(Brushes.Transparent); private set => Set(value); }

		static string NormalizeColor(string a_value)
		{
			var value = (a_value ?? "").Trim();
			if (value.StartsWith("#", StringComparison.Ordinal)) {
				value = value.Substring(1);
			} else if (value.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) {
				value = value.Substring(2);
			}
			return Regex.IsMatch(value, "^[0-9a-fA-F]{6}$") ? value.ToUpperInvariant() : null;
		}

		// ---------------- [Effects] / [Durations] / [Cooldowns]

		public List<EffectGroup> EffectGroups { get => Get<List<EffectGroup>>(null); private set => Set(value); }
		public IEnumerable<EffectItem> AllEffects => EffectGroups?.SelectMany(g => g.Items) ?? Enumerable.Empty<EffectItem>();

		public string EffectSummary { get => Get(""); private set => Set(value); }

		internal double DefaultDuration(EffectInfo a_info) =>
			a_info.Length == EffectLength.Normal ? TimedDuration :
			a_info.Length == EffectLength.Short  ? ShortDuration :
			                                       a_info.Seconds;

		internal void OnEffectWeightChanged()
		{
			if (EffectGroups == null) {
				return;
			}
			var total = AllEffects.Sum(e => (long)e.Weight);
			foreach (var effect in AllEffects) {
				effect.UpdateShare(total);
			}
			var active = AllEffects.Count(e => e.Weight > 0);
			EffectSummary = active == 0 ? Loc.T("Effects.NoneActive") : Loc.F("Effects.Summary", active, AllEffects.Count());
			OnEffectValueChanged();
		}

		internal void OnEffectValueChanged()
		{
			if (!_loading && EffectGroups != null) {
				IsDirty = true;
			}
		}

		public void SetAllEffects(bool a_enabled)
		{
			foreach (var effect in AllEffects) {
				effect.Enabled = a_enabled;
			}
		}

		public void ResetEffects()
		{
			foreach (var effect in AllEffects.Where(e => e.Known)) {
				effect.ResetToDefault();
			}
		}

		// ---------------- state

		public bool IsDirty { get => Get(false); set => Set(value); }

		public bool HasErrors => ChannelError.Length > 0 || ClientIdError.Length > 0 || AccentError.Length > 0;

		protected override void OnValueChanged(string a_name)
		{
			switch (a_name) {
			case nameof(HotkeyToggle):
			case nameof(HotkeyNext):
			case nameof(HotkeyTest):
			case nameof(HotkeyReset):
			case nameof(HotkeyLogin):
			case nameof(HotkeySpiritAsh):
			case nameof(HotkeyNoMimic):
			case nameof(CapturingSlot):
				foreach (var slot in HotkeySlots) {
					Raise("Hotkey" + slot + "Text");
				}
				UpdateHotkeyWarnings();
				break;
			case nameof(TimedDuration):
			case nameof(ShortDuration):
				foreach (var effect in AllEffects) {
					effect.UpdateDefaultDuration();
				}
				break;
			case nameof(Channel):
			case nameof(TwitchEnabled):
			case nameof(ChatMessages):
				var normalized = NormalizeChannel(Channel);
				ChannelError = Channel.Trim().Length > 0 && normalized == null ? Loc.T("Vote.ChannelError") : "";
				ChatHint = ChatMessages && (!TwitchEnabled || normalized == null) ? Loc.T("Chat.Hint") : "";
				break;
			case nameof(ProportionalVoting):
				Raise(nameof(MajorityVoting));
				break;
			case nameof(Language):
				Raise(nameof(LanguageAuto));
				Raise(nameof(LanguageGerman));
				Raise(nameof(LanguageEnglish));
				break;
			case nameof(ClientId):
				ClientIdError = ClientId.Trim().All(char.IsLetterOrDigit) && ClientId.Trim().All(c => c < 128) ? "" : Loc.T("ClientId.Error");
				break;
			case nameof(AccentColor):
				var color = NormalizeColor(AccentColor);
				AccentError = color == null ? Loc.T("Look.AccentError") : "";
				if (color != null) {
					var rgb = Convert.ToInt32(color, 16);
					AccentBrush = new SolidColorBrush(Color.FromRgb((byte)(rgb >> 16), (byte)(rgb >> 8), (byte)rgb));
				}
				break;
			case nameof(FontFile):
				FontWarning = FontFile.Trim().Length > 0 && !FontExists(FontFile.Trim()) ? Loc.T("Look.FontWarning") : "";
				break;
			}

			if (!_loading && !s_transient.Contains(a_name)) {
				IsDirty = true;
			}
		}

		void UpdateHotkeyWarnings()
		{
			var labels = HotkeySlots.ToDictionary(slot => slot, slot => Loc.T("Keys.Label." + slot));
			var warnings = new List<string>();
			var parsed = new Dictionary<string, Hotkey>();
			foreach (var slot in HotkeySlots) {
				if (!HotkeyText.TryParse(GetHotkey(slot), out var hotkey)) {
					warnings.Add(Loc.F("Keys.UnknownWarn", labels[slot]));
					continue;
				}
				if (hotkey.IsBound) {
					parsed[slot] = hotkey;
					var conflict = HotkeyText.GameConflict(hotkey);
					if (conflict != null) {
						warnings.Add($"{labels[slot]}: {conflict}.");
					}
				}
			}
			foreach (var group in parsed.GroupBy(p => p.Value).Where(g => g.Count() > 1)) {
				warnings.Add(Loc.F("Keys.Double", string.Join(Loc.T("Keys.And"), group.Select(p => labels[p.Key]))));
			}
			HotkeyWarnings = string.Join("\n", warnings);
		}

		// ---------------- load / save

		public void LoadDefaults() => Load(IniFile.Empty());

		public void Load(IniFile a_ini)
		{
			_loading = true;
			try {
				Language = a_ini.Get("General", "sLanguage") ?? "auto";
				EffectInterval = ReadDouble(a_ini, "General", "fEffectInterval", 30.0);
				TimedDuration = ReadDouble(a_ini, "General", "fTimedDuration", 90.0);
				ShortDuration = ReadDouble(a_ini, "General", "fShortDuration", 30.0);
				InstantDisplayTime = ReadDouble(a_ini, "General", "fInstantDisplayTime", 12.0);
				StartEnabled = ReadBool(a_ini, "General", "bStartEnabled", true);
				BackupSave = ReadBool(a_ini, "General", "bBackupSave", true);
				BackupsToKeep = TryParseInt(a_ini.Get("General", "iBackupsToKeep"), out var keep) ? keep : 10;
				ResetWarpToStart = ReadBool(a_ini, "General", "bResetWarpToStart", true);

				foreach (var slot in HotkeySlots) {
					SetHotkey(slot, a_ini.Get("Hotkeys", s_hotkeys[slot].IniKey) ?? s_hotkeys[slot].Default);
				}
				CapturingSlot = null;

				SpiritAshAnywhere = ReadBool(a_ini, "Toggles", "bSpiritAshAnywhere", false);
				NoMimic = ReadBool(a_ini, "Toggles", "bNoMimic", false);
				GiveSpiritBell = ReadBool(a_ini, "Toggles", "bGiveSpiritBell", false);

				TwitchEnabled = ReadBool(a_ini, "Twitch", "bEnabled", true);
				Channel = a_ini.Get("Twitch", "sChannel") ?? "";
				ProportionalVoting = ReadBool(a_ini, "Twitch", "bProportionalVoting", false);
				RandomEffectOption = ReadBool(a_ini, "Twitch", "bRandomEffectOption", false);
				AlternateVoteNumbers = ReadBool(a_ini, "Twitch", "bAlternateVoteNumbers", false);
				ChatMessages = ReadBool(a_ini, "Twitch", "bChatMessages", false);
				ChatWinnerMessage = ReadBool(a_ini, "Twitch", "bChatWinnerMessage", true);
				ClientId = a_ini.Get("Twitch", "sClientId") ?? "";
				OpenBrowserForLogin = ReadBool(a_ini, "Twitch", "bOpenBrowserForLogin", true);

				Scale = ReadDouble(a_ini, "UI", "fScale", 1.0);
				FontFile = a_ini.Get("UI", "sFontFile") ?? "";
				ShowTimerBar = ReadBool(a_ini, "UI", "bShowTimerBar", true);
				ShowEffectList = ReadBool(a_ini, "UI", "bShowEffectList", true);
				ShowVotePanel = ReadBool(a_ini, "UI", "bShowVotePanel", true);
				ShowEffectBanner = ReadBool(a_ini, "UI", "bShowEffectBanner", false);
				AccentColor = a_ini.Get("UI", "sAccentColor") ?? DefaultAccent;

				LoadEffects(a_ini);
			} finally {
				_loading = false;
			}
			// computed texts for values that did not change during this load
			foreach (var name in new[] { nameof(HotkeyToggle), nameof(Channel), nameof(ClientId), nameof(AccentColor), nameof(FontFile) }) {
				_loading = true;
				OnValueChanged(name);
				_loading = false;
			}
			_loading = true;
			OnEffectWeightChanged();
			_loading = false;
			IsDirty = false;
		}

		static string Lookup(IList<KeyValuePair<string, string>> a_entries, string a_id) =>
			a_entries.LastOrDefault(e => string.Equals(e.Key, a_id, StringComparison.OrdinalIgnoreCase)).Value;

		void LoadEffects(IniFile a_ini)
		{
			var weights = a_ini.Entries("Effects");
			var durations = a_ini.Entries("Durations");
			var cooldowns = a_ini.Entries("Cooldowns");

			EffectItem Create(EffectInfo a_info, bool a_known)
			{
				var weight = TryParseInt(Lookup(weights, a_info.Id), out var w) ? Math.Max(0, w) : a_info.StartWeight;
				var duration = TryParseDouble(Lookup(durations, a_info.Id), out var d) ? Math.Max(1.0, d) : DefaultDuration(a_info);
				var cooldown = TryParseDouble(Lookup(cooldowns, a_info.Id), out var c) ? Math.Max(0.0, c) : a_info.Cooldown;
				return new EffectItem(this, a_info, weight, duration, cooldown, a_known);
			}

			var groups = new List<EffectGroup>();
			foreach (var key in EffectCatalog.GroupOrder) {
				var items = EffectCatalog.All.Where(i => i.Group == key).Select(i => Create(i, true)).ToList();
				if (items.Count > 0) {
					groups.Add(new EffectGroup { Key = key, Items = items });
				}
			}

			// effects of a newer DLL version that this tool does not know yet
			var unknown = weights
				.Where(e => !EffectCatalog.All.Any(i => string.Equals(i.Id, e.Key, StringComparison.OrdinalIgnoreCase)) && TryParseInt(e.Value, out _))
				.Select(e => Create(new EffectInfo { Id = e.Key, Name = e.Key, NameEn = e.Key, Group = "MORE", Cooldown = 60, EnabledByDefault = true }, false))
				.ToList();
			if (unknown.Count > 0) {
				groups.Add(new EffectGroup { Key = "MORE", Items = unknown });
			}
			EffectGroups = groups;
		}

		/// <summary>Checks the input. Returns a message for the first problem, or null if everything can be saved.</summary>
		public string Validate()
		{
			if (ChannelError.Length > 0) {
				return Loc.F("Validate.Twitch", ChannelError);
			}
			if (ClientIdError.Length > 0) {
				return Loc.F("Validate.Twitch", ClientIdError);
			}
			if (AccentError.Length > 0) {
				return Loc.F("Validate.Display", AccentError);
			}
			return null;
		}

		/// <summary>Writes every setting whose value differs from the file, so untouched lines stay byte for byte.</summary>
		public void Save(IniFile a_ini)
		{
			var currentLanguage = a_ini.Get("General", "sLanguage");
			if (currentLanguage == null ? Language != "auto" : ParseLanguage(currentLanguage) != Language) {
				a_ini.Set("General", "sLanguage", Language);
			}
			WriteDouble(a_ini, "General", "fEffectInterval", EffectInterval);
			WriteDouble(a_ini, "General", "fTimedDuration", TimedDuration);
			WriteDouble(a_ini, "General", "fShortDuration", ShortDuration);
			a_ini.Remove("General", "fDurationScale");  // version 0.1.0
			WriteDouble(a_ini, "General", "fInstantDisplayTime", InstantDisplayTime);
			WriteBool(a_ini, "General", "bStartEnabled", StartEnabled);
			WriteBool(a_ini, "General", "bBackupSave", BackupSave);
			WriteInt(a_ini, "General", "iBackupsToKeep", BackupsToKeep);
			WriteBool(a_ini, "General", "bResetWarpToStart", ResetWarpToStart);

			foreach (var slot in HotkeySlots) {
				WriteHotkey(a_ini, s_hotkeys[slot].IniKey, GetHotkey(slot));
			}

			WriteBool(a_ini, "Toggles", "bSpiritAshAnywhere", SpiritAshAnywhere);
			WriteBool(a_ini, "Toggles", "bNoMimic", NoMimic);
			WriteBool(a_ini, "Toggles", "bGiveSpiritBell", GiveSpiritBell);

			WriteBool(a_ini, "Twitch", "bEnabled", TwitchEnabled);
			WriteString(a_ini, "Twitch", "sChannel", NormalizeChannel(Channel) ?? "");
			WriteBool(a_ini, "Twitch", "bProportionalVoting", ProportionalVoting);
			WriteBool(a_ini, "Twitch", "bRandomEffectOption", RandomEffectOption);
			WriteBool(a_ini, "Twitch", "bAlternateVoteNumbers", AlternateVoteNumbers);
			WriteBool(a_ini, "Twitch", "bChatMessages", ChatMessages);
			WriteBool(a_ini, "Twitch", "bChatWinnerMessage", ChatWinnerMessage);
			WriteString(a_ini, "Twitch", "sClientId", ClientId.Trim());
			WriteBool(a_ini, "Twitch", "bOpenBrowserForLogin", OpenBrowserForLogin);

			WriteDouble(a_ini, "UI", "fScale", Scale);
			WriteString(a_ini, "UI", "sFontFile", FontFile.Trim());
			WriteBool(a_ini, "UI", "bShowTimerBar", ShowTimerBar);
			WriteBool(a_ini, "UI", "bShowEffectList", ShowEffectList);
			WriteBool(a_ini, "UI", "bShowVotePanel", ShowVotePanel);
			WriteBool(a_ini, "UI", "bShowEffectBanner", ShowEffectBanner);
			WriteString(a_ini, "UI", "sAccentColor", NormalizeColor(AccentColor) ?? DefaultAccent, StringComparison.OrdinalIgnoreCase);

			foreach (var effect in AllEffects) {
				var id = effect.Info.Id;
				var current = a_ini.Get("Effects", id);
				if (current == null || !TryParseInt(current, out var weight) || Math.Max(0, weight) != effect.Weight) {
					a_ini.Set("Effects", id, effect.Weight.ToString(s_inv));
				}
				// own durations / cooldowns only where they differ from the default, so the rest follows the General page
				if (effect.HasOwnDuration) {
					WriteDouble(a_ini, "Durations", id, effect.Duration);
				} else {
					a_ini.Remove("Durations", id);
				}
				if (effect.HasOwnCooldown) {
					WriteDouble(a_ini, "Cooldowns", id, effect.Cooldown);
				} else if (effect.Known) {
					a_ini.Remove("Cooldowns", id);
				}
			}
		}

		/// <summary>The DLL resolves a relative font path against its own folder (next to the INI).</summary>
		public string IniFolder { get; set; }

		bool FontExists(string a_path)
		{
			try {
				if (Path.IsPathRooted(a_path)) {
					return File.Exists(a_path);
				}
				return IniFolder != null && File.Exists(Path.Combine(IniFolder, a_path));
			} catch (ArgumentException) {
				return false;  // invalid characters in the path
			}
		}

		// ---------------- INI value helpers (same parsing as the DLL)

		static double ReadDouble(IniFile a_ini, string a_section, string a_key, double a_default) =>
			TryParseDouble(a_ini.Get(a_section, a_key), out var value) ? value : a_default;

		static bool ReadBool(IniFile a_ini, string a_section, string a_key, bool a_default) =>
			ParseBool(a_ini.Get(a_section, a_key)) ?? a_default;

		static bool TryParseDouble(string a_text, out double a_value)
		{
			a_value = 0;
			if (string.IsNullOrWhiteSpace(a_text)) {
				return false;
			}
			// the DLL accepts "1,5" written by hand on a German system and reads the leading number ("30.0s" -> 30)
			var match = Regex.Match(a_text.Trim().Replace(',', '.'), @"^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?");
			return match.Success && double.TryParse(match.Value, NumberStyles.Float, s_inv, out a_value);
		}

		static bool TryParseInt(string a_text, out int a_value)
		{
			a_value = 0;
			var text = (a_text ?? "").Trim();
			if (text.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) {
				return int.TryParse(text.Substring(2), NumberStyles.AllowHexSpecifier, s_inv, out a_value);
			}
			var match = Regex.Match(text, @"^[+-]?\d+");
			return match.Success && int.TryParse(match.Value, NumberStyles.AllowLeadingSign, s_inv, out a_value);
		}

		static bool? ParseBool(string a_text)
		{
			switch ((a_text ?? "").Trim().ToLowerInvariant()) {
			case "1": case "true": case "yes": case "on": case "ja": return true;
			case "0": case "false": case "no": case "off": case "nein": return false;
			default: return null;
			}
		}

		static void WriteDouble(IniFile a_ini, string a_section, string a_key, double a_value)
		{
			if (TryParseDouble(a_ini.Get(a_section, a_key), out var current) && Math.Abs(current - a_value) < 0.0005) {
				return;
			}
			a_ini.Set(a_section, a_key, a_value.ToString("0.0##", s_inv));
		}

		static void WriteInt(IniFile a_ini, string a_section, string a_key, int a_value)
		{
			if (TryParseInt(a_ini.Get(a_section, a_key), out var current) && current == a_value) {
				return;
			}
			a_ini.Set(a_section, a_key, a_value.ToString(s_inv));
		}

		static void WriteBool(IniFile a_ini, string a_section, string a_key, bool a_value)
		{
			if (ParseBool(a_ini.Get(a_section, a_key)) == a_value) {
				return;
			}
			a_ini.Set(a_section, a_key, a_value ? "true" : "false");
		}

		static void WriteString(IniFile a_ini, string a_section, string a_key, string a_value, StringComparison a_comparison = StringComparison.Ordinal)
		{
			var current = a_ini.Get(a_section, a_key);
			if (current != null && string.Equals(current, a_value, a_comparison)) {
				return;
			}
			a_ini.Set(a_section, a_key, a_value);
		}

		static void WriteHotkey(IniFile a_ini, string a_key, string a_value)
		{
			var current = a_ini.Get("Hotkeys", a_key);
			if (current != null && HotkeyText.TryParse(current, out var a) && HotkeyText.TryParse(a_value, out var b) && a.Equals(b)) {
				return;  // same key, keep the user's spelling
			}
			a_ini.Set("Hotkeys", a_key, a_value);
		}
	}
}
