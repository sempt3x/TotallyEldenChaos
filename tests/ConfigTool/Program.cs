using System.IO;
using ChaosConfig.Core;
using ChaosConfig.Model;

static void Check(bool ok, string message)
{
	if (!ok) {
		throw new InvalidOperationException(message);
	}
}

var path = Path.GetTempFileName();
try {
	File.WriteAllText(path, "[Effects]\nFirst = 2 ; keep\nOther = 1\n[UI]\nFirst = 99\n[effects]\nOTHER = 4\n");
	var ini = IniFile.Load(path);
	Check(ini.Get("Effects", "first") == "2", "Lost the first section");
	Check(ini.Get("Effects", "other") == "4", "Last key must win");
	Check(ini.Entries("effects").Select(e => e.Value).SequenceEqual(new[] { "2", "4" }), "Wrong merged entries");
	ini.Set("Effects", "First", "3");
	ini.Remove("effects", "other");
	ini.Set("effects", "New", "5");
	ini.Save(path);
	Check(File.ReadAllText(path) == "[Effects]\nFirst = 3 ; keep\n[UI]\nFirst = 99\n[effects]\nNew = 5\n",
		"Unexpected changes to comments, spacing or adjacent sections");
	const string original = "[General]\niBackupsToKeep = 10\n[Twitch]\nsChannel = channel ; keep this\n" +
		"[Effects]\nrunes.gift = 2000\nfuture.effect = 7\n[Durations]\nfuture.effect = 123\nplayer.god_mode = 45\n" +
		"[Cooldowns]\nfuture.effect = 111\n[UI]\nbShowTimerBar = true\n";
	File.WriteAllText(path, original);
	var config = new ConfigModel();
	ini = IniFile.Load(path);
	config.Load(ini);
	config.Save(ini);
	ini.Save(path);
	Check(File.ReadAllText(path) == original, "Saving unchanged settings rewrote the INI");
	Check(!config.StreamerMode && config.HotkeyStreamerMode == "Strg+F10", "Wrong streamer defaults for old INIs");
	Check(config.AllEffects.Single(e => e.Info.Id == "runes.gift").Weight == 2000, "Large weight truncated");

	config.Channel = "";
	config.ShowTimerBar = false;
	config.StreamerMode = true;
	config.SetHotkey("StreamerMode", "Shift+F6");
	File.WriteAllText(path, original.Replace("Keep = 10", "Keep = 50").Replace("gift = 2000", "gift = 2100"));
	ini = IniFile.Load(path);
	config.Save(ini);
	ini.Save(path);
	ini = IniFile.Load(path);
	config.Load(ini);
	Check(config.BackupsToKeep == 50 && ini.Get("Effects", "runes.gift") == "2100", "External edit overwritten");
	Check(!config.ShowTimerBar && config.Channel == "" && config.Validate() == null, "Cleared channel invalid");
	Check(config.StreamerMode && config.GetHotkey("StreamerMode") == "Shift+F6", "Streamer settings lost");
	Check(ini.Get("UI", "bStreamerMode") == "true" && ini.Get("Hotkeys", "sStreamerMode") == "Shift+F6", "Wrong streamer keys");
	Check(ini.Get("Durations", "future.effect") == "123" && ini.Get("Cooldowns", "future.effect") == "111",
		"Unknown effect settings lost");
	config.Channel = "again";
	config.AllEffects.Single(e => e.Info.Id == "player.god_mode").Duration = config.TimedDuration;
	config.Save(ini);
	ini.Save(path);
	Check(ini.Get("Durations", "player.god_mode") == null, "Reset kept obsolete duration");
	Check(File.ReadAllText(path).Contains("sChannel = again ; keep this"), "Comment lost or spacing changed");
	Console.WriteLine("INI and configuration model tests passed");
} finally {
	File.Delete(path);
}
