// Legende - SKSE Menu Framework pages besides the ETHOS part: Standing per hold, Titles, Chronicle, Modules.
// No MCM: every setting lives here (user decision 2026-12-16). Texts are English and ASCII (menu font; the game of the user is English, 2026-12-18).
#include "Plugin.h"

#include <SimpleIni.h>

#include "ui/SKSEMenuFramework.h"
#include "ui/ImGuiTr.h"

namespace LGD::UI
{
	using namespace Legende;

	// shared with the Prisma book (Prisma.cpp)
		const char* HoldLabel(Hold h)
		{
			static const char* n[] = { "Whiterun", "Falkreath", "The Reach", "Haafingar", "Hjaalmarch",
				"The Pale", "Winterhold", "Eastmarch", "The Rift", "Solstheim" };
			const auto i = static_cast<std::size_t>(h);
			return Tr(i < std::size(n) ? n[i] : "on the road");
		}

		const char* LevelLabel(Level l)
		{
			static const char* n[] = { "unknown", "new here", "neutral", "disliked", "liked", "hated", "admired", "feared", "revered" };
			return Tr(n[static_cast<int>(l)]);
		}

		std::string DeedLabel(const Core& c, const Deed& d)
		{
			if (auto q = c.data.Quest(d.key)) return q->name.empty() ? q->edid : q->name;
			static const std::pair<const char*, const char*> k[] = {
				{ "guard", "Killed a guard" }, { "civilian", "Killed a civilian" }, { "outlaw", "Defeated outlaws" }, { "draugr", "Destroyed draugr" },
				{ "vampire", "Destroyed a vampire" }, { "wolf_cat", "Hunted a predator" }, { "pet_livestock", "Killed a pet or livestock" },
				{ "undead", "Destroyed undead" }, { "monster", "Defeated a monster" }, { "spriggan", "Killed a spriggan" }, { "daedra", "Banished a daedra" },
				{ "beast_form", "Killed a werewolf" }, { "hagraven", "Killed a hagraven" }, { "giant", "Killed a giant" },
				{ "dragon_priest", "Defeated a dragon priest" }, { "dragon", "Slew a dragon" }, { "theft", "Caught stealing" },
				{ "stolen_goods", "Took stolen goods" }, { "pickpocket_caught", "Caught pickpocketing" }, { "assault", "Assault" },
				{ "trespass", "Trespassing" }, { "jail", "Served time in jail" }, { "bounty_paid", "Paid a bounty" },
				{ "prison_escape", "Escaped from jail" }, { "dungeon_cleared", "Cleared a dungeon" }, { "temple_donation", "Temple donation" }, { "missive_hunt", "Notice board: hunt" }, { "missive_errand", "Notice board: errand" }, { "missive_failed", "Notice board: job failed" },
				{ "beggar_gift", "Gave to a beggar" }, { "bard_song", "Paid a bard for a song" }, { "bought_reputation", "Bought reputation" },
				{ "shout_in_town", "Shouted in town" }, { "transformed_seen", "Seen transforming" }, { "vampire_feeding_seen", "Seen feeding" },
				{ "cannibalism_seen", "Seen eating the dead" }, { "necromancy_seen", "Seen raising the dead" }, { "marriage", "Wedding" }, { "affair_discovered", "Affair discovered" },
				{ "divorce_or_breakup", "Breakup" }, { "kill", "Killing" }, { "property_bought", "Bought property" }, { "property_upgraded", "Expanded property" }, { "outlaw_unmasked", "Unmasked as the masked outlaw" }, { "contract_fulfilled", "Contract fulfilled" }, { "charter_granted", "Imperial charter" }, { "spy_exposed", "Caught in disguise" }, { "property_sold", "Sold property" },
				{ "rent_gouging", "Charged extortionate rent" }, { "fair_rent", "Asked only a low rent" }, { "thalmor", "Killed Thalmor" }, { "affair_married", "Affair with a married person" }, { "infidelity", "Infidelity" },
				{ "partner_mistreated", "Mistreated a partner" }, { "heart_broken", "Broke someone's heart" }, { "devoted_partner", "Devoted partner" },
				{ "best_friend", "A best friend speaks for you" }, { "friend_praise", "Friends speak well of you" }, { "friendship_ended", "Ended a friendship" },
				{ "friend_betrayed", "Betrayed a friend" }, { "partner_neglected", "Neglected a partner" },
				{ "public_indecency", "Public indecency" }, { "sexual_assault", "Sexual assault" }, { "drunk_in_public", "Drunk in public" },
				{ "drink_given", "Bought a round" }, { "brothel_opened", "Opened a brothel" }, { "rumour_praise", "Paid for a good word" },
				{ "artifact_destroyed", "Destroyed an artifact in the Aetherium Forge" },
				{ "ag_registered", "Joined the Adventurers Guild" }, { "ag_rank_d", "Adventurers Guild: Rank D" }, { "ag_rank_c", "Adventurers Guild: Rank C" },
				{ "ag_rank_b", "Adventurers Guild: Rank B" }, { "ag_rank_a", "Adventurers Guild: Rank A" }, { "ag_rank_s", "Adventurers Guild: Rank S" },
				{ "ag_hold_stamp", "Earned a hold's crest on the Guild Card" }, { "ag_rival_passed", "Your party passed the Golden Hand" },
				{ "isekai_hero", "A stranger with a veteran's skill" }, { "isekai_ascended", "A power no mortal should have" },
				{ "isekai_rank_d", "The System: Rank D" }, { "isekai_rank_c", "The System: Rank C" }, { "isekai_rank_b", "The System: Rank B" },
				{ "isekai_rank_a", "The System: Rank A" }, { "isekai_rank_s", "The System: Rank S" } };
			for (auto& [id, label] : k)
				if (d.key == id) return Tr(label);
			return d.key;
		}

		std::string TitleName(const std::string& name)
		{
			const auto slash = name.find(" / ");
			if (slash == std::string::npos) return name;
			auto pc = RE::PlayerCharacter::GetSingleton();
			const bool female = pc && pc->GetActorBase() && pc->GetActorBase()->IsFemale();
			// "Lord / Lady of Utgard": the shared tail after the female word belongs to both
			std::string male = name.substr(0, slash), fem = name.substr(slash + 3), tail;
			if (auto sp = fem.find(' '); sp != std::string::npos && male.find(' ') == std::string::npos) { tail = fem.substr(sp); fem = fem.substr(0, sp); }
			return (female ? fem : male) + tail;
		}

	namespace
	{

		void __stdcall RenderStanding()
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const double now = Now();
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			ImGuiT::TextWrapped("What the people of each hold think of you, from -100 to +100.");
			ImGuiT::SeparatorText("Standing per hold (-100 .. +100)");
			if (ImGuiMCP::BeginTable("lgd_holds", 3)) {
				for (std::size_t i = 0; i < kHolds; ++i) {
					const Hold h = static_cast<Hold>(i);
					const float s = c.HoldStanding(h, now);
					ImGuiMCP::TableNextColumn();
					if (h == here) ImGuiT::TextColored(ImGuiMCP::ImVec4{ 1.0f, 0.85f, 0.4f, 1.0f }, "%s (here)", HoldLabel(h));
					else ImGuiT::TextUnformatted(HoldLabel(h));
					ImGuiMCP::TableNextColumn();
					ImGuiT::ProgressBar(std::clamp((s + 100.0f) / 200.0f, 0.0f, 1.0f), ImGuiMCP::ImVec2{ 220.0f, 0.0f }, "");
					ImGuiMCP::TableNextColumn();
					ImGuiT::Text("%+.0f%s", s, IsThaneOf(h) ? "  Thane" : "");
				}
				ImGuiMCP::EndTable();
			}
		}

		// one topic per page (2026-12-17): effects and rumours have their own pages
		void __stdcall RenderEffects()
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			if (!c.settings.gameEffects) { ImGuiT::TextDisabled("Gameplay effects are switched off (Modules)."); return; }
			ImGuiT::TextWrapped("What your reputation does here%s%s.", here == Hold::None ? "" : ": ", here == Hold::None ? "" : HoldLabel(here));
			const auto e = c.Effects(here, Now());
			ImGuiT::Text("Buying prices: %+.0f %%", (e.barterBuyMult - 1.0f) * 100.0f);
			ImGuiT::Text("Selling prices: %+.0f %%", (e.barterSellMult - 1.0f) * 100.0f);
			if (e.speechBonus || e.speechPenalty) ImGuiT::Text("Speech: %+.0f", e.speechBonus + e.speechPenalty);
			if (e.fleeChance > 0) ImGuiT::Text("People flee from you: %.0f %%", e.fleeChance * 100.0f);
			if (e.guardsHostile) ImGuiT::TextColored(ImGuiMCP::ImVec4{ 1.0f, 0.35f, 0.3f, 1.0f }, "The guards attack.");
		}

		void __stdcall RenderRumours()
		{
			std::scoped_lock l(Lock());
			const auto& v = Verdacht();
			ImGuiT::TextWrapped("What people whisper about your hidden nature (0 to 9).");
			if (v.vampire <= 0 && v.werewolf <= 0) { ImGuiT::TextDisabled("Nobody suspects you."); return; }
			if (v.vampire > 0) ImGuiT::Text("Vampire rumours: %d / 9", v.vampire);
			if (v.werewolf > 0) ImGuiT::Text("Werewolf rumours: %d / 9", v.werewolf);
		}

		void __stdcall RenderTitles()
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const double now = Now();
			if (!c.settings.titles) { ImGuiT::TextDisabled("The title module is switched off (Modules)."); return; }
			const auto unlocked = c.UnlockedTitles(now);
			const auto nicks = c.ActiveNicknames(now);
			auto has = [](const std::vector<std::string>& v, const std::string& id) { return std::find(v.begin(), v.end(), id) != v.end(); };
			ImGuiT::TextWrapped("You can wear one title; whoever has heard of you addresses you by it. Nicknames are given by the people. Titles for sale are on the page \"Buy titles\".");
			ImGuiT::SeparatorText("Your titles");
			bool any = false;
			for (auto& t : c.data.titles) {
				const bool own = has(unlocked, t.id) || c.state.ownedTitles.contains(t.id);
				if (!own || t.kind == "nickname") continue;
				any = true;
				const bool active = c.state.activeTitle == t.id;
				std::string label = (active ? "[worn] " : "") + TitleName(t.name) + "##t" + t.id;
				if (ImGuiT::Button(label.c_str())) {
					const std::string id = t.id;
					SKSE::GetTaskInterface()->AddTask([id] { std::scoped_lock ll(Lock()); Engine().SetActiveTitle(id, Now()); });
				}
				ImGuiMCP::SameLine();
				ImGuiT::TextDisabled("%s", t.kind == "bought" ? "bought" : "earned");
			}
			if (!any) ImGuiT::TextDisabled("None yet.");
			if (!c.state.activeTitle.empty() && ImGuiT::Button("Wear no title"))
				SKSE::GetTaskInterface()->AddTask([] { std::scoped_lock ll(Lock()); Engine().state.activeTitle.clear(); });

			ImGuiT::SeparatorText("Nicknames people give you");
			if (nicks.empty()) ImGuiT::TextDisabled("None - yet.");
			for (auto& id : nicks)
				for (auto& t : c.data.titles)
					if (t.id == id) ImGuiT::BulletText("%s", TitleName(t.name).c_str());

		}

		void __stdcall RenderBuyTitles()
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			ImGuiT::TextWrapped("The town crier sells you these titles.");
			if (ImGuiMCP::BeginTable("lgd_buy", 3)) {
				for (auto& t : c.data.titles) {
					if (t.kind != "bought" || c.state.ownedTitles.contains(t.id)) continue;
					ImGuiMCP::TableNextColumn(); ImGuiT::TextUnformatted(TitleName(t.name).c_str());
					ImGuiMCP::TableNextColumn(); ImGuiT::Text("%d gold", t.price);
					ImGuiMCP::TableNextColumn();
					if (c.Fame() < t.minFame) ImGuiT::TextDisabled("needs fame %d", t.minFame);
					else ImGuiT::TextDisabled("at the town crier");
				}
				ImGuiMCP::EndTable();
			}
		}

		void __stdcall RenderChronicle()
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const double now = Now();
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			ImGuiT::TextWrapped("What people tell about you - newest first. 'Known here' = share of people in this hold who have heard of it.");
			if (!ImGuiMCP::BeginTable("lgd_chron", 5)) return;
			ImGuiMCP::TableNextColumn(); ImGuiT::TextDisabled("Day");
			ImGuiMCP::TableNextColumn(); ImGuiT::TextDisabled("Deed");
			ImGuiMCP::TableNextColumn(); ImGuiT::TextDisabled("Moral");
			ImGuiMCP::TableNextColumn(); ImGuiT::TextDisabled("Where");
			ImGuiMCP::TableNextColumn(); ImGuiT::TextDisabled("Known here");
			int shown = 0;
			for (auto it = c.state.deeds.rbegin(); it != c.state.deeds.rend() && shown < 60; ++it) {
				const auto& d = *it;
				if (d.news.vis == Vis::Secret && !d.surfaced) continue;  // secrets stay secret, also here
				++shown;
				const float moral = d.moral + d.axes.MoralScore() * c.settings.axisToMoral;
				ImGuiMCP::TableNextColumn(); ImGuiT::Text("%.0f", d.day);
				ImGuiMCP::TableNextColumn(); ImGuiT::TextUnformatted(DeedLabel(c, d).c_str());
				ImGuiMCP::TableNextColumn();
				if (moral > 0.5f) ImGuiT::TextColored(ImGuiMCP::ImVec4{ 0.55f, 0.9f, 0.55f, 1.0f }, "%+.0f", moral);
				else if (moral < -0.5f) ImGuiT::TextColored(ImGuiMCP::ImVec4{ 1.0f, 0.45f, 0.4f, 1.0f }, "%+.0f", moral);
				else ImGuiT::TextDisabled("0");
				ImGuiMCP::TableNextColumn(); ImGuiT::TextUnformatted(d.news.origin == Hold::None ? "-" : HoldLabel(d.news.origin));
				ImGuiMCP::TableNextColumn();
				if (d.news.isNews() && here != Hold::None) ImGuiT::Text("%.0f %%", c.Coverage(d, here, now) * 100.0f);
				else ImGuiT::TextDisabled("-");
			}
			ImGuiMCP::EndTable();
			if (!shown) ImGuiT::TextDisabled("Nobody has heard of you yet.");
		}

		void ModuleBox(const char* label, const char* key, bool& value, const char* hint)
		{
			bool v = value;
			if (ImGuiT::Checkbox(label, &v)) {
				const std::string k = key;
				SKSE::GetTaskInterface()->AddTask([k, v, &value] {
					{ std::scoped_lock l(Lock()); value = v; }
					SaveModuleSetting(k, v);
				});
			}
			if (hint && *hint) { ImGuiMCP::SameLine(); ImGuiT::TextDisabled("%s", hint); }
		}

		void __stdcall RenderModules()
		{
			auto& s = Engine().settings;
			ImGuiT::TextWrapped("Everything can be switched off on its own. The choice is saved in Data/SKSE/Plugins/Legende/Legende.ini.");
			ImGuiT::SeparatorText("Values");
			ModuleBox("Morality from deeds", "Moral", s.moral, "(kills, theft, quests)");
			ModuleBox("Fame and news", "News", s.news, "(word of your deeds spreads)");
			ModuleBox("Standing per hold", "Standing", s.standing, "");
			ModuleBox("Titles and nicknames", "Titles", s.titles, "");
			ModuleBox("Vampire and werewolf rumours", "VampireWerewolf", s.vampireWerewolf, "(like Skyrim Reputation)");
			ImGuiT::SeparatorText("World");
			ModuleBox("Greetings (Skyrim Reputation voices)", "Greetings", s.greetings, "");
			ModuleBox("Reactions and gestures of people", "NPCBehavior", s.npcBehavior, "");
			ModuleBox("Attacks over dark rumours", "RumourAttacks", s.rumourAttacks, "(vampire, werewolf, murder ...)");
			ModuleBox("Remarks as you pass", "Remarks", s.remarks, "(what people say as you pass: a subtitle line, spoken aloud in 21 voice types)");
			ModuleBox("Raids on your property", "EstateRaids", s.estateRaids, "(guards protect it)");
			ModuleBox("Contracts by courier", "Contracts", s.contracts, "(Jarl, Companions, Thieves Guild)");
			ModuleBox("Gameplay effects (prices, fleeing, guards)", "GameEffects", s.gameEffects, "");
			ModuleBox("Factions and courier letters", "FactionsLetters", s.factionsLetters, "");
			ModuleBox("Relationships (Heartbound)", "Relationships", s.relationships, "");
			ModuleBox("Notifications (top left)", "Notifications", s.notifications, "");
			ModuleBox("Dragonborn and dragon talk", "DragonbornComments", s.dragonTalk, "(off for an Alternate Start character who is not the Dragonborn)");
			ImGuiT::SeparatorText("Judged by your race");
			{  // Skyrim Reputation's race scores, only the bad part scaled
				static constexpr std::pair<const char*, float> kLevels[] = { { "Normal", 1.0f }, { "Mild", 0.5f }, { "Off", 0.0f }, { "Harsh", 1.5f } };
				const float cur = s.racism;
				for (auto& [name, v] : kLevels) {
					if (ImGuiT::RadioButton(name, cur == v))
						SKSE::GetTaskInterface()->AddTask([v] { std::scoped_lock l(Lock()); Engine().settings.racism = v; SaveRacism(v); });
					ImGuiMCP::SameLine();
				}
				ImGuiT::TextDisabled("(Dunmer and Orcs seem daedric, Khajiit and Argonians criminal ...)");
			}
			ImGuiT::SeparatorText("Property (for city overhauls)");
			{
				bool on = Estates::PropertyOn();
				if (ImGuiT::Checkbox("Property for sale (signs)", &on))
					SKSE::GetTaskInterface()->AddTask([on] { std::scoped_lock l(Lock()); Estates::SetPropertyOn(on); });
				ImGuiMCP::SameLine();
				ImGuiT::TextDisabled("(off: no signs, nothing new to buy; owned property keeps earning)");
				if (Estates::PropertyOn())
					for (const auto& t : Estates::Towns()) {
						bool tv = Estates::TownEnabled(t);
						const std::string label = (t == "Countryside" ? std::string("Farms and mines outside the towns") : t) + "##prop";
						if (ImGuiT::Checkbox(label.c_str(), &tv))
							SKSE::GetTaskInterface()->AddTask([t, tv] { std::scoped_lock l(Lock()); Estates::SetTown(t, tv); });
					}
			}
			ImGuiT::SeparatorText("Morality");
			ModuleBox("Transformation", "Transformation", s.transformation, "(fine tuning under Morality)");
			ModuleBox("Outcasts", "Outcast", s.outcast, "(from -400)");
		}
	}

	namespace
	{
		// one switch per link to another mod; greyed out (and off by itself) when the mod is not installed
		void __stdcall RenderIntegrations()
		{
			ImGuiT::TextWrapped("Legende works with these mods when they are installed. Each link can be switched off on its own, "
			                      "also when the mod is installed. Links to mods that are not installed are off by themselves. "
			                      "The choice is saved in Data/SKSE/Plugins/Legende/Legende.ini.");
			const auto& all = Integr::All();
			bool any = false;
			for (int pass = 0; pass < 2; ++pass) {
				ImGuiT::SeparatorText(pass == 0 ? "Installed" : "Not installed");
				for (auto& d : all) {
					const bool present = Integr::Present(d);
					if (present != (pass == 0)) continue;
					any = true;
					ImGuiMCP::PushID(d.id.c_str());
					ImGuiMCP::BeginDisabled(!present);
					bool v = present && Integr::Enabled(d.id);
					if (ImGuiT::Checkbox(d.name.c_str(), &v)) {
						const std::string id = d.id;
						SKSE::GetTaskInterface()->AddTask([id, v] { Integr::Set(id, v); });
					}
					ImGuiMCP::EndDisabled();
					ImGuiMCP::SameLine();
					ImGuiT::TextDisabled("%s", present ? d.what.c_str() : (d.plugin + " not found").c_str());
					ImGuiMCP::PopID();
				}
			}
			if (!any) ImGuiT::TextDisabled("No links known.");
		}
	}

	void RegisterPages()
	{
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Standing"), RenderStanding);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Effects"), RenderEffects);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Rumours"), RenderRumours);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Titles"), RenderTitles);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Buy titles"), RenderBuyTitles);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Chronicle"), RenderChronicle);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Modules"), RenderModules);
		SKSEMenuFramework::AddSectionItem(ImGuiT::Path("Other mods/Links and switches"), RenderIntegrations);
	}
}
