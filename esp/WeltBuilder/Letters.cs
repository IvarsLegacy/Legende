// Legende - Skyrim Reputation's courier letters and what sends them (read from SkyrimReputation_SSE.esp: story manager
// node SR_Location_CourierNotesNode -> SR_LocationCourier_* quest nodes (Change Location event) -> quest event conditions
// -> the quest's SR_NOTE_SCR_* script (first check, wait NoteDelayHours, second check, SetStage) -> stage fragment
// SR_Factions_Courier_* -> WICourierScript.AddItemToContainer(book)). Mapped to the "when" keys of native\src\Letters.cpp.
//
// Fame: SR's reputation level needs SR fame points (4 / 12 / 25 / 50 for levels 1..4); Legende fame runs 0..1000
// (titles need 100..650). Mapping used: SR level 1 (fame > 4) -> fame 30, level 2 (> 12, the SR "known" levels 2..8)
// -> fame 100, fame level 3 (> 25) -> fame 200. Hated / Feared (5 / 7) -> fame 200 + moral -150, Disliked (3) ->
// fame 100 + moral -50. SR AedricDaedric >= 4 (any daedric lean) -> moral -25.
using System.Text.Json.Nodes;

static class LetterTable
{
    public record L(string Id, string Book, double Hours, string When, string Src, string? Approx = null);


    // "stages" (trigger first) / "notStages" are lists of [edid, n]; JSON with single quotes
    public static readonly L[] All =
    {
        // ---- SR_LocationCourier_Companions (GetStageDone C00 100)
        new("brynjolf_companions_m", "SR_Note_CO_Brynjolf_M", 30, "{'stages':[['C01',200],['TG01',200],['C00',100]],'sex':'male'}", "SR_Factions_CourierNotes_C01_Brynjolf / SR_NOTE_SCR_CO_Brynjolf (stage 10)", "male / female letter (lad / lass): needs a 'sex' key in Letters.cpp, without it both Brynjolf letters go out"),
        new("brynjolf_companions_f", "SR_Note_CO_Brynjolf_F", 30, "{'stages':[['C01',200],['TG01',200],['C00',100]],'sex':'female'}", "SR_Factions_CourierNotes_C01_Brynjolf / SR_NOTE_SCR_CO_Brynjolf (stage 11)", "male / female letter (lad / lass): needs a 'sex' key in Letters.cpp, without it both Brynjolf letters go out"),
        new("silverhand_krev", "SR_Note_CO_SHand", 0, "{'stages':[['C03',5],['C00',100]],'notStages':[['C03',200]]}", "SR_Factions_CourierNotes_C03_SilverHand / SR_NOTE_SCR_CO_SHand", "SR: C03 running (stage 5 done, quest not finished)"),
        new("vex_companions", "SR_Note_CO_Vex", 14, "{'stages':[['C05',200],['TG01',200],['C00',100]],'notStages':[['TGLeadership',200]]}", "SR_Factions_CourierNotes_C05_Vex / SR_NOTE_SCR_CO_Vex"),
        new("brynjolf_harbinger", "SR_Note_CO_Har_Brynjolf", 16, "{'stages':[['C06',200],['TG03',200],['C00',100]]}", "SR_Factions_CourierNotes_C06_Brynjolf / SR_NOTE_SCR_CO_Har_Brynjolf"),
        new("nazir_harbinger", "SR_Note_CO_Har_Nazir", 24, "{'stages':[['C06',200],['DB03',200],['C00',100]]}", "SR_Factions_CourierNotes_C06_Nazir / SR_NOTE_SCR_CO_Har_Nazir"),
        new("njada_block", "SR_Note_Skill_Njada", 8, "{'stages':[['C01',200],['C00',100]],'fame':100,'skill':{'Block':100}}", "SR_Factions_CourierNotes_Skilll_Block / SR_NOTE_SCR_SKILL_NJA", "SR: base Block >= 100 and SR reputation >= 2; Letters.cpp tests the skill (whenExtra), fame 100 = SR reputation >= 2"),
        new("eorlund_smithing", "SR_Note_Skill_Eorlund", 8, "{'stages':[['C01',200],['C00',100]],'fame':100,'skill':{'Smithing':100}}", "SR_Factions_CourierNotes_Skilll_Smithing / SR_NOTE_SCR_SKILL_EOR", "SR: base Smithing >= 100 and SR reputation >= 2; Letters.cpp tests the skill (whenExtra), fame 100 = SR reputation >= 2"),
        new("vilkas_twohanded", "SR_Note_Skill_Vilkas", 8, "{'stages':[['C01',200],['C00',100]],'fame':100,'skill':{'TwoHanded':100}}", "SR_Factions_CourierNotes_Skilll_TwoHanded / SR_NOTE_SCR_SKILL_VIL", "SR: base Two-handed >= 100 and SR reputation >= 2; Letters.cpp tests the skill (whenExtra), fame 100 = SR reputation >= 2"),
        // ---- SR_LocationCourier_ThievesGuild (GetStageDone TG00 200)
        new("tolfdir_thieves", "SR_Note_TG_Tolfdir", 30, "{'stages':[['TG02',200],['TG00',200],['MG01',200]]}", "SR_Factions_CourierNotes_TG02_Tolfdir / SR_NOTE_SCR_TG_Tolfdir"),
        new("vilkas_thieves", "SR_Note_TG_Vilkas", 18, "{'stages':[['TG02',200],['C01',200],['TG00',200]],'notStages':[['C06',200]]}", "SR_Factions_CourierNotes_TG02_Vilkas / SR_NOTE_SCR_TG_Vilkas", "SR: not while SR_Companions_Reparations runs"),
        new("skjor_thieves", "SR_Note_TG_Skjor", 16, "{'stages':[['TG05',200],['C01',200],['TG00',200]],'notStages':[['C03',200]]}", "SR_Factions_CourierNotes_TG05_Skjor / SR_NOTE_SCR_TG_Skjor", "SR: not while SR_Companions_Reparations runs"),
        new("vex_bandits", "SR_Note_Kills_Bandits_Vex", 8, "{'stages':[['TG02',200],['TG07',200],['TG00',200]],'notStages':[['TGLeadership',200]],'fame':100,'stat':{'ethos:BanditsKilled':150}}", "SR_Factions_CourierNotes_Kills_Bandits_Vex / SR_NOTE_SCR_Kills_Bandits_Vex", "SR: 150 bandit kills (SR counter) and SR reputation >= 2"),
        new("vex_lockpicking", "SR_Note_Skill_Vex", 8, "{'stages':[['TG02',200],['TG01',200],['TG00',200]],'fame':100,'skill':{'Lockpicking':100}}", "SR_Factions_CourierNotes_Skill_Lockpicking / SR_NOTE_SCR_SKILL_Vex", "SR: base Lockpicking >= 100 and SR reputation >= 2; Letters.cpp tests the skill (whenExtra), fame 100 = SR reputation >= 2"),
        new("vipir_pickpocket", "SR_Note_Skill_Vipir", 8, "{'stages':[['TG02',200],['TG01',200],['TG00',200]],'fame':100,'skill':{'Pickpocket':100}}", "SR_Factions_CourierNotes_Skill_Pickpocket / SR_NOTE_SCR_SKILL_Vipir", "SR: base Pickpocket >= 100 and SR reputation >= 2; Letters.cpp tests the skill (whenExtra), fame 100 = SR reputation >= 2"),
        new("delvin_sneak", "SR_Note_Skill_Delvin", 8, "{'stages':[['TG02',200],['TG01',200],['TG00',200]],'fame':100,'skill':{'Sneak':100}}", "SR_Factions_CourierNotes_Skill_Sneak / SR_NOTE_SCR_SKILL_Delvin", "SR: base Sneak >= 100 and SR reputation >= 2; Letters.cpp tests the skill (whenExtra), fame 100 = SR reputation >= 2"),
        // ---- SR_LocationCourier_DarkBrotherhood (GetStageDone DB01 200)
        new("aela_brotherhood", "SR_Note_DB_Aela", 24, "{'stages':[['DB09',255],['C01',200],['DB01',200]]}", "SR_Factions_CourierNotes_DB09_Aela / SR_NOTE_SCR_DB_Aela", "SR: not while SR_Companions_Reparations runs"),
        new("tolfdir_brotherhood", "SR_Note_DB_Tolfdir", 32, "{'stages':[['DB09',255],['DB01',200],['MG01',200]]}", "SR_Factions_CourierNotes_DB09_Tolfdir / SR_NOTE_SCR_DB_Tolfdir"),
        new("vex_brotherhood", "SR_Note_DB_Vex", 16, "{'stages':[['DB09',255],['TG07',200],['DB01',200]]}", "SR_Factions_CourierNotes_DB09_Vex / SR_NOTE_SCR_DB_Vex"),
        new("nazir_bandits", "SR_Note_Kills_Bandits_Nazir", 8, "{'stages':[['DB02',200],['DB01',200]],'fame':100,'stat':{'ethos:BanditsKilled':200}}", "SR_Factions_CourierNotes_Kills_Bandits_Nazir / SR_NOTE_SCR_Kills_Bandits_Nazir", "SR: 200 bandit kills (SR counter) and SR reputation >= 2"),
        // ---- SR_LocationCourier_MagesCollege (GetStageDone MG01 200)
        new("delvin_college", "SR_Note_MG_Delvin", 16, "{'stages':[['TG01',200],['MG01',200]]}", "SR_Factions_CourierNotes_MG01_Delvin / SR_NOTE_SCR_MG_Delvin"),
        new("festus_college", "SR_Note_MG_Festus", 30, "{'stages':[['DB02',200],['MG01',200]],'notStages':[['DB09',70]]}", "SR_Factions_CourierNotes_MG01_Festus / SR_NOTE_SCR_MG_Festus"),
        new("skjor_college", "SR_Note_MG_Skjor", 12, "{'stages':[['MG02',200],['C01',200],['MG01',200]],'notStages':[['C03',200]]}", "SR_Factions_CourierNotes_MG02_Sjor / SR_NOTE_SCR_MG_Skjor", "SR: not while SR_Companions_Reparations runs"),
        new("urag_midden", "SR_Note_MG_Midden", 24, "{'stages':[['dunMidden01QST',80],['MG01',200]],'notStages':[['MG08',200]]}", "SR_Factions_CourierNotes_dunMidden_Urag / SR_NOTE_SCR_MG_Midden (dunMidden01QST 80)"),
        new("urag_midden_b", "SR_Note_MG_Midden", 24, "{'stages':[['dunMidden01QST',100],['MG01',200]],'notStages':[['dunMidden01QST',80],['MG08',200]]}", "SR_Factions_CourierNotes_dunMidden_Urag / SR_NOTE_SCR_MG_Midden (dunMidden01QST 100)", "SR: 80 OR 100 - split into two entries"),
        // ---- SR_LocationCourier_Bards (GetStageDone MS05 200)
        new("aela_bards", "SR_Note_BC_Aela", 30, "{'stages':[['C01',200],['MS05',200]]}", "SR_Factions_CourierNotes_MS05_Aela / SR_NOTE_SCR_BARDS_Aela"),
        new("delvin_bards", "SR_Note_BC_Delvin", 14, "{'stages':[['TG01',200],['MS05',200]]}", "SR_Factions_CourierNotes_MS05_Delvin / SR_NOTE_SCR_BARDS_Delvin", "SR: Vex must be alive too"),
        new("nazir_bards", "SR_Note_BC_Nazir", 24, "{'stages':[['DBSideContract05',200],['MS05',200]]}", "SR_Factions_CourierNotes_MS05_Nazir / SR_NOTE_SCR_BARDS_Nazir"),
        // ---- SR_LocationCourier_Dawnguard (GetStageDone DLC1VQ01MiscObjective 180)
        new("babette_dawnguard", "SR_Note_DG_Babette_Daw", 30, "{'stages':[['DLC1HunterBaseIntro',200],['DB02',200],['DLC1VQ01MiscObjective',180]],'notFaction':'DLC1VampireFaction'}", "SR_Factions_CourierNotes_DLC1Intro_Babette / SR_NOTE_SCR_DG_Babette", "SR: global DLC1PlayingVampireLine == 0 -> player not in DLC1VampireFaction"),
        new("aela_dawnguard", "SR_Note_DG_Aela", 30, "{'stages':[['DLC1VQElder',200],['C03',200],['DLC1VQ01MiscObjective',180]],'notFaction':'DLC1VampireFaction'}", "SR_Factions_CourierNotes_DLC1VQElder_Aela / SR_NOTE_SCR_DG_Aela", "SR: global DLC1PlayingVampireLine == 0 -> player not in DLC1VampireFaction"),
        new("karliah_volkihar", "SR_Note_DG_Karliah", 16, "{'stages':[['DLC1VQ03Vampire',200],['TG08A',200],['DLC1VQ01MiscObjective',180]]}", "SR_Factions_CourierNotes_DLC1VQ03_Karliah / SR_NOTE_SCR_DG_Karliah"),
        new("babette_volkihar", "SR_Note_DG_Babette_Volk", 16, "{'stages':[['DLC1VQ08',200],['DB03',200],['DLC1VQ01MiscObjective',180]],'faction':'DLC1VampireFaction'}", "SR_Factions_CourierNotes_DLC1VQ08_Babette / SR_NOTE_SCR_DG_Babette_Volk", "SR: global DLC1PlayingVampireLine == 1 -> player in DLC1VampireFaction"),
        new("vilkas_volkihar", "SR_Note_DG_Vilkas", 30, "{'stages':[['DLC1RV10',255],['C03',200],['DLC1VQ01MiscObjective',180]]}", "SR_Factions_CourierNotes_DLC1RV10_Vilkas / SR_NOTE_SCR_DG_Vilkas", "SR: not while SR_Companions_Reparations runs"),
        // ---- SR_LocationCourier_Forsworn (GetStageDone MS02 100); "Forsworn ally" (SR_Factions_Response_Forsworn) ~ escaped with Madanach and not sided with the Silver-Bloods
        new("madanach_escape", "SR_Note_Forsworn_Mad_Escape", 8, "{'stages':[['MS02',100]],'notStages':[['MS02',250]]}", "SR_Factions_CourierNotes_MS02_Madanach / SR_NOTE_SCR_Forsworn_MS02_Escape", "SR: SR_MS02CompletedBool, PlayerIsForswornAlly (SR system) -> MS02 100 without 250; Madanach alive"),
        new("madanach_forsworn_kills", "SR_Note_Forsworn_Mad_ForswornKills", 54, "{'stages':[['MS02',100]],'stat':{'ethos:ForswornKilled':5}}", "SR_Factions_CourierNotes_Kills_Forsworn_Madanach / SR_NOTE_SCR_Forsworn_Kills_Mad", "SR: no longer Forsworn ally (SR drops the alliance when you attack Forsworn), 2 days after MS02 (+6 h); Legende: 5 Forsworn kills in total (also counts kills before MS02)"),
        new("madanach_karthwasten", "SR_Note_Forsworn_Mad_Karthwasten", 24, "{'stages':[['FreeformKarthwastenA',100],['MS02',100]],'notStages':[['MS02',250]]}", "SR_Factions_CourierNotes_MiscKarthwasten_Madanach / SR_NOTE_SCR_Forsworn_Karthwasten_Mad", "SR: Thonar dead and Forsworn ally -> MS02 100 without 250"),
        new("madanach_redeagle", "SR_Note_Forsworn_Mad_RedEagle", 36, "{'stages':[['dunRebelsCairnQST',22],['MS02',100]],'notStages':[['MS02',250]]}", "SR_Factions_CourierNotes_MiscRedEagle_Madanach / SR_NOTE_SCR_Forsworn_RedEagle", "SR: Forsworn ally -> MS02 100 without 250"),
        // ---- SR_LocationCourier_MiscQuests (no node condition)
        new("frostflow_brina", "SR_Note_Quest_FrostFlow", 30, "{'stages':[['dunFrostflowAbyssQST',100]]}", "SR_Factions_CourierNotes_dunFrostflowAbyss / SR_NOTE_SCR_QST_FrostFlow"),
        new("hillgrund_brina", "SR_Note_Quest_Hillgrund", 30, "{'stages':[['dunHillgrundsTombQST',100]]}", "SR_Factions_CourierNotes_dunHillgrundsTomb / SR_NOTE_SCR_QST_Hillgrund", "SR: Golldir alive"),
        new("ivarstead_mjoll", "SR_Note_Quest_Ivarstead", 48, "{'stages':[['FreeformIvarstead01',200]]}", "SR_Factions_CourierNotes_dunIvarstead_Mjoll / SR_NOTE_SCR_QST_Ivarstead", "SR: Wilhelm alive"),
        new("mossmother_valga", "SR_Note_Quest_MossMother", 48, "{'stages':[['dunMossMotherQST',50]]}", "SR_Factions_CourierNotes_dunMossMother / SR_NOTE_SCR_QST_MossMother", "SR: Valdr alive"),
        new("trevaswatch_mjoll", "SR_Note_Quest_TrevasWatch", 48, "{'stages':[['dunTrevasWatchQST',100]]}", "SR_Factions_CourierNotes_dunTrevasWatch_Mjoll / SR_NOTE_SCR_QST_TrevasWatch", "SR: Stalleo alive"),
        new("idolaf_ms09", "SR_Note_Quest_MS09", 48, "{'stages':[['MS09',200]]}", "SR_Factions_CourierNotes_MS09_Idolaf / SR_NOTE_SCR_QST_MS09 (MS09 200)"),
        new("idolaf_ms09_b", "SR_Note_Quest_MS09", 48, "{'stages':[['MS09',201]],'notStages':[['MS09',200]]}", "SR_Factions_CourierNotes_MS09_Idolaf / SR_NOTE_SCR_QST_MS09 (MS09 201)", "SR: 200 OR 201 - split into two entries"),
        new("saadia_sinmir", "SR_Note_Quest_MS08_Saadia2", 24, "{'stages':[['MS08',200],['CWSiegeObj',9000]],'faction':'CWSonsFaction'}", "SR_Factions_CourierNotes_MS08 / SR_NOTE_SCR_QST_Saadia_v2 (stage 44)", "SR: Saadia saved and alive, Whiterun taken (CWSiegeObj 9000), CW.playerAllegiance == 2 (Stormcloaks) -> CWSonsFaction"),
        new("saadia_caius", "SR_Note_Quest_MS08_Saadia1", 24, "{'stages':[['MS08',200]],'notFaction':'CWSonsFaction'}", "SR_Factions_CourierNotes_MS08 / SR_NOTE_SCR_QST_Saadia_v2 (stage 43)", "SR: Saadia saved and alive; Caius unless Whiterun was taken for the Stormcloaks (here: player not a Stormcloak)"),
        new("kematu_vignar", "SR_Note_Quest_MS08_Kematu_Thane", 24, "{'stages':[['MS08',201],['Favor253',20]],'notStages':[['MS08',200]]}", "SR_Factions_CourierNotes_MS08 / SR_NOTE_SCR_QST_Saadia_v2 (stage 40)", "SR: thane of Whiterun (SR_MCM_Factions_Thane_Whiterun, set by Favor253 stage 20 or MQ104 160) -> Favor253 20"),
        new("kematu_sinmir", "SR_Note_Quest_MS08_Kematu2", 24, "{'stages':[['MS08',201],['CWSiegeObj',9000]],'notStages':[['MS08',200],['Favor253',20]],'faction':'CWSonsFaction'}", "SR_Factions_CourierNotes_MS08 / SR_NOTE_SCR_QST_Saadia_v2 (stage 42)", "SR: not thane, Whiterun taken for the Stormcloaks"),
        new("kematu_caius", "SR_Note_Quest_MS08_Kematu1", 24, "{'stages':[['MS08',201]],'notStages':[['MS08',200],['Favor253',20]],'notFaction':'CWSonsFaction'}", "SR_Factions_CourierNotes_MS08 / SR_NOTE_SCR_QST_Saadia_v2 (stage 41)", "SR: not thane; Caius unless Whiterun was taken for the Stormcloaks (here: player not a Stormcloak)"),
        new("aela_moonlight", "SR_Note_CO_DA05_Hide", 30, "{'stages':[['DA05',100],['C03',200]]}", "SR_Factions_CourierNotes_DA05_AelaVilkas / SR_NOTE_SCR_CO_DA05 (stage 11)", "SR: Sinding dead -> DA05 100 (Sinding killed, Savior's Hide)"),
        new("vilkas_moonlight", "SR_Note_CO_DA05_Ring", 30, "{'stages':[['DA05',105],['C03',200]],'notStages':[['DA05',100]]}", "SR_Factions_CourierNotes_DA05_AelaVilkas / SR_NOTE_SCR_CO_DA05 (stage 10)", "SR: Sinding alive -> DA05 105 (spared, Ring of Hircine)"),
        new("silverblood_pardon", "SR_Note_Forsworn_MS02_Silv", 12, "{'stages':[['MS02',250]]}", "SR_Factions_CourierNotes_MS02_MarkarthCourt / SR_NOTE_SCR_Forsworn_MS02_Court (stage 5)", "SR: Madanach dead"),
        new("markarth_court_madanach", "SR_Note_Forsworn_MS02_Mad", 12, "{'stages':[['MS02',100]],'notStages':[['MS02',250]]}", "SR_Factions_CourierNotes_MS02_MarkarthCourt / SR_NOTE_SCR_Forsworn_MS02_Court (stage 4)", "SR: Thonar dead"),
        new("thonar_karthwasten", "SR_Note_Forsworn_Silver_Karthwasten", 16, "{'stages':[['FreeformKarthwastenA',200],['MS02',250]],'notStages':[['FreeformKarthwastenA',100]]}", "SR_Factions_CourierNotes_MiscKarthwasten_Thonar / SR_NOTE_SCR_Forsworn_Karthwasten (stage 11)"),
        new("thonar_karthwasten_betrayal", "SR_Note_Forsworn_Silver_Karthwasten_betrayal", 16, "{'stages':[['FreeformKarthwastenA',100],['MS02',250]]}", "SR_Factions_CourierNotes_MiscKarthwasten_Thonar / SR_NOTE_SCR_Forsworn_Karthwasten (stage 12)"),
        new("thonar_kolskeggr", "SR_Note_Forsworn_Silver_Kolskeggr_MS01", 18, "{'stages':[['FreeformKolskeggrA',20],['MS02',250]]}", "SR_Factions_CourierNotes_dunKolskeggr_Thonar / SR_NOTE_SCR_Forsworn_Kolskeggr (stage 14)"),
        new("thonar_kolskeggr_nojail", "SR_Note_Forsworn_Silver_Kolskeggr_noMS01", 18, "{'stages':[['FreeformKolskeggrA',20]],'notStages':[['MS02',250]]}", "SR_Factions_CourierNotes_dunKolskeggr_Thonar / SR_NOTE_SCR_Forsworn_Kolskeggr (stage 15)", "SR picks this one when the second check runs before MS02 250; Legende waits the same 18 h"),
        new("thonar_soljund", "SR_Note_Forsworn_Silver_Soljund_MS01", 18, "{'stages':[['FreeformSoljundsSinkholeA',20],['MS02',250]]}", "SR_Factions_CourierNotes_dunSoljunds_Thonar / SR_NOTE_SCR_Forsworn_Soljund (stage 16)"),
        new("thonar_soljund_nojail", "SR_Note_Forsworn_Silver_Soljund_noMS01", 18, "{'stages':[['FreeformSoljundsSinkholeA',20]],'notStages':[['MS02',250]]}", "SR_Factions_CourierNotes_dunSoljunds_Thonar / SR_NOTE_SCR_Forsworn_Soljund (stage 17)", "SR picks this one when the second check runs before MS02 250"),
        new("thonar_forsworn_kills", "SR_Note_Forsworn_Silver_ForswornKills_MS01", 8, "{'stages':[['MS02',250]],'fame':30,'stat':{'ethos:ForswornKilled':15}}", "SR_Factions_CourierNotes_Kills_Forsworn_Thonar / SR_NOTE_SCR_Forsworn_Kills_Silv (stage 10)", "SR: 15 Forsworn kills (SR counter), SR reputation >= 1"),
        new("thonar_forsworn_kills_nojail", "SR_Note_Forsworn_Silver_FoswornKills_noMS01", 8, "{'notStages':[['MS02',250]],'fame':30,'stat':{'ethos:ForswornKilled':15}}", "SR_Factions_CourierNotes_Kills_Forsworn_Thonar / SR_NOTE_SCR_Forsworn_Kills_Silv (stage 11)", "SR: 15 Forsworn kills (SR counter), SR reputation >= 1"),
        // ---- SR_LocationCourier_Rep (no node condition)
        new("anonymous_mages", "SR_Note_Kills_Mages", 8, "{'fame':100,'stat':{'ethos:WarlocksKilled':61},'notFaction':'CollegeofWinterholdFaction'}", "SR_Factions_CourierNotes_Kills_Mages / SR_NOTE_SCR_Kills_Mages", "SR: wizard-killer score > 60 (300 x 0.2) and arcane mastery < 20 (player is no mage) -> 61 warlock kills, not a College member; SR reputation >= 2"),
        new("witches_curse", "SR_Note_Kills_Witches", 8, "{'fame':100,'stat':{'ethos:HagravensKilled':6}}", "SR_Factions_CourierNotes_Kills_Witches / SR_NOTE_SCR_Kills_Witches", "SR: label 'Witch Hunter' (T03 100/105, C04 200, dunDarklightQST 40, or > 30 witch kills) -> 6 hagraven kills; SR reputation >= 2"),
        new("vigil_flyer", "SR_Note_Rep_VoS", 8, "{'notStages':[['DLC1VQ01MiscObjective',180]],'fame':10,'moral':-25}", "SR_Factions_CourierNotes_Rep_VigilOfStendarr / SR_NOTE_SCR_Rep_Vigil", "SR: SR fame > 1.3, SR_Global_AedricDaedric >= 4 (daedric lean) -> moral <= -25; Dawnguard intro neither running nor done"),
        new("aela_reputation", "SR_Note_Rep_Aela", 14, "{'stages':[['C01',200]],'fame':200,'moral':-150}", "SR_Factions_CourierNotes_Rep_Aela / SR_NOTE_SCR_Rep_Aela", "SR: reputation Hated or Feared (5 / 7); not while SR_Companions_Reparations runs"),
        new("vilkas_reputation", "SR_Note_Rep_Vilkas", 12, "{'stages':[['C01',200]],'notStages':[['C06',200]],'fame':100,'moral':-50}", "SR_Factions_CourierNotes_Rep_Vilkas / SR_NOTE_SCR_Rep_Vilkas", "SR: reputation exactly Disliked (3); Legende can not say 'not worse', so it also goes out when hated"),
        new("tolfdir_reputation", "SR_Note_Rep_Tolfdir", 18, "{'stages':[['MG01',200]],'notStages':[['MG08',200]],'fame':200,'moral':-150}", "SR_Factions_CourierNotes_Rep_Tolfdir / SR_NOTE_SCR_Rep_Tolfdir", "SR: reputation Hated or Feared (5 / 7); MGRejoinQuest not running"),
        new("nazir_reputation", "SR_Note_Rep_Nazir", 15, "{'stages':[['DB02',200]],'fame':200}", "SR_Factions_CourierNotes_Rep_Nazir / SR_NOTE_SCR_Rep_Nazir", "SR: total fame > 25 (fame level 3), reputation >= 2"),
    };

    // Letters.cpp reads one [edid, n] per "stage" / "notStage" and knows no "sex" / "skill". The table lists all
    // stages (trigger first); "when" gets the first stage and notStage, "whenExtra" the rest (same keys, stage /
    // notStage as lists of [edid, n]) - ignored by the current Letters.cpp, to be ANDed once it reads them.
    static readonly HashSet<string> Known = new() { "quest", "stage", "notStage", "stat", "fame", "moral", "standing", "faction", "notFaction", "vampire", "beastBlood", "notRunning" };
    public static (JsonObject when, JsonObject? extra) When(string spec)
    {
        var src = JsonNode.Parse(spec.Replace('\'', '"'))!.AsObject();
        var o = new JsonObject();
        var x = new JsonObject();
        foreach (var (k, v) in src)
        {
            if (k is "stages" or "notStages")
            {
                var arr = v!.AsArray();
                var key = k == "stages" ? "stage" : "notStage";
                o[key] = arr[0]!.DeepClone();
                if (arr.Count > 1) x[key] = new JsonArray(arr.Skip(1).Select(n => n!.DeepClone()).ToArray());
            }
            else if (Known.Contains(k)) o[k] = v!.DeepClone();
            else x[k] = v!.DeepClone();
        }
        return (o, x.Count > 0 ? x : null);
    }
}
