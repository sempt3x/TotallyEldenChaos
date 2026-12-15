#include "Effects/Common.h"

namespace Chaos
{
	namespace
	{
		using namespace Effects;

		// Global character debug flags (one byte each): set to 1 while running, previous values restored afterwards.
		class DebugFlag final : public Effect
		{
		public:
			explicit DebugFlag(EffectInfo a_info) :
				Effect(std::move(a_info))
			{}

			void Start() override
			{
				_previous.clear();
				for (const auto pointer : Info().pointers) {
					_previous.push_back(Get<std::uint8_t>(pointer).value_or(0));
				}
				Tick(0.0f);
			}

			void Tick(float) override
			{
				for (const auto pointer : Info().pointers) {
					if (const auto value = Get<std::uint8_t>(pointer); value && *value == 0) {
						Set<std::uint8_t>(pointer, 1);
					}
				}
			}

			void Stop() override
			{
				const auto& pointers = Info().pointers;
				for (std::size_t i = 0; i < pointers.size() && i < _previous.size(); ++i) {
					Set<std::uint8_t>(pointers[i], _previous[i]);
				}
			}

		private:
			std::vector<std::uint8_t> _previous;
		};

		// --- attributes (permanent) ---------------------------------------------------------------

		class PermanentStat : public Effect
		{
		public:
			explicit PermanentStat(EffectInfo a_info) :
				Effect(std::move(a_info))
			{}

		protected:
			void Report(std::string_view a_change) { Log(std::format("{} (permanent)", a_change)); }
		};

		class LevelUp final : public PermanentStat
		{
		public:
			LevelUp() :
				PermanentStat({ .id = "stats.level_up",
					.name = "Stufenaufstieg (DAUERHAFT)",
					.nameEn = "Level Up (PERMANENT)",
					.description = "DAUERHAFT! Du steigst eine Stufe auf – zufälliges Attribut +1.",
					.descriptionEn = "PERMANENT! You gain a level – random stat +1.",
					.category = Category::kStats,
					.cooldown = 600.0f,
					.pointers = Stats::Pointers() })
			{}

			void Start() override
			{
				if (const auto stat = Stats::LevelUp()) {
					Report(std::format("{} +1", *stat));
				} else {
					Warn("attributes not readable");
				}
			}
		};

		class MaxedStat final : public PermanentStat
		{
		public:
			MaxedStat() :
				PermanentStat({ .id = "stats.maxed",
					.name = "Attribut maximal (DAUERHAFT)",
					.nameEn = "Maxed Stat (PERMANENT)",
					.description = "DAUERHAFT! Ein zufälliges Attribut steigt auf 99.",
					.descriptionEn = "PERMANENT! A random stat becomes 99.",
					.category = Category::kStats,
					.cooldown = 600.0f,
					.pointers = Stats::Pointers(),
					.enabledByDefault = false })
			{}

			void Start() override
			{
				const auto index = static_cast<std::size_t>(Rng::Int(0, static_cast<int>(Stats::kNames.size()) - 1));
				if (int old = 0; Stats::Change(index, 99, &old)) {
					Report(std::format("{} {} -> 99", Stats::kNames[index].second, old));
				}
			}
		};

		class WitheredStat final : public PermanentStat
		{
		public:
			WitheredStat() :
				PermanentStat({ .id = "stats.withered",
					.name = "Attribut verkümmert (DAUERHAFT)",
					.nameEn = "Withered Stat (PERMANENT)",
					.description = "DAUERHAFT! Ein zufälliges Attribut fällt auf 5.",
					.descriptionEn = "PERMANENT! A random stat drops to 5.",
					.category = Category::kStats,
					.cooldown = 600.0f,
					.pointers = Stats::Pointers(),
					.enabledByDefault = false })
			{}

			void Start() override
			{
				const auto index = static_cast<std::size_t>(Rng::Int(0, static_cast<int>(Stats::kNames.size()) - 1));
				if (int old = 0; Stats::Change(index, 5, &old)) {
					Report(std::format("{} {} -> 5", Stats::kNames[index].second, old));
				}
			}
		};

		class BackToLevelOne final : public PermanentStat
		{
		public:
			BackToLevelOne() :
				PermanentStat({ .id = "stats.back_to_level_one",
					.name = "Zurück auf Stufe 1 (DAUERHAFT)",
					.nameEn = "Back to Level 1 (PERMANENT)",
					.description = "DAUERHAFT! Alle Attribute auf 10, Stufe 1.",
					.descriptionEn = "PERMANENT! All stats 10, level 1.",
					.category = Category::kStats,
					.cooldown = 1800.0f,
					.pointers = Stats::Pointers(),
					.enabledByDefault = false })
			{}

			void Start() override
			{
				for (std::size_t i = 0; i < Stats::kNames.size(); ++i) {
					Stats::Change(i, 10);
				}
				Set<std::int32_t>(Ptr::kSoulLevel, 1);
				Report("all stats 10, level 1");
			}
		};
	}

	void AddEnemyEffects(EffectList& a_list)
	{
		a_list.push_back(std::make_unique<DebugFlag>(EffectInfo{ .id = "enemies.one_punch",
			.name = "One Punch Man",
			.nameEn = "One Punch Man",
			.description = "Alles stirbt mit einem Treffer.",
			.descriptionEn = "Everything dies in one hit.",
			.category = Category::kEnemies,
			.length = Length::kShort,
			.cooldown = 90.0f,
			.groups = { "death" },
			.pointers = { "DbgPlayerExterminate" } }));
		a_list.push_back(std::make_unique<DebugFlag>(EffectInfo{ .id = "enemies.immortal",
			.name = "Unsterblich – alle",
			.nameEn = "Immortal Enemies",
			.description = "Niemand kann sterben – die Gegner nicht und du auch nicht.",
			.descriptionEn = "Nobody can die – not the enemies, and not you.",
			.category = Category::kEnemies,
			.length = Length::kShort,
			.cooldown = 90.0f,
			.groups = { "death" },
			.pointers = { "DbgAllNoDead" } }));
		a_list.push_back(std::make_unique<DebugFlag>(EffectInfo{ .id = "enemies.ceasefire",
			.name = "Waffenstillstand",
			.nameEn = "Ceasefire",
			.description = "Niemand greift an – auch du nicht.",
			.descriptionEn = "Nobody attacks – not even you.",
			.category = Category::kEnemies,
			.length = Length::kShort,
			.cooldown = 90.0f,
			.pointers = { "DbgAllNoAttack" } }));
		a_list.push_back(std::make_unique<DebugFlag>(EffectInfo{ .id = "enemies.time_stop",
			.name = "Zeitstopp",
			.nameEn = "Time Stop",
			.description = "Die KI aller Gegner steht still – sie tun nichts mehr.",
			.descriptionEn = "All enemy AI stops – they just stand there.",
			.category = Category::kEnemies,
			.seconds = 8.0f,
			.cooldown = 90.0f,
			.pointers = { "DbgAllNoUpdateAi" } }));
		a_list.push_back(std::make_unique<DebugFlag>(EffectInfo{ .id = "enemies.stealth",
			.name = "Tarnkappe",
			.nameEn = "Ghost Mode",
			.description = "Gegner sehen und hören dich nicht.",
			.descriptionEn = "Enemies can't see or hear you.",
			.category = Category::kEnemies,
			.length = Length::kNormal,
			.cooldown = 90.0f,
			.pointers = { "DbgPlayerHide", "DbgPlayerSilence" } }));
	}

	void AddStatEffects(EffectList& a_list)
	{
		a_list.push_back(std::make_unique<LevelUp>());
		a_list.push_back(std::make_unique<MaxedStat>());
		a_list.push_back(std::make_unique<WitheredStat>());
		a_list.push_back(std::make_unique<BackToLevelOne>());
	}
}
