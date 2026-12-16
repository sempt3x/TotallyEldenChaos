using ChaosConfig.Core;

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
	Console.WriteLine("INI tests passed");
} finally {
	File.Delete(path);
}
