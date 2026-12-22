// Legende - SKSE Menu Framework page (ETHOS ui/menuframework.cpp taken over: overview, statistics, look, debug).
// Optional: does nothing when SKSEMenuFramework.dll is not installed.
#include "Plugin.h"

#include <atomic>
#include <filesystem>

#include "ui/SKSEMenuFramework.h"

namespace LGD::Ethos
{
	using namespace Legende;

	namespace
	{
		RE::TESGlobal* Glob(RE::FormID local)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESGlobal>(local, kEsp) : nullptr;
		}
		float GetG(RE::FormID id, float def)
		{
			auto g = Glob(id);
			return g ? g->value : def;
		}
		// globals are written on the game thread, then the look is applied again
		void SetG(RE::FormID id, float v, bool apply)
		{
			SKSE::GetTaskInterface()->AddTask([id, v, apply] {
				if (auto g = Glob(id)) g->value = v;
				if (apply) ApplyLook();
			});
		}

		const char* StageName(int v)
		{
			int a = std::abs(v);
			if (a < 100) return "Neutral";
			if (v > 0) {
				if (a < 250) return "Awakening - a grey sigil of light appears";
				if (a < 400) return "Virtuous - the sigil turns white";
				if (a < 480) return "Radiant - the sigil shines";
				return "Holy - a halo crowns you";
			}
			if (a < 250) return "Tainted - dark veins appear";
			if (a < 350) return "Corrupted - the veins turn red";
			if (a < 480) return "Depraved - the veins glow";
			return "Demon - you have grown horns";
		}

		int S(int id)
		{
			std::scoped_lock l(Lock());
			return Engine().Stat(EthosStat(id));
		}
		int C(const char* key)
		{
			std::scoped_lock l(Lock());
			return Engine().Stat(key);
		}

		struct Line { int id; const char* label; };
		constexpr Line kPeople[] = { { 2, "Bandits" }, { 3, "Forsworn" }, { 4, "Vampires" }, { 5, "Warlocks" }, { 6, "Necromancers" }, { 7, "Guards" }, { 8, "Civilians" } };
		constexpr Line kUndead[] = { { 9, "Draugr" }, { 10, "Skeletons" }, { 11, "Dragon priests" } };
		constexpr Line kCreatures[] = { { 12, "Falmer" }, { 13, "Chaurus" }, { 14, "Frostbite spiders" }, { 15, "Trolls" }, { 16, "Giants" }, { 17, "Sabre cats" },
			{ 18, "Ice wraiths" }, { 19, "Spriggans" }, { 20, "Hagravens" }, { 21, "Dremora" }, { 22, "Atronachs" }, { 23, "Dragons" }, { 24, "Werewolves" } };
		constexpr Line kAnimals[] = { { 25, "Animals in total" }, { 26, "Chickens and hares" }, { 27, "Dogs" }, { 28, "Foxes" }, { 29, "Deer" }, { 30, "Goats" }, { 31, "Cows" }, { 32, "Horses" } };

		template <std::size_t N>
		void Table(const char* id, const Line (&lines)[N])
		{
			if (!ImGuiMCP::BeginTable(id, 2)) return;
			for (auto& l : lines) {
				ImGuiMCP::TableNextColumn();
				ImGuiMCP::TextUnformatted(l.label);
				ImGuiMCP::TableNextColumn();
				ImGuiMCP::Text("%d", S(l.id));
			}
			ImGuiMCP::EndTable();
		}

		void __stdcall RenderOverview()
		{
			int v = 0;
			bool outcast = false;
			float fame = 0;
			{
				std::scoped_lock l(Lock());
				v = static_cast<int>(Engine().Moral());
				outcast = Engine().state.outcast;
				fame = Engine().Fame();
			}
			ImGuiMCP::Text("Morality: %+d", v);
			float frac = std::clamp((v + 500.0f) / 1000.0f, 0.0f, 1.0f);
			ImGuiMCP::ProgressBar(frac, ImGuiMCP::ImVec2{ 460.0f, 0.0f }, "");
			ImGuiMCP::TextDisabled("-500 evil                                                          good +500");
			ImGuiMCP::Text("Stage: %s", StageName(v));
			ImGuiMCP::Text("Fame: %.0f / 1000", fame);
			if (outcast) {
				ImGuiMCP::TextColored(ImGuiMCP::ImVec4{ 1.0f, 0.35f, 0.3f, 1.0f }, "Outcast: the holds are hostile, the riffraff takes you in.");
				ImGuiMCP::TextDisabled("Above -350 you are forgiven.");
			} else if (v <= -300) {
				ImGuiMCP::TextDisabled("At -400 you become an outcast.");
			}
			ImGuiMCP::Separator();
			ImGuiMCP::Text("Kills: %d", S(0));
			ImGuiMCP::Text("Thefts: %d (%d items stolen)", C("thefts"), C("items_stolen"));
			auto& g = GameStats();
			if (g.known)
				ImGuiMCP::TextDisabled("Game statistics: %d items stolen, %d horses stolen, %d pockets picked, %d murders", g.itemsStolen, g.horsesStolen, g.pocketsPicked, g.murders);
		}

		void __stdcall RenderStatistics()
		{
			if (GetG(kGStatistics, 1.0f) == 0.0f) ImGuiMCP::TextDisabled("Statistics are switched off in the settings.");
			ImGuiMCP::Text("Kills in total: %d", S(0));
			ImGuiMCP::Text("Thefts: %d", S(1));
			if (ImGuiMCP::CollapsingHeader("People", ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen)) Table("lgd_h", kPeople);
			if (ImGuiMCP::CollapsingHeader("Undead", ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen)) Table("lgd_u", kUndead);
			if (ImGuiMCP::CollapsingHeader("Creatures")) Table("lgd_c", kCreatures);
			if (ImGuiMCP::CollapsingHeader("Animals")) Table("lgd_a", kAnimals);
		}

		void Toggle(const char* label, RE::FormID id, bool apply)
		{
			bool on = GetG(id, 1.0f) != 0.0f;
			if (ImGuiMCP::Checkbox(label, &on)) SetG(id, on ? 1.0f : 0.0f, apply);
		}

		void __stdcall RenderSettings()
		{
			Toggle("Show transformation, halo and horns", kGOverlay, true);
			Toggle("Outcast system and headwear", kGSystem, true);
			Toggle("Overlay on the face", 0x856, true);
			ImGuiMCP::SameLine();
			ImGuiMCP::TextDisabled("(off = body, hands, feet only)");
			Toggle("Gold reward for kills", kGRewards, false);
			Toggle("Keep statistics", kGStatistics, false);

			ImGuiMCP::SeparatorText("Look");
			Toggle("Glow", 0x857, true);
			static int glowPct = -1, opacityPct = -1;
			if (!ImGuiMCP::IsAnyItemActive()) {
				glowPct = static_cast<int>(GetG(0x858, 1.0f) * 100.0f + 0.5f);
				opacityPct = static_cast<int>(GetG(0x859, 1.0f) * 100.0f + 0.5f);
			}
			ImGuiMCP::SetNextItemWidth(220.0f);
			if (ImGuiMCP::SliderInt("Glow strength", &glowPct, 0, 200, "%d %%")) SetG(0x858, glowPct / 100.0f, false);
			if (ImGuiMCP::IsItemDeactivatedAfterEdit()) SetG(0x858, glowPct / 100.0f, true);
			ImGuiMCP::SetNextItemWidth(220.0f);
			if (ImGuiMCP::SliderInt("Overlay strength", &opacityPct, 10, 100, "%d %%")) SetG(0x859, opacityPct / 100.0f, false);
			if (ImGuiMCP::IsItemDeactivatedAfterEdit()) SetG(0x859, opacityPct / 100.0f, true);
			Toggle("Overlay on the body", 0x85A, true);
			Toggle("Overlay on the hands", 0x85B, true);
			Toggle("Overlay on the feet", 0x85C, true);
			Toggle("Halo and horns", 0x85D, true);

			ImGuiMCP::SeparatorText("Face, eyes and aura");
			struct Choice { const char* label; RE::FormID id; int def; int n; const char* items[12]; };
			static const Choice choices[] = {
				{ "Good face pattern", 0x85E, 11, 12, { "Light tendrils (like body)", "Light drawing", "Constellation", "Filigree", "Shimmer", "Rising light",
					"Light veins", "Diadem", "Wings", "Tears of light", "Rune band", "Light veins and diadem" } },
				{ "Head type", 0x864, 0, 3, { "Automatic", "Vanilla head", "COR head" } },
				{ "Good haze (from 480)", 0x860, 1, 3, { "Off", "White haze", "Soft haze" } },
				{ "Good swarm (from 400)", 0x861, 1, 4, { "Off", "Moths", "Moths with swirls", "Motes of light" } },
				{ "Evil haze (from 480)", 0x862, 1, 3, { "Off", "Red haze", "Dark haze" } },
				{ "Evil swarm (from 400)", 0x863, 1, 4, { "Off", "Flies", "Flies with swirls", "Bats" } },
				{ "Evil ground circle (from 300)", 0x86B, 1, 3, { "Off", "Red circle", "Red circle with smoke" } },
				{ "Good ground circle (from 300)", 0x86D, 1, 3, { "Off", "Circle of light", "Circle with rising light" } },
				{ "Good eye colour", 0x86C, 1, 2, { "White", "Blue" } },
				{ "Evil eye colour", 0x86E, 1, 2, { "Black", "Red" } },
			};
			for (auto& c : choices) {
				int idx = static_cast<int>(GetG(c.id, static_cast<float>(c.def)));
				if (idx < 0 || idx >= c.n) idx = 0;
				ImGuiMCP::SetNextItemWidth(220.0f);
				if (ImGuiMCP::Combo(c.label, &idx, c.items, c.n)) SetG(c.id, static_cast<float>(idx), true);
			}
			Toggle("Glowing eyes (from 380)", 0x85F, true);

			ImGuiMCP::SeparatorText("Colours");
			int v = 0;
			{
				std::scoped_lock l(Lock());
				v = static_cast<int>(Engine().Moral());
			}
			static const char* good[] = { "White", "Gold", "Blue", "Green" };
			static const char* evil[] = { "Red", "Purple", "Black", "Orange" };
			if (v >= 300) {
				int gi = static_cast<int>(GetG(kGGoodColor, 1.0f)) - 1;
				if (gi < 0 || gi > 3) gi = 0;
				ImGuiMCP::SetNextItemWidth(220.0f);
				if (ImGuiMCP::Combo("Final colour of good", &gi, good, 4)) SetG(kGGoodColor, static_cast<float>(gi + 1), true);
			} else if (v <= -300) {
				int ei = static_cast<int>(GetG(kGEvilColor, 5.0f)) - 5;
				if (ei < 0 || ei > 3) ei = 0;
				ImGuiMCP::SetNextItemWidth(220.0f);
				if (ImGuiMCP::Combo("Final colour of evil", &ei, evil, 4)) SetG(kGEvilColor, static_cast<float>(ei + 5), true);
			} else {
				ImGuiMCP::TextDisabled("From +300 or -300 you can choose your colour.");
			}

			ImGuiMCP::SeparatorText("Overlay-Texturen");
			ImGuiMCP::TextDisabled("Own textures per body part in Data/SKSE/Plugins/Legende/Overlays.ini (restart needed).");
			if (ImGuiMCP::BeginTable("lgd_tex", 3)) {
				ImGuiMCP::TableNextColumn(); ImGuiMCP::TextUnformatted("");
				ImGuiMCP::TableNextColumn(); ImGuiMCP::TextUnformatted("Good");
				ImGuiMCP::TableNextColumn(); ImGuiMCP::TextUnformatted("Evil");
				for (const char* r : { "Face", "Body", "Hands", "Feet" }) {
					ImGuiMCP::TableNextColumn(); ImGuiMCP::TextUnformatted(r);
					ImGuiMCP::TableNextColumn(); ImGuiMCP::TextUnformatted(OverlayTexture(r, true).c_str());
					ImGuiMCP::TableNextColumn(); ImGuiMCP::TextUnformatted(OverlayTexture(r, false).c_str());
				}
				ImGuiMCP::EndTable();
			}

			ImGuiMCP::SeparatorText("Statistics");
			static bool confirm = false;
			if (!confirm) {
				if (ImGuiMCP::Button("Reset statistics")) confirm = true;
			} else {
				ImGuiMCP::Text("Really reset all statistics?");
				if (ImGuiMCP::Button("Yes, reset")) {
					SKSE::GetTaskInterface()->AddTask([] { std::scoped_lock l(Lock()); Engine().ResetEthosStats(); });
					confirm = false;
				}
				ImGuiMCP::SameLine();
				if (ImGuiMCP::Button("Cancel")) confirm = false;
			}
		}

	}

	void RegisterMenu()
	{
		if (!SKSEMenuFramework::IsInstalled() || !GetMenuFrameworkFunction<FARPROC>("AddSectionItem")) {
			spdlog::info("SKSE Menu Framework not installed, no menu page");
			return;
		}
		SKSEMenuFramework::SetSection("Legende");
		UI::RegisterPages();
		SKSEMenuFramework::AddSectionItem("Morality/Overview", RenderOverview);
		SKSEMenuFramework::AddSectionItem("Morality/Statistics", RenderStatistics);
		SKSEMenuFramework::AddSectionItem("Morality/Settings", RenderSettings);
		// no debug page: setting the moral value by hand would fight Legende's own bookkeeping
		spdlog::info("SKSE Menu Framework page registered");
	}
}
