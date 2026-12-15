#pragma once

namespace Chaos::SaveBackup
{
	// Copies every Elden Ring save (%APPDATA%\EldenRing\<SteamID>\ER0000.sl2, and ER0000.co2 of Seamless Co-op)
	// into <SteamID>\TotallyEldenChaos-Backups\<date time>\ before the game reads it. Keeps the newest a_keep
	// backups per account. Returns how many files were copied.
	int Run(int a_keep);
}
