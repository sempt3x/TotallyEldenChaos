using System.Collections.Generic;

namespace ChaosConfig.Model
{
	/// <summary>Like Length in src/Effects/Effect.h: Normal and Short follow the two settings on the General page.</summary>
	public enum EffectLength { Fixed, Short, Normal }

	public sealed class EffectInfo
	{
		public string Id;
		public string Name;           // German
		public string NameEn;         // English
		public string Description;
		public string DescriptionEn;
		public string Group;          // PLAYER, MOVEMENT, STAMINA, RUNES, ITEMS, CAMERA, ENEMIES, STATS, WORLD, MISC, MORE
		public EffectLength Length;
		public double Seconds;        // EffectLength.Fixed only, 0 = instant
		public double Cooldown;       // seconds before it can run again
		public int DefaultWeight;
		public bool EnabledByDefault;

		public bool Timed => Length != EffectLength.Fixed || Seconds > 0;
		public int StartWeight => EnabledByDefault ? DefaultWeight : 0;
	}

	/// <summary>
	/// All effects of the DLL (src/Effects/*.cpp), generated from the C++ sources. Keep in sync when effects
	/// are added: unknown INI keys still show up, under "More".
	/// </summary>
	public static class EffectCatalog
	{
		/// <summary>Order of the groups on the effects page.</summary>
		public static readonly string[] GroupOrder = { "PLAYER", "MOVEMENT", "STAMINA", "RUNES", "ITEMS", "CAMERA", "ENEMIES", "STATS", "WORLD", "MISC", "MORE" };

		public static readonly IReadOnlyList<EffectInfo> All = new List<EffectInfo> {
			E("player.instant_death", "Sofortiger Tod", "Instant Death", "Sofortiger Tod. Der Chat hat entschieden.", "Instant death. Chat has spoken.", "PLAYER", EffectLength.Fixed, 0, 300, 10, true),
			E("player.one_hp", "Nur noch 1 HP", "Down to 1 HP", "HP sofort auf 1 – jetzt bloß nicht getroffen werden.", "HP drops to 1 – better not get hit now.", "PLAYER", EffectLength.Fixed, 0, 120, 10, true),
			E("player.full_heal", "Volle Heilung", "Full Heal", "HP sofort komplett aufgefüllt – der Chat ist gnädig.", "HP fully restored – chat is merciful.", "PLAYER", EffectLength.Fixed, 0, 60, 10, true),
			E("player.half_hp", "Halbe HP", "Half Health", "Die Hälfte der HP ist sofort weg.", "You instantly lose half your HP.", "PLAYER", EffectLength.Fixed, 0, 60, 10, true),
			E("player.hp_roulette", "HP-Roulette", "HP Roulette", "Zufällige HP zwischen 1 und Maximum.", "Random HP between 1 and max.", "PLAYER", EffectLength.Fixed, 0, 60, 10, true),
			E("player.life_swap", "Lebenstausch", "Life Swap", "HP- und FP-Anteil tauschen die Plätze.", "HP and FP ratios swap places.", "PLAYER", EffectLength.Fixed, 0, 60, 10, true),
			E("player.russian_roulette", "Russisches Roulette", "Russian Roulette", "1 zu 6: Tod – sonst volle Heilung.", "1 in 6 chance to die, otherwise a full heal.", "PLAYER", EffectLength.Fixed, 0, 60, 10, true),
			E("player.god_mode", "Gottmodus", "God Mode", "Unverwundbar – kein Schaden, kein Tod.", "Invulnerable – no damage, no death.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.pacifist", "Pazifist", "Pacifist", "Angriffe gehen ins Leere – nur ausweichen hilft.", "Your attacks do nothing – only dodging helps.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.no_fp", "Keine FP", "No FP", "FP bleiben auf 0 – keine Zauber, keine Kriegsasche.", "FP stays at 0 – no spells, no Ashes of War.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.one_hit_death", "Ein Treffer und tot", "One Hit and You're Dead", "HP bleiben auf 1 – jeder Treffer tötet.", "HP stays at 1 – a single hit kills you.", "PLAYER", EffectLength.Short, 0, 120, 10, true),
			E("player.regeneration", "Regeneration", "Regeneration", "Jede Sekunde kommen 2 % HP zurück.", "You regain 2% HP every second.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.second_chance", "Zweite Chance", "Second Chance", "Solange der Effekt läuft, stehst du einmal mit 50 % HP wieder auf.", "While this is active you get back up once with 50% HP.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.fp_drain", "FP-Abfluss", "FP Drain", "Deine FP laufen langsam aus.", "Your FP keeps draining.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.infinite_fp", "Unendlich FP", "Infinite FP", "FP bleiben voll – zaubern ohne Ende.", "FP stays full – cast all you want.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.double_pain", "Doppelter Schmerz", "Double Pain", "Jeder Treffer zählt doppelt.", "Every hit counts twice.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.shield_wall", "Schildwall", "Shield Wall", "Du nimmst nur halben Schaden.", "You take half damage.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.lucky_shield", "Glücksschild", "Lucky Shield", "25 % Chance, dass ein Treffer nicht zählt.", "25% chance a hit doesn't count.", "PLAYER", EffectLength.Normal, 0, 60, 10, true),
			E("player.cursed_healing", "Verfluchte Heilung", "Cursed Healing", "Jede Heilung tut weh statt zu helfen.", "Every heal hurts you instead.", "PLAYER", EffectLength.Short, 0, 60, 10, true),
			E("player.keep_moving", "Bleib in Bewegung!", "Keep Moving!", "Wer stehen bleibt, verliert HP.", "You lose HP when standing still.", "PLAYER", EffectLength.Short, 0, 60, 10, true),
			E("player.dont_move", "Nicht bewegen!", "Don't Move!", "Jeder Schritt kostet HP.", "Every step costs HP.", "PLAYER", EffectLength.Fixed, 10, 60, 10, true),
			E("movement.teleport_up", "Ab in die Luft (15 m)", "Up, Up and Away (15 m)", "Der Spieler wird senkrecht nach oben versetzt – und fällt.", "The player is moved straight up – and falls.", "MOVEMENT", EffectLength.Fixed, 0, 60, 10, true),
			E("movement.random_warp", "Zufälliger Teleport", "Random Teleport", "Warp zu einem zufälligen Ort der Gnade – irgendwo in der Zwischenwelt.", "Warp to a random Site of Grace – somewhere in the Lands Between.", "MOVEMENT", EffectLength.Fixed, 0, 180, 10, true),
			E("movement.boss_warp", "Boss-Teleport", "Boss Teleport", "Warp direkt zu einem zufälligen Boss aus der Liste in teleports.json.", "Warp straight to a random boss from the list in teleports.json.", "MOVEMENT", EffectLength.Fixed, 0, 180, 10, true),
			E("movement.anywhere", "Irgendwo im Nirgendwo", "Middle of Nowhere", "Du fällst an einem völlig zufälligen Ort vom Himmel – vielleicht auch ins Wasser.", "You drop from the sky at a completely random place – maybe into the water.", "MOVEMENT", EffectLength.Fixed, 30, 180, 10, true),
			E("movement.freeze", "Eingefroren", "Frozen", "Die Figur erstarrt komplett – keine Bewegung, keine Animation. Gegner machen weiter.", "The character freezes completely – no movement, no animation. Enemies keep going.", "MOVEMENT", EffectLength.Fixed, 8, 90, 10, true),
			E("movement.controls_off", "Controller weg", "Controller Unplugged", "Alle Eingaben werden ignoriert – Hände weg vom Controller!", "All input is ignored – hands off the controller!", "MOVEMENT", EffectLength.Fixed, 6, 90, 10, true),
			E("movement.rewind", "Zurückspulen", "Rewind", "Nach 10 s stehst du wieder dort, wo du jetzt bist.", "In 10 s you're put back where you are now.", "MOVEMENT", EffectLength.Fixed, 10, 60, 10, true),
			E("movement.lag_king", "Lag-König", "Lag King", "Gummiband-Effekt wie bei schlechtem Internet.", "Rubber-bands you back like bad internet.", "MOVEMENT", EffectLength.Short, 0, 60, 10, true),
			E("movement.teleport_fever", "Teleport-Fieber", "Teleport Fever", "Du wirst dreimal durch die Gegend geworfen.", "Throws you around three times.", "MOVEMENT", EffectLength.Fixed, 9, 60, 10, true),
			E("movement.rooted", "Wurzeln geschlagen", "Rooted", "Die Füße kleben am Boden – angreifen geht, laufen nicht.", "Your feet are glued to the ground – you can attack, but not walk.", "MOVEMENT", EffectLength.Fixed, 10, 60, 10, true),
			E("stamina.none", "Keine Ausdauer", "No Stamina", "Ausdauer bleibt auf 0 – kein Rollen, kein Sprinten.", "Stamina stays at 0 – no rolling, no sprinting.", "STAMINA", EffectLength.Short, 0, 60, 10, true),
			E("stamina.infinite", "Unendlich Ausdauer", "Infinite Stamina", "Ausdauer bleibt voll – rollen ohne Ende.", "Stamina stays full – roll forever.", "STAMINA", EffectLength.Normal, 0, 60, 10, true),
			E("stamina.heavy_legs", "Schwere Beine", "Heavy Legs", "Rollen, Springen und Sprinten kosten doppelt Ausdauer.", "Rolling, jumping and sprinting cost double stamina.", "STAMINA", EffectLength.Normal, 0, 60, 10, true),
			E("items.empty_flasks", "Leere Tränke", "Empty Flasks", "Alle Fläschchen sind leer – auch Rasten hilft nicht. Danach ist alles wieder da.", "All flasks are empty – even resting won't help. Everything comes back afterwards.", "ITEMS", EffectLength.Fixed, 45, 120, 10, true),
			E("items.random_reward", "Zufallsbelohnung", "Random Reward", "Du bekommst eine zufällige Geisterasche.", "You get a random Spirit Ash.", "ITEMS", EffectLength.Fixed, 0, 180, 10, true),
			E("items.infinite_items", "Unendliche Gegenstände", "Infinite Items", "Tränke, Töpfe und Pfeile werden nicht verbraucht.", "Flasks, pots and arrows are not used up.", "ITEMS", EffectLength.Normal, 0, 60, 10, true),
			E("items.no_mimic", "Kein Mimic", "No Mimic", "Die Mimic-Träne ist ausgegraut – diesmal ohne Doppelgänger.", "The Mimic Tear is greyed out – no doppelganger this time.", "ITEMS", EffectLength.Fixed, 120, 60, 10, true),
			E("camera.first_person", "Ego-Perspektive", "First Person", "Kamera direkt im Kopf – Elden Ring als Ego-Shooter.", "Camera right inside your head – Elden Ring as a first-person game.", "CAMERA", EffectLength.Normal, 0, 60, 10, true),
			E("camera.fish_eye", "Fischauge", "Fish Eye", "Riesiges Sichtfeld – alles verzerrt.", "Huge field of view – everything is distorted.", "CAMERA", EffectLength.Normal, 0, 60, 10, true),
			E("camera.far", "Vogelperspektive", "Bird's Eye View", "Die Kamera fährt weit nach hinten.", "The camera pulls far back.", "CAMERA", EffectLength.Normal, 0, 60, 10, true),
			E("runes.escrow", "Runen auf Treuhand", "Runes in Escrow", "Deine Runen verschwinden für 60 s – stirbst du, sind sie weg.", "Your runes vanish for 60 s – lost if you die.", "RUNES", EffectLength.Fixed, 60, 180, 10, true),
			E("runes.tax", "Runensteuer", "Rune Tax", "Jeder Treffer kostet 10 % deiner Runen.", "Every hit you take costs 10% of your runes.", "RUNES", EffectLength.Normal, 0, 60, 10, true),
			E("runes.wheel_of_fortune", "Glücksrad", "Wheel of Fortune", "Runen ×2/×3/×5, +1000/5000/20000, 0 Runen, +1 Level – oder Tod.", "Runes x2/x3/x5, +1000/5000/20000, 0 runes, +1 level – or death.", "RUNES", EffectLength.Fixed, 0, 180, 10, true),
			E("runes.halve", "Runen halbiert", "Runes Halved", "Die Hälfte der gehaltenen Runen ist weg.", "Half of your held runes are gone.", "RUNES", EffectLength.Fixed, 0, 180, 10, true),
			E("runes.gift", "Runen-Geschenk (+10.000)", "Rune Gift (+10,000)", "Der Chat spendiert Runen.", "Chat donates some runes.", "RUNES", EffectLength.Fixed, 0, 180, 10, true),
			E("runes.gone", "Runen weg", "Runes Gone", "Alle gehaltenen Runen sind weg.", "You lose all your held runes.", "RUNES", EffectLength.Fixed, 0, 300, 10, true),
			E("runes.double", "Doppelte Runen", "Double Runes", "Deine Runen werden verdoppelt.", "Your runes are doubled.", "RUNES", EffectLength.Fixed, 0, 180, 10, true),
			E("runes.lottery", "Runen-Lotterie", "Rune Lottery", "50/50: Runen verdoppelt – oder halbiert.", "50/50: runes doubled – or halved.", "RUNES", EffectLength.Fixed, 0, 180, 10, true),
			E("runes.leak", "Runen-Leck", "Rune Leak", "Jede Sekunde gehen 2 % der Runen verloren.", "Lose 2% of your runes every second.", "RUNES", EffectLength.Fixed, 15, 120, 10, true),
			E("runes.spring", "Runenquelle", "Rune Spring", "Jede Sekunde kommt 1 % Runen dazu.", "+1% runes every second.", "RUNES", EffectLength.Fixed, 15, 120, 10, true),
			E("stats.level_up", "Stufenaufstieg (DAUERHAFT)", "Level Up (PERMANENT)", "DAUERHAFT! Du steigst eine Stufe auf – zufälliges Attribut +1.", "PERMANENT! You gain a level – random stat +1.", "STATS", EffectLength.Fixed, 0, 600, 10, true),
			E("stats.maxed", "Attribut maximal (DAUERHAFT)", "Maxed Stat (PERMANENT)", "DAUERHAFT! Ein zufälliges Attribut steigt auf 99.", "PERMANENT! A random stat becomes 99.", "STATS", EffectLength.Fixed, 0, 600, 10, false),
			E("stats.withered", "Attribut verkümmert (DAUERHAFT)", "Withered Stat (PERMANENT)", "DAUERHAFT! Ein zufälliges Attribut fällt auf 5.", "PERMANENT! A random stat drops to 5.", "STATS", EffectLength.Fixed, 0, 600, 10, false),
			E("stats.back_to_level_one", "Zurück auf Stufe 1 (DAUERHAFT)", "Back to Level 1 (PERMANENT)", "DAUERHAFT! Alle Attribute auf 10, Stufe 1.", "PERMANENT! All stats 10, level 1.", "STATS", EffectLength.Fixed, 0, 1800, 10, false),
			E("enemies.one_punch", "One Punch Man", "One Punch Man", "Alles stirbt mit einem Treffer.", "Everything dies in one hit.", "ENEMIES", EffectLength.Short, 0, 90, 10, true),
			E("enemies.immortal", "Unsterblich – alle", "Immortal Enemies", "Niemand kann sterben – die Gegner nicht und du auch nicht.", "Nobody can die – not the enemies, and not you.", "ENEMIES", EffectLength.Short, 0, 90, 10, true),
			E("enemies.ceasefire", "Waffenstillstand", "Ceasefire", "Niemand greift an – auch du nicht.", "Nobody attacks – not even you.", "ENEMIES", EffectLength.Short, 0, 90, 10, true),
			E("enemies.time_stop", "Zeitstopp", "Time Stop", "Die KI aller Gegner steht still – sie tun nichts mehr.", "All enemy AI stops – they just stand there.", "ENEMIES", EffectLength.Fixed, 8, 90, 10, true),
			E("enemies.stealth", "Tarnkappe", "Ghost Mode", "Gegner sehen und hören dich nicht.", "Enemies can't see or hear you.", "ENEMIES", EffectLength.Normal, 0, 90, 10, true),
			E("misc.speedrunner", "Speedrunner", "Speedrunner", "Any%-Modus: alles 1,6-mal so schnell und Ausdauer ohne Ende.", "Any% mode: everything 1.6× faster and endless stamina.", "MISC", EffectLength.Normal, 0, 60, 10, true),
			E("misc.random_animation", "Zufällige Animation", "Random Animation", "Alle paar Sekunden macht die Figur etwas Zufälliges – stolpern, fliegen, Gesten …", "Every few seconds the character does something random – stumbling, flying, gestures …", "MISC", EffectLength.Short, 0, 90, 10, true),
			E("misc.random_blessing", "Segen oder Fluch", "Random Blessing / Curse", "Zufällig etwas Gutes – oder etwas Schlechtes.", "A random good or bad effect.", "MISC", EffectLength.Fixed, 0, 60, 10, true),
			E("misc.nothing", "Nichts", "Nothing", "Es passiert … nichts.", "Nothing happens.", "MISC", EffectLength.Fixed, 0, 30, 10, true),
			E("world.time_midnight", "Plötzlich Mitternacht", "Sudden Midnight", "Die Uhr springt auf 0:00 – Nachtgegner inklusive.", "The clock jumps to 0:00 – night enemies included.", "WORLD", EffectLength.Fixed, 0, 120, 10, true),
			E("world.time_noon", "Plötzlich Mittag", "Sudden Noon", "Die Uhr springt auf 12:00 – Sonne satt.", "The clock jumps to 12:00 – full sunshine.", "WORLD", EffectLength.Fixed, 0, 120, 10, true),
			E("world.time_random", "Zeitsprung", "Time Warp", "Die Uhr springt auf eine zufällige Tageszeit.", "The clock jumps to a random time of day.", "WORLD", EffectLength.Fixed, 0, 120, 10, true),
			E("misc.slow_motion", "Zeitlupe", "Slow Motion", "Der Spieler bewegt sich nur mit halber Geschwindigkeit.", "The player moves at half speed.", "MISC", EffectLength.Normal, 0, 60, 10, true),
			E("misc.turbo", "Turbo", "Turbo", "Alles, was der Spieler tut, läuft 1,8-mal so schnell.", "Everything the player does runs 1.8× faster.", "MISC", EffectLength.Normal, 0, 60, 10, true),
			E("misc.wavy_time", "Wellenzeit", "Wavy Time", "Langsam, dann schnell, dann wieder langsam.", "Slow, then fast, then slow again.", "MISC", EffectLength.Normal, 0, 60, 10, true),
			E("misc.battle_fever", "Kampfrausch", "Battle Fever", "Je weniger HP, desto schneller bist du.", "The lower your HP, the faster you are.", "MISC", EffectLength.Normal, 0, 60, 10, true),
		};

		static EffectInfo E(string a_id, string a_name, string a_nameEn, string a_description, string a_descriptionEn, string a_group,
			EffectLength a_length, double a_seconds, double a_cooldown, int a_weight, bool a_enabled) =>
			new EffectInfo {
				Id = a_id, Name = a_name, NameEn = a_nameEn, Description = a_description, DescriptionEn = a_descriptionEn, Group = a_group,
				Length = a_length, Seconds = a_seconds, Cooldown = a_cooldown, DefaultWeight = a_weight, EnabledByDefault = a_enabled,
			};
	}
}
