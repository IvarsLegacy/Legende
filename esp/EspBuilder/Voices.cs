// Legende - builds LegendeStimmen.esp .. LegendeStimmen4.esp: Skyrim Reputation's voiced greetings (Hello / Idle /
// Goodbye) moved onto Legende. Several ESL plugins because one ESL holds at most 2048 records; the later ones use the
// earlier ones as masters for the switch globals and copied toggles (shared lines are copied into each plugin).
//   1/2: general comments (good / unknown / bad / feared / guards); 3: vampire / werewolf, thane, necromancy, talk
//   blocker; 4: Companions and Vigil of Stendarr. Not taken (need SR systems Legende does not have): Thalmor
//   (SR_Global_PlayerIsThalmorEnemy from SR's kill counters), Forsworn (SR allegiance quests), Companions ban /
//   join override (player dialogue run by SR quest scripts), script-spoken necromancy / blood magic / Forsworn
//   reaction topics, MCM dialogue. Details: docs\SR-Dialoge-Uebernahme.md
// Usage: EspBuilder --voices <SkyrimReputation_SSE.esp> <SR voice folder> <out folder> <SR script sources>
//
// What changes (everything else, texts, voice types, races, quest checks, is copied as it is):
//   GetGlobalValue(SR_Global_Reputation) op X   -> GetFactionRank(LGD_JudgementFaction) op X on the speaker:
//                                                  the level is now this NPC's own judgement, not one global value
//   HasMagicEffectKeyword(SR_RQC_KEYWORD) on you -> GetGlobalValue(LGD_GreetingsOn) == 1 (module switch)
//   HasMagicEffectKeyword(SR title keywords)     -> GetGlobalValue(LGD_SR_Title<x>) (set by LegendeCore.dll)
//   SR state globals (law/crime, criminal, thane here, ...) -> copies at fixed ids, set by LegendeCore.dll
//   GetGlobalValue(SR_Global_PlayerIsVampireRace), HasMagicEffectKeyword(SR_RQC_KEYWORD_VAMPIRE)
//                                                -> GetVMQuestVariable(PlayerVampireQuest, VampireStatus) >= 1 / < 1
//   SR toggles and cooldown timers               -> copies with SR's default values
//   SR info fragments                            -> LGD_TIF_Repeat / LGD_TIF_SetGlobal / LGD_TIF_GuardBeast, rest dropped
//                                                   (incl. SR's comment counters for suspicion and SendAssaultAlarm)
// Voice files are copied under the new names (ESL voice names use the local id 00000xxx).
//
// Fixes from Skyrim Reputation Improved 1.3.3 (docs\SR-Improved-Analyse.md, "Umgesetzt in Legende"): for the records in
// ImpConditions the conditions are taken from "Skyrim Reputation Improved.esp" (it overrides SR's form ids) and go
// through the same rewrite; conditions on SRI's own SRT* forms are dropped (Legende has none). Further: salute idle on
// the hero greetings, emotion fix, "You look tired, friend." as a new shared line, 7 more NPCs on the exclusion list.
// New records get ids after all existing ones, so form ids and voice file names of earlier builds stay the same.
// Optional 5th argument: the SRI folder (default: vendor\SkyrimReputationImproved next to the SR folder).
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;
using System.Text.RegularExpressions;

static class Voices
{
    // fixed ids in LegendeStimmen.esp the DLL looks up (keep stable)
    public static readonly (uint id, string ed, string? srEd)[] Driven =
    {
        (0x800, "LGD_GreetingsOn", null),
        (0x801, "LGD_SR_LawCrime", "SR_Global_LawCrime"),
        (0x802, "LGD_SR_AedricDaedric", "SR_Global_AedricDaedric"),
        (0x803, "LGD_SR_DependabilityAmbition", "SR_Global_DependabilityAmbition"),
        (0x804, "LGD_SR_PettyCriminal", "SR_Global_PlayerIsPettyCriminal"),
        (0x805, "LGD_SR_ViolentCriminal", "SR_Global_PlayerIsViolentCriminal"),
        (0x806, "LGD_SR_Murderer", "SR_Global_PlayerIsMurderer"),
        (0x807, "LGD_SR_ThaneHere", "SR_Global_ThaneInCurrentLocation"),
        (0x808, "LGD_SR_ThievesGuildHere", "SR_Global_ThievesGuildHasInfluence"),
        (0x809, "LGD_SR_LocalFame", "SR_Global_LocalSideQuestFame"),
        (0x80A, "LGD_SR_VampireSuspicion", "SR_Global_VampireSuspicion"),
        (0x80B, "LGD_SR_WerewolfSuspicion", "SR_Global_WerewolfSuspicion"),
        (0x80C, "LGD_SR_WerewolfStage", "SR_WerewolfStage"),
        (0x80D, "LGD_SR_TitleArchmage", "SR_RQC_KEYWORD_ARCHMAGE"),
        (0x80E, "LGD_SR_TitleHarbinger", "SR_RQC_KEYWORD_HARBINGER"),
        (0x80F, "LGD_SR_TitleThief", "SR_RQC_KEYWORD_THIEF"),
        (0x810, "LGD_SR_TitleChampion", "SR_RQC_KEYWORD_CHAMPION"),
        (0x811, "LGD_SR_TitleAssassin", "SR_RQC_KEYWORD_ASSASSIN"),
        (0x812, "LGD_SR_TitleWerewolf", "SR_RQC_KEYWORD_WEREWOLF"),
        (0x813, "LGD_SR_TitleEvilMage", "SR_RQC_KEYWORD_EVILMAGE"),
        // Thalmor enemy (SR Improved rule, Suspicion.cpp) and SR's Forsworn allegiance (Forsworn.cpp)
        (0x814, "LGD_SR_ThalmorEnemy", "SR_Global_PlayerIsThalmorEnemy"),
        (0x815, "LGD_SR_ForswornAlly", "SR_FactionAuras_Forsworn"),
        (0x816, "LGD_SR_ForswornTempEnemy", "SR_FactionAuras_Forsworn_TempEnemy"),
        (0x817, "LGD_SR_ForswornArea", "SR_FactionAuras_Forsworn_Area"),
        (0x818, "LGD_SR_ForswornHagravenArea", "SR_FactionAuras_Forsworn_HagravenArea"),
    };
    static readonly (string plugin, string[] quests)[] Parts =
    {
        ("LegendeStimmen.esp", new[] { "SR_WiComment_Good", "SR_WiComment_Unknown", "SR_WiComment_Guards_HighLawFame" }),
        ("LegendeStimmen2.esp", new[] { "SR_WiComment_Bad", "SR_WiComment_Bad_Feared", "SR_WiComment_Guards_HighCrime", "SR_WiComment_Guards_HighCrimeFame" }),
        // vampire / werewolf comments, thane lines, necromancy comment, "bad reputation" talk blocker
        ("LegendeStimmen3.esp", new[] {
            "SR_WiComment_VampireDialogue_Neutral", "SR_WiComment_VampireDialogue_Good", "SR_WiComment_VampireDialogue_Unknown", "SR_WiComment_VampireDialogue_Bad",
            "SR_WiComment_WerewolfDialogue_Neutral", "SR_WiComment_WerewolfDialogue_Good", "SR_WiComment_WerewolfDialogue_Unknown", "SR_WiComment_WerewolfDialogue_Bad",
            "SR_WiComment_Thane", "SR_WiComment_Guards_Thane", "SR_WIComment_MagicNecromancy", "SR_WiComment_Bad_DialogueBlocker" }),
        // faction comments: Companions, Vigil of Stendarr
        ("LegendeStimmen4.esp", new[] {
            "SR_WiComment_Factions_Companions_Good", "SR_WiComment_Factions_Companions_Bad",
            "SR_WiComment_Factions_VigilOfStendarr_Good", "SR_WiComment_Factions_VigilOfStendarr_Bad" }),
        // Thalmor comments, Forsworn comments (SR allegiance, driven by Forsworn.cpp), Companions ban / reparations and
        // the reputation join override at Jorrvaskr (whole quests with stages, aliases, branches and their scripts)
        ("LegendeStimmen5.esp", new[] {
            "SR_WiComment_Factions_Thalmor", "SR_WiComment_Factions_Forsworn_Good", "SR_WiComment_Factions_Forsworn_Bad",
            "SR_Companions_Reparations", "SR_Companions_JoinOverride" }),
    };
    // quests copied whole (not only their dialogue conditions): player dialogue run by quest stages and scripts
    static readonly HashSet<string> FullQuests = new() { "SR_Companions_Reparations", "SR_Companions_JoinOverride" };
    // SR script -> Legende copy (source\LGD_SR*.psc are written from SR's sources with these names replaced)
    static readonly Dictionary<string, string> ScriptRename = new(StringComparer.OrdinalIgnoreCase)
    {
        ["SR_QF__05350FE0"] = "LGD_QF_CompBan", ["CompBanQuestScript"] = "LGD_CompBanQuestScript",
        ["SR_Companions_JoinOverride_Scr"] = "LGD_QF_CompJoin",
    };
    static string ScriptName(string n) => ScriptRename.TryGetValue(n, out var r) ? r
        : n.StartsWith("SR_TIF__", StringComparison.OrdinalIgnoreCase) ? "LGD_SRTIF_" + n[8..] : throw new InvalidOperationException($"no Legende name for SR script {n}");
    static readonly SortedSet<string> copiedScripts = new(StringComparer.OrdinalIgnoreCase);
    // "player is a vampire": SR's race global and SR's vampire title keyword both become
    // GetVMQuestVariable(PlayerVampireQuest, VampireStatus) >= 1 (SR's own fallback test; the werewolf title is beast blood)
    static readonly FormKey playerVampireQuest = new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0EAFD5);
    static readonly Dictionary<string, (string global, float days)> RepeatDays = new()
    {
        ["Good:1"] = ("SR_WICommentNextAllowed_SightForSoreEyes", 0.5f),
        ["Good:2"] = ("SR_WICommentNextAllowed_WowComments", 0.125f),
        ["Good:3"] = ("SR_WICommentNextAllowed_AllureComments", 0.333f),   // SR set the Wow timer here (bug), fixed
        ["Bad:1"] = ("SR_WICommentNextAllowed_HmmHmm", 0.003f),
        ["Bad:2"] = ("SR_WICommentNextAllowed_Hmph", 0.003f),
    };

    // ---- Skyrim Reputation Improved (SRI) fixes
    // records whose conditions come from SRI: guards' high-crime lines in every hold (Eastmarch-only faction check gone)
    // + comment chance (2862B6, 1BB9C1, 1BB9C2), talk blocker only at relationship rank 0 (220E6E), no comments from inn
    // servers (12DB42, moved before the location OR group below), Khajiit exclusions on the "fur" lines (611F51 6542F9
    // 5EE62F 5EE63A), "Dragonborn... honor" only when revered (54723B), "ever so grateful" after MQ305 (54727A),
    // FemaleCoward has no "tired, friend" audio (61C218)
    static readonly HashSet<uint> ImpConditions = new() { 0x2862B6, 0x1BB9C1, 0x1BB9C2, 0x220E6E, 0x12DB42,
        0x611F51, 0x6542F9, 0x5EE62F, 0x5EE63A, 0x54723B, 0x54727A, 0x61C218 };
    static readonly HashSet<uint> Salute = new() { 0x19D2AD, 0x19D2C3, 0x19D2C8, 0x1BB9DD, 0x5FDA4A };   // hero greetings
    static readonly HashSet<uint> ImpEmotion = new() { 0x5E951A };                                      // "Is that... fur?": Surprise
    static readonly HashSet<uint> Tired = new() { 0x5EE634, 0x61C218, 0x6542FD };   // -> "You look tired, friend."
    const uint TiredShared = 0x5E951E;   // SR's "You look tired." (the new shared line goes into the same topic)
    const uint ExclusionList = 0x2B90E8;
    static readonly FormKey idleSalute = new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0B240C);
    static readonly FormKey playerRef = new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x000014);
    const float IdleNear = 300f;  // units (~4 m): Idle lines only this close to the player
    static ISkyrimModDisposableGetter imp = null!;
    static ModKey impKey;
    static Dictionary<FormKey, IMajorRecordGetter> impByKey = null!;
    static IDialogResponsesGetter impTired = null!;
    static Dictionary<string, List<(string f, Match m)>> impFiles = null!;

    static ISkyrimModDisposableGetter sr = null!;
    static ModKey srKey;
    static Dictionary<FormKey, IMajorRecordGetter> byKey = null!;
    static Dictionary<string, IMajorRecordGetter> byEd = null!;
    static readonly Dictionary<FormKey, IDialogTopicGetter> topicOfInfo = new();
    static readonly Dictionary<FormKey, FormKey> map = new();
    static readonly Dictionary<FormKey, FormKey> kwGlobal = new();
    static readonly List<string> report = new();
    static Dictionary<string, List<(string f, Match m)>> srFiles = null!;
    static string outDir = "", srScripts = "";
    static FormKey repGlobal, stimmenOn;
    static readonly FormKey judge = new(ModKey.FromNameAndExtension("Legende.esp"), 0x800);
    static readonly FormKey gameDays = new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x000039);

    static string Ed(FormKey k) => byKey.TryGetValue(k, out var r) ? r.EditorID ?? k.ToString() : k.ToString();
    static string NewEd(string? ed) => ed == null ? "" : (ed.StartsWith("SR_") ? "LGDG_" + ed[3..] : "LGDG_" + ed);
    static string Trunc(string s, int n) => s.Length <= n ? s : s[..n];

    static Dictionary<string, List<(string f, Match m)>> VoiceFiles(string folder) => Directory.EnumerateFiles(folder, "*.*", SearchOption.AllDirectories)
        .Select(f => (f, m: Regex.Match(Path.GetFileName(f), @"_([0-9a-fA-F]{8})_(\d+)\.(fuz|xwm|wav|lip)$", RegexOptions.IgnoreCase)))
        .Where(x => x.m.Success)
        .GroupBy(x => x.m.Groups[1].Value.ToLowerInvariant()).ToDictionary(g => g.Key, g => g.ToList());

    public static int Build(string srEsp, string srVoice, string outFolder, string scripts, string? sriFolder = null)
    {
        outDir = outFolder; srScripts = scripts;
        sr = SkyrimMod.CreateFromBinaryOverlay(srEsp, SkyrimRelease.SkyrimSE);
        srKey = sr.ModKey;
        byKey = sr.EnumerateMajorRecords().ToDictionary(r => r.FormKey, r => (IMajorRecordGetter)r);
        byEd = sr.EnumerateMajorRecords().Where(r => r.EditorID != null).GroupBy(r => r.EditorID!).ToDictionary(g => g.Key, g => (IMajorRecordGetter)g.First());
        foreach (var t in sr.DialogTopics) foreach (var r in t.Responses) topicOfInfo[r.FormKey] = t;
        repGlobal = byEd["SR_Global_Reputation"].FormKey;
        stimmenOn = new FormKey(ModKey.FromNameAndExtension(Parts[0].plugin), 0x800);
        srFiles = VoiceFiles(srVoice);

        sriFolder ??= Path.Combine(Path.GetDirectoryName(Path.GetFullPath(srEsp))!, "..", "SkyrimReputationImproved");
        var sriEsp = Path.Combine(sriFolder, "Skyrim Reputation Improved.esp");
        var sriVoice = Path.Combine(sriFolder, "bsa", "sound", "voice", "skyrim reputation improved.esp");
        if (!File.Exists(sriEsp) || !Directory.Exists(sriVoice)) { Console.WriteLine($"ERROR: Skyrim Reputation Improved not found ({sriEsp}, {sriVoice})"); return 1; }
        imp = SkyrimMod.CreateFromBinaryOverlay(sriEsp, SkyrimRelease.SkyrimSE);
        impKey = imp.ModKey;
        impByKey = imp.EnumerateMajorRecords().ToDictionary(r => r.FormKey, r => (IMajorRecordGetter)r);
        impTired = imp.DialogTopics.SelectMany(t => t.Responses).Single(r => r.EditorID == "SRTTiredGoodRep");
        impFiles = VoiceFiles(sriVoice);
        var voiceOut = Path.Combine(outDir, "Voice");
        if (Directory.Exists(voiceOut)) Directory.Delete(voiceOut, true);

        vampireForms.Add(byEd["SR_Global_PlayerIsVampireRace"].FormKey);
        vampireForms.Add(byEd["SR_RQC_KEYWORD_VAMPIRE"].FormKey);
        int errors = 0;
        for (int i = 0; i < Parts.Length; i++) errors += Part(Parts[i].plugin, Parts[i].quests, i);
        errors += WriteScripts(Path.Combine(outDir, "..", "..", "source"));
        File.WriteAllLines(Path.Combine(outDir, "LegendeStimmen.report.txt"), report);
        foreach (var l in report.Where(l => !l.StartsWith("DROP")).Take(40)) Console.WriteLine(l);
        Console.WriteLine($"dropped conditions: {report.Count(l => l.StartsWith("DROP"))} (see LegendeStimmen.report.txt)");
        return errors;
    }

    static readonly HashSet<FormKey> vampireForms = new();

    // the player is taken for the Dragonborn (Greybeards' summons done, MQ105 stage 60), Alduin's bane (MQ305 done) or
    // Paarthurnax's fate is asked about; or the line itself talks of dragons / the Voice (also through its shared audio)
    static readonly FormKey[] dragonQuests = { new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0713DC), new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x03FA16) };
    static readonly FormKey mq305 = new(ModKey.FromNameAndExtension("Skyrim.esm"), 0x046EF2);
    static readonly Regex dragonWords = new(@"\b(dragon|dovah|alduin|thu'?um|greybeard|paarthurnax|miraak)", RegexOptions.IgnoreCase);
    static bool Dragonish(IDialogResponsesGetter r, IEnumerable<IConditionGetter> conds)
    {   // conds: the line's conditions as written (SRI's where SRI overrides them)
        foreach (var c in conds)
        {
            var links = c.Data.EnumerateFormLinks().Select(l => l.FormKey).ToList();
            if (links.Any(k => dragonQuests.Contains(k))) return true;
            if (links.Contains(mq305) && c is IConditionFloatGetter f && f.ComparisonValue != 0) return true;
        }
        bool Said(IDialogResponsesGetter x) => x.Responses.Any(rr => dragonWords.IsMatch(rr.Text?.String ?? ""));
        if (Said(r)) return true;
        return !r.ResponseData.IsNull && byKey.TryGetValue(r.ResponseData.FormKey, out var sh) && sh is IDialogResponsesGetter shr && Said(shr);
    }

    // SR's quest / fragment scripts of the whole-quest copies, renamed (Scriptname line and every renamed type)
    static int WriteScripts(string dir)
    {
        int err = 0;
        foreach (var old in copiedScripts)
        {
            var src = Path.Combine(srScripts, old + ".psc");
            if (!File.Exists(src)) { report.Add($"ERROR script source missing: {src}"); err++; continue; }
            var text = File.ReadAllText(src);
            foreach (var n in copiedScripts) text = Regex.Replace(text, $@"\b{Regex.Escape(n)}\b", ScriptName(n), RegexOptions.IgnoreCase);
            if (Regex.IsMatch(text, @"\bSR_\w+_Scr\b|\bSR_RQC", RegexOptions.IgnoreCase)) { report.Add($"ERROR {old}: uses SR script types"); err++; }
            File.WriteAllText(Path.Combine(dir, ScriptName(old) + ".psc"),
                $"; generated by EspBuilder --voices from Skyrim Reputation's {old}.psc (names changed for Legende)\r\n" + text);
            report.Add($"script {old} -> {ScriptName(old)}");
        }
        return err;
    }

    static bool OnSri(IConditionGetter c) =>
        c.Data.EnumerateFormLinks().Any(l => !l.IsNull && l.FormKey.ModKey == impKey)
        || (c is IConditionGlobalGetter g && g.ComparisonValue.FormKey.ModKey == impKey);

    // conditions to rewrite: SR's, or SRI's for the records in ImpConditions (minus SRI's own SRT* conditions)
    static IReadOnlyList<IConditionGetter> Source(FormKey k, IReadOnlyList<IConditionGetter> srConds, string where)
    {
        if (!ImpConditions.Contains(k.ID)) return srConds;
        if (!impByKey.TryGetValue(k, out var ir)) throw new InvalidOperationException($"SRI has no override of {k}");
        var src = ir switch
        {
            IQuestGetter q => q.DialogConditions,
            IDialogResponsesGetter d => d.Conditions,
            _ => throw new InvalidOperationException($"unexpected SRI record {k}"),
        };
        var outL = new List<Condition>();
        foreach (var cg in src)
        {
            if (OnSri(cg))
            {   // SRTExcludeToken == 0 (always true here) or "... OR SRTUnobservantNPCs == 1" (always false here, SRI default 0):
                // drop it; if it closed an OR group, the condition before it closes the group now
                report.Add($"SRI drop cond {cg.Data.GetType().Name} -> {string.Join(",", cg.Data.EnumerateFormLinks().Where(l => l.FormKey.ModKey == impKey).Select(l => impByKey.TryGetValue(l.FormKey, out var x) ? x.EditorID : l.FormKey.ToString()))} ({where})");
                if (!cg.Flags.HasFlag(Condition.Flag.OR) && outL.Count > 0 && outL[^1].Flags.HasFlag(Condition.Flag.OR))
                    outL[^1].Flags &= ~Condition.Flag.OR;
                continue;
            }
            outL.Add(cg.DeepCopy());
        }
        if (k.ID == 0x12DB42)
        {   // SRI appended "not an inn server" after the trailing location OR group (Habitation OR Dwelling OR server == 0):
            // move it in front of the location checks so it is a plain AND
            var inn = outL.Single(c => c.Data is GetInFactionConditionData f && f.Faction.Link.FormKey == new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0DEE93));
            outL.Remove(inn);
            inn.Flags &= ~Condition.Flag.OR;
            outL.Insert(outL.FindIndex(c => c.Data is LocationHasKeywordConditionData), inn);
        }
        report.Add($"SRI conditions: {where} ({srConds.Count} -> {outL.Count})");
        return outL;
    }

    static int Part(string plugin, string[] questNames, int index)
    {
        bool first = index == 0;
        var key = ModKey.FromNameAndExtension(plugin);
        var mod = new SkyrimMod(key, SkyrimRelease.SkyrimSE);
        mod.ModHeader.Author = "Claude";
        mod.ModHeader.Description = "Legende - greetings (voices from Skyrim Reputation, driven by Legende)";
        uint next = first ? 0x820u : 0x800u;
        FormKey New() => new FormKey(key, next++);

        // ---- fixed globals the DLL drives; keyword replacements (first plugin only)
        if (first)
        {
            foreach (var (id, ed, srEd) in Driven)
            {
                var g = new GlobalShort(new FormKey(key, id), SkyrimRelease.SkyrimSE) { EditorID = ed, Data = (short)(id == 0x800 ? 1 : 0) };
                mod.Globals.Add(g);
                if (srEd == null || !byEd.TryGetValue(srEd, out var src)) continue;
                if (src is IKeywordGetter) kwGlobal[src.FormKey] = g.FormKey; else map[src.FormKey] = g.FormKey;
            }
            kwGlobal[byEd["SR_RQC_KEYWORD"].FormKey] = stimmenOn;
        }

        // ---- quests, topics (+ every topic a copied line shares audio with or links to), closure of globals / lists / messages
        var quests = sr.Quests.Where(q => questNames.Contains(q.EditorID)).ToList();
        var questSet = quests.Select(q => q.FormKey).ToHashSet();
        var holder = new Quest(New(), SkyrimRelease.SkyrimSE) { EditorID = first ? "LGDG_SharedHolder" : $"LGDG_SharedHolder{index + 1}", Priority = 0 };
        mod.Quests.Add(holder);
        var topics = sr.DialogTopics.Where(t => questSet.Contains(t.Quest.FormKey)).ToList();
        var ownTopics = topics.Select(t => t.FormKey).ToHashSet();
        var pick = new Dictionary<FormKey, HashSet<FormKey>>();   // borrowed topic -> only the shared lines that are needed
        var queue = new Queue<IDialogResponsesGetter>(topics.SelectMany(t => t.Responses));
        while (queue.Count > 0)
        {
            var r = queue.Dequeue();
            if (r.ResponseData.IsNull || !topicOfInfo.TryGetValue(r.ResponseData.FormKey, out var st) || ownTopics.Contains(st.FormKey)) continue;
            if (!pick.TryGetValue(st.FormKey, out var set)) { pick[st.FormKey] = set = new(); topics.Add(st); }
            if (set.Add(r.ResponseData.FormKey)) queue.Enqueue(st.Responses.First(x => x.FormKey == r.ResponseData.FormKey));
        }
        IEnumerable<IDialogResponsesGetter> Lines(IDialogTopicGetter t) => pick.TryGetValue(t.FormKey, out var s) ? t.Responses.Where(r => s.Contains(r.FormKey)) : t.Responses;
        var lmap = new Dictionary<FormKey, FormKey>();   // dialogue of this plugin (map = shared globals / lists / messages)
        foreach (var q in quests) lmap[q.FormKey] = New();
        foreach (var t in topics) { lmap[t.FormKey] = New(); foreach (var r in Lines(t)) lmap[r.FormKey] = New(); }
        var fullSet = quests.Where(q => FullQuests.Contains(q.EditorID!)).Select(q => q.FormKey).ToHashSet();
        var branches = sr.DialogBranches.Where(b => fullSet.Contains(b.Quest.FormKey)).ToList();
        foreach (var b in branches) lmap[b.FormKey] = New();
        var copyTypes = new[] { typeof(IGlobalGetter), typeof(IFormListGetter), typeof(IMessageGetter), typeof(IPackageGetter) };
        var extra = new List<IMajorRecordGetter>();
        var scan = new List<IMajorRecordGetter>(); scan.AddRange(quests); scan.AddRange(topics.SelectMany(Lines));
        while (scan.Count > 0)
        {
            var cur = scan[^1]; scan.RemoveAt(scan.Count - 1);
            foreach (var l in cur.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey == srKey))
            {
                if (map.ContainsKey(l.FormKey) || lmap.ContainsKey(l.FormKey) || kwGlobal.ContainsKey(l.FormKey) || l.FormKey == repGlobal || vampireForms.Contains(l.FormKey)) continue;
                if (!byKey.TryGetValue(l.FormKey, out var rec)) continue;
                if (copyTypes.Any(t => t.IsInstanceOfType(rec))) { map[l.FormKey] = New(); extra.Add(rec); scan.Add(rec); }
            }
        }
        foreach (var kv in map) lmap.TryAdd(kv.Key, kv.Value);
        foreach (var rec in extra)
        {
            var c = (SkyrimMajorRecord)rec.Duplicate(map[rec.FormKey]);
            c.EditorID = NewEd(rec.EditorID);
            if (c is Message msg && !msg.Quest.IsNull && !lmap.ContainsKey(msg.Quest.FormKey)) msg.Quest.SetTo(holder.FormKey);
            c.RemapLinks(lmap);
            if (rec.FormKey.ID == ExclusionList && c is FormList xl && impByKey.TryGetValue(rec.FormKey, out var ixr) && ixr is IFormListGetter ixl)
            {   // SRI's additions (quest NPCs); SRI's 11 removals are not taken
                var added = ixl.Items.Where(i => !i.IsNull && i.FormKey.ModKey != srKey && i.FormKey.ModKey != impKey && !xl.Items.Any(x => x.FormKey == i.FormKey)).ToList();
                foreach (var i in added) xl.Items.Add(new FormLink<ISkyrimMajorRecordGetter>(i.FormKey));
                report.Add($"SRI exclusion list: +{added.Count} ({string.Join(", ", added.Select(i => i.FormKey.ToString()))})");
            }
            switch (c)
            {
                case Global g: mod.Globals.Add(g); break;
                case FormList f: mod.FormLists.Add(f); break;
                case Message m: mod.Messages.Add(m); break;
                case Package pk: mod.Packages.Add(pk); break;
            }
        }
        // "You look tired, friend." (SRI): one new shared line per plugin that copies a line using it, id after all others
        var tiredHolder = topics.FirstOrDefault(t => Lines(t).Any(r => r.FormKey.ID == TiredShared && r.FormKey.ModKey == srKey));
        FormKey? tiredKey = topics.SelectMany(Lines).Any(r => Tired.Contains(r.FormKey.ID) && r.FormKey.ModKey == srKey) ? New() : null;
        if (tiredKey != null && tiredHolder == null) throw new InvalidOperationException($"{plugin}: no topic with SR's shared 'You look tired.' line");

        // ---- condition rewriting
        int dropped = 0, repl = 0, kwRepl = 0, vampRepl = 0;
        List<Condition> Rewrite(IReadOnlyList<IConditionGetter> src, string where)
        {
            var outL = new List<Condition>();
            foreach (var cg in src)
            {
                var c = cg.DeepCopy();
                var vf = c.Data switch
                {
                    GetGlobalValueConditionData g0 => g0.Global.Link.FormKey,
                    HasMagicEffectKeywordConditionData k0 => k0.Keyword.Link.FormKey,
                    _ => FormKey.Null,
                };
                if (vampireForms.Contains(vf) && c is ConditionFloat vc)
                {   // SR's 0/1 test -> which of "not vampire" / "vampire" passes, then the matching vanilla test
                    bool Pass(float b) => vc.CompareOperator switch
                    {
                        CompareOperator.EqualTo => b == vc.ComparisonValue, CompareOperator.NotEqualTo => b != vc.ComparisonValue,
                        CompareOperator.GreaterThan => b > vc.ComparisonValue, CompareOperator.GreaterThanOrEqualTo => b >= vc.ComparisonValue,
                        CompareOperator.LessThan => b < vc.ComparisonValue, _ => b <= vc.ComparisonValue,
                    };
                    bool yes = Pass(1), no = Pass(0);
                    if (yes != no)
                    {
                        var d = new GetVMQuestVariableConditionData { RunOnType = Condition.RunOnType.Subject, VariableName = "::VampireStatus_var" };
                        d.Quest.Link.SetTo(playerVampireQuest);
                        outL.Add(new ConditionFloat { CompareOperator = yes ? CompareOperator.GreaterThanOrEqualTo : CompareOperator.LessThan, ComparisonValue = 1, Flags = vc.Flags, Data = d });
                    }
                    else
                    {   // always / never true: same shape with the module switch (0/1)
                        var d = new GetGlobalValueConditionData { RunOnType = Condition.RunOnType.Subject };
                        d.Global.Link.SetTo(stimmenOn);
                        outL.Add(new ConditionFloat { CompareOperator = yes ? CompareOperator.GreaterThan : CompareOperator.EqualTo, ComparisonValue = -1, Flags = vc.Flags, Data = d });
                    }
                    vampRepl++;
                    continue;
                }
                if (c.Data is GetGlobalValueConditionData gv && gv.Global.Link.FormKey == repGlobal && c is ConditionFloat cf)
                {
                    var d = new GetFactionRankConditionData { RunOnType = Condition.RunOnType.Subject };
                    d.Faction.Link.SetTo(judge);
                    outL.Add(new ConditionFloat { CompareOperator = cf.CompareOperator, ComparisonValue = cf.ComparisonValue, Flags = cf.Flags, Data = d });
                    repl++;
                    continue;
                }
                if (c.Data is HasMagicEffectKeywordConditionData mk && kwGlobal.TryGetValue(mk.Keyword.Link.FormKey, out var kg) && c is ConditionFloat kf)
                {
                    var d = new GetGlobalValueConditionData { RunOnType = Condition.RunOnType.Subject };
                    d.Global.Link.SetTo(kg);
                    outL.Add(new ConditionFloat { CompareOperator = kf.CompareOperator, ComparisonValue = kf.ComparisonValue, Flags = kf.Flags, Data = d });
                    kwRepl++;
                    continue;
                }
                var bad = c.Data.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey == srKey && !lmap.ContainsKey(l.FormKey)).ToList();
                if (c is ConditionGlobal cgl && cgl.ComparisonValue.FormKey.ModKey == srKey && !lmap.ContainsKey(cgl.ComparisonValue.FormKey)) bad.Add(cgl.ComparisonValue);
                if (bad.Count > 0)
                {
                    dropped++;
                    report.Add($"DROP cond {c.Data.GetType().Name} -> {string.Join(",", bad.Select(b => Ed(b.FormKey)))} ({where}){(c.Flags.HasFlag(Condition.Flag.OR) ? " [OR]" : "")}");
                    if (c.Flags.HasFlag(Condition.Flag.OR))
                    {   // keep the OR chain the same shape: an alternative that is never true
                        var d = new GetGlobalValueConditionData { RunOnType = Condition.RunOnType.Subject };
                        d.Global.Link.SetTo(stimmenOn);
                        outL.Add(new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = -1, Flags = c.Flags, Data = d });
                    }
                    continue;
                }
                c.RemapLinks(lmap);
                outL.Add(c);
            }
            return outL;
        }

        // ---- fragments: read SR's TIF sources to know what each did
        var frag = new Dictionary<string, int>();
        DialogResponsesAdapter? Fragment(IDialogResponsesGetter r, bool full)
        {
            var vm = r.VirtualMachineAdapter;
            if (vm?.ScriptFragments == null) return null;
            if (full)
            {   // whole-quest copy: SR's fragment script under a Legende name (properties remapped with the record)
                var a = (DialogResponsesAdapter)vm.DeepCopy();
                foreach (var sc in a.Scripts) { copiedScripts.Add(sc.Name); sc.Name = ScriptName(sc.Name); }
                if (a.ScriptFragments != null)
                {
                    copiedScripts.Add(a.ScriptFragments.FileName);
                    a.ScriptFragments.FileName = ScriptName(a.ScriptFragments.FileName);
                    foreach (var f in new[] { a.ScriptFragments.OnBegin, a.ScriptFragments.OnEnd }) if (f != null) f.ScriptName = ScriptName(f.ScriptName);
                }
                frag["copied"] = frag.GetValueOrDefault("copied") + 1;
                return a;
            }
            var file = Path.Combine(srScripts, vm.ScriptFragments.FileName + ".psc");
            var src = File.Exists(file) ? File.ReadAllText(file) : "";
            ScriptEntry? se = null;
            var m = Regex.Match(src, @"SR_WiComment_(Good|Bad)\.Commented\((\d)\)");
            if (m.Success && RepeatDays.TryGetValue($"{m.Groups[1].Value}:{m.Groups[2].Value}", out var rd) && byEd.TryGetValue(rd.global, out var gsrc) && lmap.TryGetValue(gsrc.FormKey, out var gnew))
            {
                se = new ScriptEntry { Name = "LGD_TIF_Repeat", Properties = {
                    new ScriptObjectProperty { Name = "NextAllowed", Object = new FormLink<ISkyrimMajorRecordGetter>(gnew) },
                    new ScriptObjectProperty { Name = "GameDaysPassed", Object = new FormLink<ISkyrimMajorRecordGetter>(gameDays) },
                    new ScriptFloatProperty { Name = "Days", Data = rd.days } } };
            }
            else if (Regex.IsMatch(src, @"SR_Global_WiComment_IntimidationPackage_Bool\.SetValue\(1\)") && byEd.TryGetValue("SR_Global_WiComment_IntimidationPackage_Bool", out var ib) && lmap.TryGetValue(ib.FormKey, out var ibn))
            {
                se = new ScriptEntry { Name = "LGD_TIF_SetGlobal", Properties = {
                    new ScriptObjectProperty { Name = "Target", Object = new FormLink<ISkyrimMajorRecordGetter>(ibn) },
                    new ScriptFloatProperty { Name = "Value", Data = 1 } } };
            }
            else if (Regex.IsMatch(src, @"SetPlayerResistingArrest"))
            {
                var msgProp = vm.Scripts.SelectMany(s => s.Properties).OfType<IScriptObjectPropertyGetter>().FirstOrDefault();
                if (msgProp != null && lmap.TryGetValue(msgProp.Object.FormKey, out var mnew))
                    se = new ScriptEntry { Name = "LGD_TIF_GuardBeast", Properties = {
                        new ScriptObjectProperty { Name = "Warning", Object = new FormLink<ISkyrimMajorRecordGetter>(mnew) } } };
            }
            else if (Regex.IsMatch(src, @"SetForswornTempEnemy\(\)"))
                se = new ScriptEntry { Name = "LGD_TIF_ForswornHostile" };   // SR: temp enemy + the speaker attacks
            else if (Regex.IsMatch(src, @"SendAssaultAlarm\(\)"))
                se = new ScriptEntry { Name = "LGD_TIF_Assault" };           // SR: guards / Vigilants attack the vampire
            var kind = se?.Name ?? "dropped";
            frag[kind] = frag.GetValueOrDefault(kind) + 1;
            if (se == null) return null;
            return new DialogResponsesAdapter
            {
                Scripts = { se },
                ScriptFragments = new ScriptFragments { FileName = se.Name, OnEnd = new ScriptFragment { ScriptName = se.Name, FragmentName = "Fragment_0" } },
            };
        }

        // ---- copy quests
        foreach (var q in quests.Where(q => fullSet.Contains(q.FormKey)))
        {   // whole quest: stages, aliases, objectives, scripts (renamed), dialogue conditions rewritten
            var nq = (Quest)q.Duplicate(lmap[q.FormKey]);
            nq.EditorID = NewEd(q.EditorID);
            nq.DialogConditions.Clear();
            nq.DialogConditions.AddRange(Rewrite(q.DialogConditions, q.EditorID!));
            nq.RemapLinks(lmap);
            // the join override's forced Kodlak alias could not fill while another quest held him reserved, so Start() failed
            // (seen 19./20.12., Start() -> False). SR's reparations alias already allows reserved references; this one now too.
            if (q.EditorID == "SR_Companions_JoinOverride")
            {
                foreach (var al in nq.Aliases) al.Flags = (al.Flags ?? 0) | QuestAlias.Flag.AllowReserved;
                // SR starts it from a story manager node (change location, player in Jorrvaskr's basement). A quest with a
                // story manager event cannot be started by script (Start() -> False, seen 20.12.); Legende starts it from
                // the DLL (Letters.cpp JoinOverride, same basement condition), so the copy has no event and no event conditions.
                nq.Event = null;
                nq.EventConditions.Clear();
            }
            if (nq.VirtualMachineAdapter is { } qvm)
            {
                foreach (var sc in qvm.Scripts) { copiedScripts.Add(sc.Name); sc.Name = ScriptName(sc.Name); }
                foreach (var f in qvm.Fragments) f.ScriptName = ScriptName(f.ScriptName);
                foreach (var al in qvm.Aliases) foreach (var sc in al.Scripts) { copiedScripts.Add(sc.Name); sc.Name = ScriptName(sc.Name); }
            }
            mod.Quests.Add(nq);
        }
        foreach (var b in branches)
        {
            var nb = (DialogBranch)b.Duplicate(lmap[b.FormKey]);
            nb.EditorID = NewEd(b.EditorID);
            nb.RemapLinks(lmap);
            mod.DialogBranches.Add(nb);
        }
        foreach (var q in quests.Where(q => !fullSet.Contains(q.FormKey)))
        {
            var nq = new Quest(lmap[q.FormKey], SkyrimRelease.SkyrimSE)
            {
                EditorID = NewEd(q.EditorID), Priority = q.Priority, Type = q.Type,
                Flags = q.Flags | Quest.Flag.StartGameEnabled,
            };
            nq.DialogConditions.AddRange(Rewrite(Source(q.FormKey, q.DialogConditions, q.EditorID!), q.EditorID!));
            mod.Quests.Add(nq);
        }
        // ---- 1.3.4 (Nexus, Alternate Start): lines that take the player for the Dragonborn / Alduin's bane, or talk of
        // dragons, all behind SR's own "Dragonborn comments" switch (LGDG_MCM_DragonbornComments, driven by LegendeCore.dll)
        var dbSr = byEd["SR_MCM_DragonbornComments"].FormKey;
        if (!map.TryGetValue(dbSr, out var dbGlobal)) throw new InvalidOperationException($"{plugin}: SR_MCM_DragonbornComments was not copied");
        int dragonGated = 0;
        // ---- copy topics and infos, voice rename list
        var voiceMap = new List<(Dictionary<string, List<(string f, Match m)>> files, string oldId, string newBase)>();
        int unlinked = 0, saluted = 0, sriData = 0, idleNear = 0;
        foreach (var t in topics)
        {
            var nt = (DialogTopic)t.Duplicate(lmap[t.FormKey]);
            nt.EditorID = NewEd(t.EditorID);
            nt.Responses.Clear();
            bool own = questSet.Contains(t.Quest.FormKey);
            nt.Quest.SetTo(own ? lmap[t.Quest.FormKey] : holder.FormKey);
            bool fullTopic = own && fullSet.Contains(t.Quest.FormKey);
            if (fullTopic && !t.Branch.IsNull && lmap.TryGetValue(t.Branch.FormKey, out var nbk)) nt.Branch.SetTo(nbk); else nt.Branch.Clear();
            var qEd = own ? NewEd(Ed(t.Quest.FormKey)) : holder.EditorID!;
            foreach (var r in Lines(t))
            {
                var nr = (DialogResponses)r.Duplicate(lmap[r.FormKey]);
                // every line gets an editor id: in the game (20.12.) the lines without one never reached their topic
                // (0 infos on every Hello/Idle/Goodbye topic, the SharedInfo lines with ids were all there)
                nr.EditorID = r.EditorID == null ? $"LGDG_{Path.GetFileNameWithoutExtension(plugin).Replace("Legende", "")}_I{lmap[r.FormKey].ID:X3}" : NewEd(r.EditorID);
                nr.Conditions.Clear();
                var where = $"{t.EditorID}/{r.FormKey.ID:X6}";
                nr.Conditions.AddRange(Rewrite(Source(r.FormKey, r.Conditions, where), where));
                if (t.Subtype == DialogTopic.SubtypeEnum.Idle)
                {   // 1.3.1 (Nexus 25./29.12.): Idle lines are said unprompted, from any distance and right after a cell
                    // loads; SR's reuse greetings like "Can I help you?", so people seemed to address the player from far away.
                    // Only near the player now. First and without OR, so it is ANDed with SR's OR groups.
                    var d = new GetDistanceConditionData { RunOnType = Condition.RunOnType.Subject };
                    d.Target.Link.SetTo(playerRef);
                    nr.Conditions.Insert(0, new ConditionFloat { CompareOperator = CompareOperator.LessThan, ComparisonValue = IdleNear, Data = d });
                    idleNear++;
                }
                if (Dragonish(r, nr.Conditions) && !nr.Conditions.Any(c => c.Data is GetGlobalValueConditionData g && g.Global.Link.FormKey == dbGlobal))
                {   // first and without OR: ANDed with SR's OR groups
                    var d = new GetGlobalValueConditionData { RunOnType = Condition.RunOnType.Subject };
                    d.Global.Link.SetTo(dbGlobal);
                    nr.Conditions.Insert(0, new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = 1, Data = d });
                    dragonGated++;
                }
                nr.VirtualMachineAdapter = Fragment(r, fullTopic);
                if (Salute.Contains(r.FormKey.ID))
                    foreach (var resp in nr.Responses)
                    {   // SRI: salute instead of the emotion animation (vanilla IdleSalute instead of SRI's copy)
                        resp.SpeakerIdleAnimation.SetTo(idleSalute);
                        resp.Flags &= ~DialogResponse.Flag.UseEmotionAnimation;
                        saluted++;
                    }
                if (ImpEmotion.Contains(r.FormKey.ID) && impByKey[r.FormKey] is IDialogResponsesGetter ie)
                    for (int i = 0; i < nr.Responses.Count && i < ie.Responses.Count; i++) { nr.Responses[i].Emotion = ie.Responses[i].Emotion; sriData++; }
                if (Tired.Contains(r.FormKey.ID) && tiredKey is FormKey tk0)
                {
                    if (nr.ResponseData.FormKey != new FormKey(srKey, TiredShared)) throw new InvalidOperationException($"{where}: expected SR's 'You look tired.'");
                    nr.ResponseData.SetTo(tk0);
                    sriData++;
                }
                nr.RemapLinks(lmap);
                unlinked += nr.LinkTo.RemoveAll(l => l.FormKey.ModKey == srKey);
                if (nr.PreviousDialog.FormKeyNullable is FormKey pk && pk.ModKey == srKey) { nr.PreviousDialog.Clear(); unlinked++; }  // ordering link to a line not copied
                if (nr.Topic.FormKeyNullable is FormKey tk && tk.ModKey == srKey) { nr.Topic.Clear(); unlinked++; }  // TPIC link to a topic not copied
                nt.Responses.Add(nr);
                if (r.Responses.Count > 0)
                    voiceMap.Add((srFiles, $"{r.FormKey.ID:x8}", $"{Trunc(qEd, 10)}_{Trunc(nt.EditorID ?? "", 15)}_{lmap[r.FormKey].ID:X8}"));
            }
            if (t == tiredHolder && tiredKey is FormKey tiredK)
            {   // SRI's new shared line, appended to the topic that holds SR's "You look tired."
                var nr = (DialogResponses)impTired.Duplicate(tiredK);
                nr.EditorID = "LGDG_TiredGoodRep";
                nr.Conditions.Clear();
                nr.Conditions.AddRange(Rewrite(impTired.Conditions, $"{t.EditorID}/SRTTiredGoodRep"));
                nr.VirtualMachineAdapter = null;
                nr.Topic.Clear(); nr.PreviousDialog.Clear(); nr.ResponseData.Clear(); nr.LinkTo.Clear();
                nt.Responses.Add(nr);
                voiceMap.Add((impFiles, $"{impTired.FormKey.ID:x8}", $"{Trunc(qEd, 10)}_{Trunc(nt.EditorID ?? "", 15)}_{tiredK.ID:X8}"));
            }
            mod.DialogTopics.Add(nt);
        }

        // ---- leftover SR links anywhere = error
        int left = 0;
        foreach (var rec in mod.EnumerateMajorRecords())
            foreach (var l in rec.EnumerateFormLinks().Where(l => !l.IsNull && (l.FormKey.ModKey == srKey || l.FormKey.ModKey == impKey)))
            { left++; if (left < 30) report.Add($"LEFT {plugin} {rec.EditorID ?? rec.FormKey.ToString()} -> {Ed(l.FormKey)}"); }

        int count = mod.EnumerateMajorRecords().Count();
        bool esl = next <= 0x1000;
        if (!esl) { report.Add($"ERROR {plugin}: {count} records do not fit into an ESL"); left++; }
        mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;
        mod.ModHeader.Stats.NextFormID = next;
        mod.ModHeader.Stats.Version = 1.7f;  // header 1.70: 1.5.97-1.6.640 skip (or crash on) 1.71 plugins without BEES; all ids are >= 0x800
        Console.WriteLine($"{plugin}: next 0x{next:X}; topics by quest: " + string.Join(", ", topics.GroupBy(t => Ed(t.Quest.FormKey)).Select(g => $"{g.Key} {g.Count()}t/{g.Sum(x => x.Responses.Count)}i")));
        var order = new[] { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm", "Legende.esp" }
            .Concat(Parts.Take(index).Select(p => p.plugin)).Select(n => ModKey.FromNameAndExtension(n)).ToList();
        var masters = mod.EnumerateMajorRecords().SelectMany(r => r.EnumerateFormLinks()).Where(l => !l.IsNull && l.FormKey.ModKey != key).Select(l => l.FormKey.ModKey.FileName.String).Distinct().OrderBy(x => x);
        if (esl) mod.WriteToBinary(Path.Combine(outDir, plugin), new Mutagen.Bethesda.Plugins.Binary.Parameters.BinaryWriteParameters { MastersListOrdering = new Mutagen.Bethesda.Plugins.Binary.Parameters.MastersListOrderingByLoadOrder(order) });

        // ---- voice files
        int copied = 0, silent = 0;
        foreach (var (src, oldId, newBase) in voiceMap)
        {
            if (!src.TryGetValue(oldId, out var files)) { silent++; continue; }
            foreach (var (f, m) in files)
            {
                var vt = Path.GetFileName(Path.GetDirectoryName(f)!);
                var dst = Path.Combine(outDir, "Voice", plugin, vt, $"{newBase}_{m.Groups[2].Value}.{m.Groups[3].Value.ToLowerInvariant()}");
                Directory.CreateDirectory(Path.GetDirectoryName(dst)!);
                File.Copy(f, dst, true);
                copied++;
            }
        }
        report.Add($"{plugin}: {count} records, ids 0x800..0x{next - 1:X}, {(esl ? "ESL" : "TOO BIG")}; quests {quests.Count}, topics {topics.Count}, voiced infos {voiceMap.Count}, copied globals/lists/messages {extra.Count}");
        report.Add($"   masters: {string.Join(", ", masters)}");
        report.Add($"   conditions: reputation->faction rank {repl}, keyword->global {kwRepl}, vampire->VampireStatus {vampRepl}, dropped {dropped}; removed links to other SR topics {unlinked}; leftover SR links {left}");
        report.Add($"   fragments: {string.Join(", ", frag.Select(kv => $"{kv.Key} {kv.Value}"))}; voice files copied {copied}, voiced infos without SR audio {silent}");
        report.Add($"   SRI: salute responses {saluted}, emotion / tired-line changes {sriData}, new tired line {(tiredKey is FormKey tkr ? $"0x{tkr.ID:X} in {tiredHolder!.EditorID}" : "-")}");
        report.Add($"   Idle lines only within {IdleNear} units of the player: {idleNear}");
        report.Add($"{plugin}: {dragonGated} lines behind the Dragonborn comments switch");
        Console.WriteLine($"{Path.GetFileName(plugin)}: idle lines limited to {IdleNear} units: {idleNear}");
        return left == 0 ? 0 : 1;
    }
}
