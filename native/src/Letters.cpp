// Legende - courier letters (data/letters.json): Skyrim Reputation's faction letters, sent by the vanilla courier
// (WICourier, Skyrim.esm 039F82, WICourierScript.AddItemToContainer - exactly what SR's courier fragments do).
// A letter goes out once, when every condition of its "when" block holds and "delayDays" passed since they first held.
// when: quest (edid done) | stage [edid, n] (stage done) | notStage [edid, n] | stat {key: min} | fame n | moral n
//       (n >= 0: at least, n < 0: at most) | standing {HOLD: min} | faction edid (player member) | notFaction edid
//       | vampire bool | beastBlood bool | notRunning "plugin|id" | module "factionsLetters" is always required.
// onReceive / onRead: what Skyrim Reputation's book scripts did (gold, Reach bounty, the hagravens' curse, Companions
// suspension, TGBan, MGRejoinQuest, Madanach's letter) -> LGD_Main.LetterEffect / Forsworn.cpp.
// Also here: SR's join override at Jorrvaskr (SR_Location_QuickerCompanions story manager node, LegendeStimmen5.esp).
#include "Plugin.h"

#include <thread>

#include <nlohmann/json.hpp>

#include <fstream>

namespace LGD::Letters
{
	using namespace Legende;
	namespace
	{
		struct Letter { std::string id, plugin; RE::FormID book = 0; nlohmann::json when, whenExtra, onReceive, onRead; double delayDays = 0; };
		std::vector<Letter> g_letters;

		std::string SentKey(const std::string& id) { return "letter:" + id; }

		// "plugin|EDITORID" or "plugin|hex id"
		RE::TESForm* Resolve(const std::string& spec)
		{
			const auto bar = spec.find('|');
			if (bar == std::string::npos) return nullptr;
			const auto plugin = spec.substr(0, bar), id = spec.substr(bar + 1);
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!Integr::PluginOn(plugin)) return nullptr;
			if (id.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos)
				return dh->LookupForm(static_cast<RE::FormID>(std::stoul(id, nullptr, 16)), plugin);
			for (auto q : dh->GetFormArray<RE::TESQuest>())
				if (q && q->GetFile(0) && q->GetFile(0)->GetFilename() == plugin && id == q->GetFormEditorID()) return q;
			return nullptr;
		}
		RE::TESQuest* Quest(const std::string& spec) { auto f = Resolve(spec); return f ? f->As<RE::TESQuest>() : nullptr; }
		std::string ReadyKey(const std::string& id) { return "letter_ready:" + id; }

		bool Holds(const nlohmann::json& w)
		{
			auto& c = Engine();
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return false;
			auto q = GameQuery();
			auto stage = [&](const nlohmann::json& s) {
				const auto edid = s[0].get<std::string>();
				const int n = s[1].get<int>();
				auto it = c.data.questIndex.find(Lower(edid));
				if (it != c.data.questIndex.end()) {
					auto& def = c.data.quests[it->second];
					return q.stageDone(def.plugin, def.formId, n);
				}
				if (auto f = Form(edid))  // vanilla quests not in quests.json: forms.json / editor id
					if (auto tq = f->As<RE::TESQuest>()) return q.stageDone(tq->GetFile(0) ? std::string(tq->GetFile(0)->GetFilename()) : "", fmt::format("{:06X}", tq->GetLocalFormID()), n);
				return false;
			};
			for (auto& [k, v] : w.items()) {
				auto pairs = [&](const nlohmann::json& v, bool want) {  // [edid, n] or [[edid, n], ...]
					if (v.is_array() && !v.empty() && v[0].is_array()) {
						for (auto& p : v) if (stage(p) != want) return false;
						return true;
					}
					return stage(v) == want;
				};
				if (k == "quest") { if (!c.state.questsDone.contains(Lower(v.get<std::string>()))) return false; }
				else if (k == "stage") { if (!pairs(v, true)) return false; }
				else if (k == "notStage") { if (!pairs(v, false)) return false; }
				else if (k == "sex") { auto b = pc->GetActorBase(); const bool female = b && b->IsFemale(); if ((v.get<std::string>() == "female") != female) return false; }
				else if (k == "skill") {
					for (auto& [av, n] : v.items()) {
						const auto id = RE::ActorValueList::LookupActorValueByName(av.c_str());
						if (id == RE::ActorValue::kNone || pc->AsActorValueOwner()->GetBaseActorValue(id) < n.get<float>()) return false;
					}
				}
				else if (k == "stat") { for (auto& [s, n] : v.items()) if (c.Stat(s) < n.get<int>()) return false; }
				else if (k == "fame") { if (c.Fame() < v.get<float>()) return false; }
				else if (k == "moral") { const float n = v.get<float>(); if (n >= 0 ? c.Moral() < n : c.Moral() > n) return false; }
				else if (k == "standing") { for (auto& [h, n] : v.items()) if (c.HoldStanding(HoldFromCode(h), Now()) < n.get<float>()) return false; }
				else if (k == "faction") { auto f = FormAs<RE::TESFaction>(v.get<std::string>()); if (!f || !pc->IsInFaction(f)) return false; }
				else if (k == "notFaction") { auto f = FormAs<RE::TESFaction>(v.get<std::string>()); if (f && pc->IsInFaction(f)) return false; }
				else if (k == "vampire") { auto r = pc->GetRace(); if ((r && r->HasKeywordString("Vampire")) != v.get<bool>()) return false; }
				else if (k == "notRunning") { auto rq = Quest(v.get<std::string>()); if (rq && rq->IsRunning()) return false; }
				else if (k == "beastBlood") { auto p = RE::TESForm::LookupByID<RE::SpellItem>(0x00092C48); if ((p && pc->HasSpell(p)) != v.get<bool>()) return false; }
			}
			return true;
		}

		void Send(RE::TESObjectBOOK* book)
		{
			SKSE::GetTaskInterface()->AddTask([book] {
				auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (!vm) return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
				auto args = RE::MakeFunctionArguments(static_cast<RE::TESForm*>(book));
				vm->DispatchStaticCall(RE::BSFixedString("LGD_Main"), RE::BSFixedString("SendLetter"), args, cb);
				delete args;
			});
		}
	}

	namespace
	{
		void Effect(const std::string& kind, int amount, RE::TESForm* form)
		{
			SKSE::GetTaskInterface()->AddTask([kind, amount, form] {
				auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (!vm) return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
				auto args = RE::MakeFunctionArguments(RE::BSFixedString(kind), static_cast<std::int32_t>(amount), static_cast<RE::TESForm*>(form));
				vm->DispatchStaticCall(RE::BSFixedString("LGD_Main"), RE::BSFixedString("LetterEffect"), args, cb);
				delete args;
			});
		}

		void Apply(const Letter& x, const nlohmann::json& list, const char* when)
		{
			for (auto& e : list) {
				const auto kind = e.value("kind", "");
				if (kind == "forsworn_letter") { Forsworn::LetterReceived(); continue; }
				RE::TESForm* q = nullptr;
				if (e.contains("quest")) {
					q = Resolve(e["quest"].get<std::string>());
					if (!q) { spdlog::warn("letter {}: quest {} not found", x.id, e["quest"].get<std::string>()); continue; }
				}
				if (e.contains("ifAlive")) {  // SR: Aela must be alive for the Companions suspension
					auto r = Resolve(e["ifAlive"].get<std::string>());
					auto ref = r ? r->As<RE::TESObjectREFR>() : nullptr;
					if (!ref || ref->IsDead()) continue;
				}
				if (e.contains("ifStage")) {  // SR: MG08 done before MGRejoinQuest starts
					auto sq = Quest(e["ifStage"][0].get<std::string>());
					const auto spec = e["ifStage"][0].get<std::string>();
					const auto bar = spec.find('|');
					if (!sq || !GameQuery().stageDone(spec.substr(0, bar), spec.substr(bar + 1), e["ifStage"][1].get<int>())) continue;
				}
				spdlog::info("letter {} {}: {}", x.id, when, kind);
				Effect(kind, e.value("amount", 0), q);
			}
		}

		const Letter* ByBook(RE::FormID formId)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh) return nullptr;
			for (auto& x : g_letters) {
				auto b = dh->LookupForm<RE::TESObjectBOOK>(x.book, x.plugin);
				if (b && b->GetFormID() == formId) return &x;
			}
			return nullptr;
		}

		struct ReceiveSink : RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* ev, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!ev || ev->newContainer != 0x14 || ev->itemCount <= 0) return RE::BSEventNotifyControl::kContinue;
				std::scoped_lock l(Lock());
				auto x = ByBook(ev->baseObj);
				if (!x || x->onReceive.empty()) return RE::BSEventNotifyControl::kContinue;
				auto& done = Engine().state.stats["letter_received:" + x->id];
				if (!done) { done = 1; Apply(*x, x->onReceive, "received"); }
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_receive;

		struct ReadSink : RE::BSTEventSink<RE::BooksRead::Event>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::BooksRead::Event* ev, RE::BSTEventSource<RE::BooksRead::Event>*) override
			{
				if (!ev || !ev->book) return RE::BSEventNotifyControl::kContinue;
				std::scoped_lock l(Lock());
				auto x = ByBook(ev->book->GetFormID());
				if (!x || x->onRead.empty()) return RE::BSEventNotifyControl::kContinue;
				auto& done = Engine().state.stats["letter_read:" + x->id];
				if (!done) { done = 1; Apply(*x, x->onRead, "read"); }
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_read;

		// SR_Location_QuickerCompanions: entering Jorrvaskr before "Take Up Arms" (C00 stage 200) with a reputation
		// (SR_Global_Reputation >= 2 -> Kodlak's judgement rank) starts the join override (Kodlak decides at once)
		void JoinOverride()
		{
			static bool wasIn = false;  // only when the player walks in
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto loc = pc ? pc->GetCurrentLocation() : nullptr;
			auto cell = pc ? pc->GetParentCell() : nullptr;
			const std::string_view ce = cell && cell->GetFormEditorID() ? cell->GetFormEditorID() : "";
			// SR's story manager condition: the player is in WhiterunJorrvaskrBasementLocation (Kodlak's quarters)
			const bool in = (loc && loc->GetFormID() == 0x023E5D) || ce == "WhiterunJorrvaskrBasement";
			static std::string lastCell;
			if (lastCell != ce) { lastCell = ce; spdlog::debug("companions check: cell '{}' location {:X}", ce, loc ? loc->GetFormID() : 0); }
			const bool entered = in && !wasIn;
			wasIn = in;
			if (!entered) return;
			spdlog::info("Jorrvaskr entered ({}), checking Kodlak", ce);
			if (GameQuery().stageDone("Skyrim.esm", "04B2D9", 200)) { spdlog::info("companions: Take Up Arms already done"); return; }
			auto q = Quest("LegendeStimmen5.esp|LGDG_Companions_JoinOverride");
			auto kodlak = RE::TESForm::LookupByID<RE::Actor>(0x01A68F);
			// no IsRunning() check here: the native flag reads "running" for this quest even when Papyrus says it is not
			// (seen 19.12.); Start() on a running quest does nothing anyway
			if (!q || !kodlak || kodlak->IsDead()) { spdlog::info("companions: no join override (quest {} Kodlak {})", q != nullptr, kodlak != nullptr); return; }
			// judged here and now: his judgement faction rank is only written when people nearby are looked at, which runs
			// after this on the same location change (and not at all while he is away from the hall)
			const auto lv = Engine().Judge(ListenerOf(kodlak), PersonalOf(kodlak), PlayerAppearance(), Now()).level;
			if (static_cast<int>(lv) < 2) { spdlog::info("companions: Kodlak has not heard enough of you ({})", static_cast<int>(lv)); return; }
			spdlog::info("Companions join override starts (Kodlak's judgement {})", static_cast<int>(lv));
			Effect("start", 0, q);
		}
	}

	void Init()
	{
		if (auto src = RE::ScriptEventSourceHolder::GetSingleton()) src->AddEventSink<RE::TESContainerChangedEvent>(&g_receive);
		if (auto s = RE::BooksRead::GetEventSource()) s->AddEventSink(&g_read);
	}

	void Load(const std::string& dataFolder)
	{
		std::ifstream f(dataFolder + "/letters.json");
		auto j = nlohmann::json::parse(f, nullptr, false);
		if (j.is_discarded() || !j.contains("letters")) { spdlog::info("letters.json missing - no courier letters"); return; }
		for (auto& l : j["letters"]) {
			Letter x;
			x.id = l.value("id", "");
			x.plugin = l.value("plugin", std::string("LegendeWelt.esp"));
			x.book = static_cast<RE::FormID>(std::stoul(l.value("book", "0"), nullptr, 16));
			x.when = l.value("when", nlohmann::json::object());
			x.whenExtra = l.value("whenExtra", nlohmann::json::object());
			x.delayDays = l.value("delayDays", 1.0);
			x.onReceive = l.value("onReceive", nlohmann::json::array());
			x.onRead = l.value("onRead", nlohmann::json::array());
			if (!x.id.empty() && x.book) g_letters.push_back(std::move(x));
		}
		spdlog::info("letters: {}", g_letters.size());
	}

	// every ~20 s (game thread)
	void Tick()
	{
		std::scoped_lock l(Lock());
		auto& c = Engine();
		if (!c.settings.factionsLetters) return;
		JoinOverride();
		if (g_letters.empty()) return;
		auto dh = RE::TESDataHandler::GetSingleton();
		const double now = Now();
		for (auto& x : g_letters) {
			if (c.Stat(SentKey(x.id))) continue;
			if (!Holds(x.when) || !Holds(x.whenExtra)) { c.state.stats.erase(ReadyKey(x.id)); continue; }
			auto& ready = c.state.stats[ReadyKey(x.id)];  // first day the conditions held, x100
			if (!ready) ready = std::max(1, static_cast<int>(now * 100.0));
			if (now - ready / 100.0 < x.delayDays) continue;
			auto book = dh ? dh->LookupForm<RE::TESObjectBOOK>(x.book, x.plugin) : nullptr;
			if (!book) { spdlog::warn("letter {}: book {:X} in {} not found", x.id, x.book, x.plugin); c.state.stats[SentKey(x.id)] = 1; continue; }
			c.state.stats[SentKey(x.id)] = 1;
			c.state.stats.erase(ReadyKey(x.id));
			spdlog::info("letter {} goes to the courier", x.id);
			Send(book);
		}
	}
}
