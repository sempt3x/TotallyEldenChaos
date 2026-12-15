using System;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace ChaosConfig.Core
{
	public static class Paths
	{
		public const string IniName = "TotallyEldenChaos.ini";
		const string kModFolder = "TotallyEldenChaos";

		static string RememberFile =>
			Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), kModFolder, "Konfig-Pfad.txt");

		/// <summary>
		/// The INI next to the tool: the .exe sits in the mod folder (ModEngine2\TotallyEldenChaos\) next to the DLL and the INI.
		/// Also works when the .exe is one folder up (in the ModEngine 2 folder), or with a path as the first argument.
		/// </summary>
		public static string FindIni(string[] a_args)
		{
			var fromArgs = a_args.FirstOrDefault(a => a.EndsWith(".ini", StringComparison.OrdinalIgnoreCase) && File.Exists(a));
			if (fromArgs != null) {
				return Path.GetFullPath(fromArgs);
			}

			var exeDir = AppContext.BaseDirectory;  // folder of the .exe, also when published as a single file
			var candidates = new[] {
				Path.Combine(exeDir, IniName),
				Path.Combine(exeDir, kModFolder, IniName),
			};
			var found = candidates.FirstOrDefault(File.Exists);
			if (found != null) {
				return Path.GetFullPath(found);
			}

			try {
				var remembered = File.Exists(RememberFile) ? File.ReadAllText(RememberFile).Trim() : "";
				return File.Exists(remembered) ? remembered : null;
			} catch (Exception) {
				return null;
			}
		}

		public static void RememberIni(string a_path)
		{
			try {
				Directory.CreateDirectory(Path.GetDirectoryName(RememberFile));
				File.WriteAllText(RememberFile, a_path);
			} catch (Exception) {
			}
		}

		/// <summary>Where the DLL keeps the Twitch login (src/Paths.cpp TwitchLoginFile): %LOCALAPPDATA%\TotallyEldenChaos\TwitchLogin.dat.</summary>
		public static string LoginFile() =>
			Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), kModFolder, "TwitchLogin.dat");

		/// <summary>The save backups the DLL makes at every game start: %APPDATA%\EldenRing\&lt;Steam ID&gt;\TotallyEldenChaos-Backups.</summary>
		public static string SaveFolder() =>
			Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "EldenRing");

		public static bool IsGameRunning()
		{
			var processes = Process.GetProcessesByName("eldenring");
			foreach (var process in processes) {
				process.Dispose();
			}
			return processes.Length > 0;
		}
	}
}
