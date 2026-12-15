#include "Effects/Common.h"

#include "Game/Catalogs.h"
#include "Game/GameFunctions.h"
#include "Game/Patches.h"
#include "Game/Teleports.h"

namespace Chaos
{
	namespace
	{
		using namespace Effects;

		class EmptyFlasks final : public Effect
		{
		public:
			EmptyFlasks() :
				Effect({ .id = "items.empty_flasks",
					.name = "Leere Tränke",
					.nameEn = "Empty Flasks",
					.description = "Alle Fläschchen sind leer – auch Rasten hilft nicht. Danach ist alles wieder da.",
					.descriptionEn = "All flasks are empty – even resting won't help. Everything comes back afterwards.",
					.category = Category::kItems,
					.seconds = 45.0f,
					.cooldown = 120.0f,
					.patterns = { "GameDataMan" } })
			{}

			// Flask of Crimson / Cerulean Tears (and the +1..+12 versions): odd IDs are the filled ones
			static bool IsFullFlask(std::uint32_t a_id)
			{
				constexpr std::uint32_t kGoods = 0x4000'0000;
				if ((a_id & 0xF000'0000) != kGoods) {
					return false;
				}
				const auto id = a_id - kGoods;
				return ((id >= 1001 && id <= 1025) || (id >= 1051 && id <= 1075)) && id % 2 == 1;
			}

			void Start() override
			{
				_saved.clear();
				_nextCheck = 0;
				Tick(0.0f);
				Log(std::format("{} flask entries emptied", _saved.size()));
			}

			void Tick(float) override
			{
				if (NowMs() < _nextCheck) {
					return;
				}
				_nextCheck = NowMs() + 250;
				const auto items = Game::Inventory();
				if (items.empty()) {
					Warn("inventory not readable");
					return;
				}
				for (const auto& item : items) {
					if (IsFullFlask(item.id) && item.quantity > 0) {
						_saved.try_emplace(item.index, item);
						Game::SetItemQuantity(item, 0);
					}
				}
			}

			void Stop() override
			{
				const auto items = Game::Inventory();
				for (const auto& [index, saved] : _saved) {
					const auto current = std::ranges::find_if(items, [&](const Game::InventoryItem& i) { return i.index == saved.index && i.id == saved.id; });
					if (current != items.end() && current->quantity == 0) {
						Game::SetItemQuantity(*current, saved.quantity);
					}
				}
				_saved.clear();
			}

		private:
			std::map<int, Game::InventoryItem> _saved;
			std::int64_t                       _nextCheck{ 0 };
		};

		class RandomReward final : public Effect
		{
		public:
			RandomReward() :
				Effect({ .id = "items.random_reward",
					.name = "Zufallsbelohnung",
					.nameEn = "Random Reward",
					.description = "Du bekommst eine zufällige Geisterasche.",
					.descriptionEn = "You get a random Spirit Ash.",
					.category = Category::kItems,
					.cooldown = 180.0f,
					.patterns = { "ItemGiveFunc", "MapItemMan" } })
			{}

			void Start() override
			{
				std::vector<Catalogs::Item> pool;
				for (const auto& item : Catalogs::SpiritAshes()) {
					if (!item.dlc || Teleports::IncludeDlc()) {
						pool.push_back(item);
					}
				}
				if (pool.empty()) {
					return;
				}
				const auto&           item = Rng::Pick(pool);
				const Game::ItemGrant grant{ item.id, 1 };
				if (Game::GiveItems({ &grant, 1 })) {
					Log(std::format("gave {}", item.name));
				} else {
					Warn(std::format("could not give {}", item.name));
				}
			}
		};

		class InfiniteItems final : public FlagEffect
		{
		public:
			InfiniteItems() :
				FlagEffect({ .id = "items.infinite_items",
							   .name = "Unendliche Gegenstände",
							   .nameEn = "Infinite Items",
							   .description = "Tränke, Töpfe und Pfeile werden nicht verbraucht.",
							   .descriptionEn = "Flasks, pots and arrows are not used up.",
							   .category = Category::kItems,
							   .length = Length::kNormal,
							   .pointers = { Ptr::kChrFlags3 } },
					Ptr::kChrFlags3, 0x01)  // NoGoodsConsume
			{}
		};

		// Changes a param table (offsets.json "paramPatches") while it runs.
		class ParamPatchEffect final : public Effect
		{
		public:
			ParamPatchEffect(EffectInfo a_info, std::string_view a_patch) :
				Effect(std::move(a_info)), _patch(a_patch)
			{}

			bool IsAvailable() const override { return Effect::IsAvailable() && Patches::ParamAvailable(_patch); }

			void Start() override
			{
				_appliedByMe = false;
				if (Patches::IsApplied(_patch)) {
					return;  // the permanent toggle has it on already
				}
				std::string error;
				if (Patches::Apply(_patch, error)) {
					_appliedByMe = true;
				} else {
					Warn(std::format("patch '{}' failed: {}", _patch, error));
				}
			}

			void Stop() override
			{
				if (_appliedByMe) {
					Patches::Revert(_patch);
				}
				_appliedByMe = false;
			}

		private:
			std::string_view _patch;
			bool             _appliedByMe{ false };
		};
	}

	void AddItemEffects(EffectList& a_list)
	{
		a_list.push_back(std::make_unique<EmptyFlasks>());
		a_list.push_back(std::make_unique<RandomReward>());
		a_list.push_back(std::make_unique<InfiniteItems>());
		a_list.push_back(std::make_unique<ParamPatchEffect>(
			EffectInfo{ .id = "items.no_mimic",
				.name = "Kein Mimic",
				.nameEn = "No Mimic",
				.description = "Die Mimic-Träne ist ausgegraut – diesmal ohne Doppelgänger.",
				.descriptionEn = "The Mimic Tear is greyed out – no doppelganger this time.",
				.category = Category::kItems,
				.seconds = 120.0f,
				.patterns = { "CSRegulationManager" } },
			"NoMimic"));

		// camera: only one camera patch at a time
		a_list.push_back(std::make_unique<ParamPatchEffect>(
			EffectInfo{ .id = "camera.first_person",
				.name = "Ego-Perspektive",
				.nameEn = "First Person",
				.description = "Kamera direkt im Kopf – Elden Ring als Ego-Shooter.",
				.descriptionEn = "Camera right inside your head – Elden Ring as a first-person game.",
				.category = Category::kCamera,
				.length = Length::kNormal,
				.groups = { "camera" },
				.patterns = { "CSRegulationManager" } },
			"FirstPerson"));
		a_list.push_back(std::make_unique<ParamPatchEffect>(
			EffectInfo{ .id = "camera.fish_eye",
				.name = "Fischauge",
				.nameEn = "Fish Eye",
				.description = "Riesiges Sichtfeld – alles verzerrt.",
				.descriptionEn = "Huge field of view – everything is distorted.",
				.category = Category::kCamera,
				.length = Length::kNormal,
				.groups = { "camera" },
				.patterns = { "CSRegulationManager" } },
			"FishEye"));
		a_list.push_back(std::make_unique<ParamPatchEffect>(
			EffectInfo{ .id = "camera.far",
				.name = "Vogelperspektive",
				.nameEn = "Bird's Eye View",
				.description = "Die Kamera fährt weit nach hinten.",
				.descriptionEn = "The camera pulls far back.",
				.category = Category::kCamera,
				.length = Length::kNormal,
				.groups = { "camera" },
				.patterns = { "CSRegulationManager" } },
			"FarCamera"));
	}
}
