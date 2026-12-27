// Legende - builds LegendeWelt.esp (ESL flagged): the town herald (data/herald.json), Skyrim Reputation's courier
// letters (books; data/letters.json says when LegendeCore.dll sends which one) and Real Estate's property signs
// (Estates.cs; data/estates.json lists the properties for LegendeCore.dll).
// Usage: WeltBuilder <Skyrim Data folder> <project folder> <out folder>
//          writes <out>\LegendeWelt.esp, <out>\Sound\Voice\LegendeWelt.esp\LGD_HeraldVoice\*.xwm,
//          <out>\meshes|textures\...\FaceGenData\...\LegendeWelt.esp\000008A0.* (face of the cloned NPC),
//          <out>\meshes\Legende\EstateSign.nif + <out>\textures\Legende\ES\*.dds (checked, kept in esp\welt),
//          <out>\LegendeWelt.report.txt, <project>\data\letters.json and <project>\data\estates.json
//        WeltBuilder --verify <LegendeWelt.esp> [Skyrim Data folder]
//        WeltBuilder --dumpsr <SkyrimReputation_SSE.esp> <Skyrim Data folder>   (books, courier quests, story manager)
//
// Form layout (LegendeCore.dll and LGD_Herald.psc use these local ids, keep them stable):
//   0x8A0 NPC LGD_Herald            clone of WERoadCourierNord (Nord, has FaceGen in the vanilla BSA), fine clothes
//   0x8A1 VTYP LGD_HeraldVoice      male, no default dialogue
//   0x8A2 QUST LGD_HeraldQuest      start game enabled, priority 50, owns all herald dialogue
//   0x8A3 PACK LGD_HeraldSandbox    DefaultSandboxCurrentLocation256 -> sandbox 400 around where the package started
//   0x8B0 + i DIAL news topic of herald.json category i (fallback "quiet" last), said by LGD_Herald.Cry via Say()
//   0x8C0 + i GLOB LGD_TitleOffer<i> (proclamations order): 0 owned / not offered, 1 needs fame, 2 can buy, 3 too poor
//   0x900..   BOOK LGD_Letter_*      Skyrim Reputation's courier letters (data/letters.json "book")
//   0xA00..   shop branch, shop / title / exit topics, all dialogue infos
//   0xC00..   BOOK LGD_Contract_*    contract letters from the Jarl / Companions / Thieves Guild (Contracts.cs)
//   0xB00     ACTI LGD_EstateSign, 0xB10 + i REFR estate signs (see Estates.cs), WRLD / persistent CELL overrides
using System.Text.Json;
using System.Text.Json.Nodes;
using Mutagen.Bethesda;
using Mutagen.Bethesda.Archives;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Binary.Parameters;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;

if (args.Length == 0) { Console.WriteLine("usage: WeltBuilder <Skyrim Data> <project> <out> | --verify <esp> [Data] | --dumpsr <SR esp> <Data>"); return 1; }
if (args[0] == "--dumpsr") { Dump.SR(args[1], args[2]); return 0; }
if (Dump.Tools(args)) return 0;
if (args[0] == "--verify") return Verify(args[1], args.Length > 2 ? args[2] : @"C:\Steam\steamapps\common\Skyrim Special Edition\Data");

var dataDir = args[0];
var projDir = args[1];
var outDir = args[2];
Directory.CreateDirectory(outDir);
var report = new List<string>();
var key = ModKey.FromNameAndExtension("LegendeWelt.esp");
var mod = new SkyrimMod(key, SkyrimRelease.SkyrimSE);
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;
mod.ModHeader.Author = "Claude";
mod.ModHeader.Description = "Legende - world: town crier (title sale), courier letters from Skyrim Reputation, property signs taken over from Real Estate";
FormKey K(uint id) => new(key, id);
uint next = 0xA00;
FormKey New() => K(next++);

using var skyrim = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(dataDir, "Skyrim.esm"), SkyrimRelease.SkyrimSE);
var herald = JsonNode.Parse(File.ReadAllText(Path.Combine(projDir, "data", "herald.json")))!;
var titles = JsonNode.Parse(File.ReadAllText(Path.Combine(projDir, "data", "titles.json")))!["titles"]!.AsArray();

// ---------------------------------------------------------------- voice, NPC, package, quest
var voice = new VoiceType(K(0x8A1), SkyrimRelease.SkyrimSE) { EditorID = "LGD_HeraldVoice" };  // male, no default dialogue
mod.VoiceTypes.Add(voice);

var sandboxSrc = skyrim.Packages.First(p => p.EditorID == "DefaultSandboxCurrentLocation256");
var sandbox = (Package)sandboxSrc.Duplicate(K(0x8A3));
sandbox.EditorID = "LGD_HeraldSandbox";
sandbox.OwnerQuest.Clear();
foreach (var k in sandbox.Data.Keys.ToList())
    if (sandbox.Data[k] is PackageDataLocation l)
        sandbox.Data[k] = new PackageDataLocation { Name = l.Name, Flags = l.Flags, Location = new LocationTargetRadius { Target = new LocationFallback { Type = LocationTargetRadius.LocationType.NearPackageStart }, Radius = 400 } };
// a town crier stands and walks about: no grindstone, bench, bed or meal (22.12.: he sat at Warmaiden's grindstone)
var noFurniture = new[] { "Allow Sitting", "Allow Special Furniture", "Allow Sleeping", "Allow Eating" };
// the input names live in the package template (the package itself only stores values by index)
var tmpl = skyrim.Packages.First(p => p.FormKey == sandboxSrc.PackageTemplate.FormKey);
string InputName(sbyte k) => tmpl.Data.TryGetValue(k, out var t) ? t.Name?.ToString() ?? "" : "";
foreach (var k in sandbox.Data.Keys.ToList())
    if (sandbox.Data[k] is PackageDataBool b && noFurniture.Contains(InputName(k)))
        b.Data = false;
report.Add("PACK LGD_HeraldSandbox: " + string.Join(", ", sandbox.Data.Where(kv => kv.Value is PackageDataBool).Select(kv => $"{InputName(kv.Key)}={((PackageDataBool)kv.Value).Data}")));
mod.Packages.Add(sandbox);

const string NpcTemplate = "WERoadCourierNord";
var npcSrc = skyrim.Npcs.First(n => n.EditorID == NpcTemplate);
var npc = (Npc)npcSrc.Duplicate(K(0x8A0));
npc.EditorID = "LGD_Herald";
npc.Name = "Herald";
npc.ShortName = "Herald";
npc.Voice.SetTo(voice);
npc.Factions.Clear();                          // WE courier faction (ties him to the world-encounter quest)
npc.Packages.Clear();
npc.Packages.Add(sandbox.ToLink());
npc.Items = null;                              // courier letters / gold of the road courier
npc.DeathItem.Clear();
npc.VirtualMachineAdapter = null;
npc.DefaultOutfit.SetTo(skyrim.Outfits.First(o => o.EditorID == "FineClothesOutfit01WithHat").FormKey);
npc.Configuration.Flags &= ~(NpcConfiguration.Flag.Essential | NpcConfiguration.Flag.Unique);
npc.Configuration.Flags |= NpcConfiguration.Flag.Protected;
mod.Npcs.Add(npc);
report.Add($"NPC LGD_Herald <- {NpcTemplate} {npcSrc.FormKey}: race {npcSrc.Race.FormKey}, outfit FineClothesOutfit01WithHat, Protected, factions/items/scripts removed, package LGD_HeraldSandbox");

var quest = new Quest(K(0x8A2), SkyrimRelease.SkyrimSE)
{
    EditorID = "LGD_HeraldQuest", Priority = 50, Flags = Quest.Flag.StartGameEnabled, Type = Quest.TypeEnum.None, Name = "Legende Herald",
};
mod.Quests.Add(quest);

// ---------------------------------------------------------------- dialogue helpers
Condition IsHerald()
{
    var d = new GetIsIDConditionData { RunOnType = Condition.RunOnType.Subject };
    d.Object.Link.SetTo(npc.FormKey);
    return new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = 1, Data = d };
}
Condition Glob(FormKey g, CompareOperator op, float v, bool or = false)
{
    var d = new GetGlobalValueConditionData { RunOnType = Condition.RunOnType.Subject };
    d.Global.Link.SetTo(g);
    var c = new ConditionFloat { CompareOperator = op, ComparisonValue = v, Data = d };
    if (or) c.Flags |= Condition.Flag.OR;
    return c;
}
DialogTopic Topic(FormKey fk, string ed, string? name, DialogBranch? branch = null)
{
    var t = new DialogTopic(fk, SkyrimRelease.SkyrimSE)
    {
        EditorID = ed, Priority = 50, Category = DialogTopic.CategoryEnum.Topic, Subtype = DialogTopic.SubtypeEnum.Custom,
        SubtypeName = new RecordType("CUST"),
    };
    if (name != null) t.Name = name;
    t.Quest.SetTo(quest);
    if (branch != null) t.Branch.SetTo(branch);
    mod.DialogTopics.Add(t);
    return t;
}
var voiceMap = new List<(DialogTopic topic, DialogResponses info, string[] lines)>();
DialogResponses Info(DialogTopic t, string[] lineIds, string[] texts, params Condition[] conds)
{
    var r = new DialogResponses(New(), SkyrimRelease.SkyrimSE) { Flags = new DialogResponseFlags() };
    for (int i = 0; i < texts.Length; i++)
        r.Responses.Add(new DialogResponse { Text = texts[i], ResponseNumber = (byte)(i + 1), Emotion = Emotion.Neutral, EmotionValue = 50 });
    r.Conditions.AddRange(conds);
    t.Responses.Add(r);
    if (lineIds.Length > 0) voiceMap.Add((t, r, lineIds));
    return r;
}

// ---------------------------------------------------------------- news topics 0x8B0 + category (fallback last)
var cats = herald["categories"]!.AsArray().Select(c => (id: (string)c!["id"]!, lines: c["lines"]!.AsArray().Select(x => (string)x!).ToArray())).ToList();
cats.Add(((string)herald["fallback"]!["id"]!, herald["fallback"]!["lines"]!.AsArray().Select(x => (string)x!).ToArray()));
for (int c = 0; c < cats.Count; c++)
{
    var t = Topic(K(0x8B0 + (uint)c), $"LGD_HeraldNews{c:D2}", null);
    for (int j = 0; j < cats[c].lines.Length; j++)
    {
        var r = Info(t, new[] { $"news_{cats[c].id}_{j + 1}" }, new[] { cats[c].lines[j] }, IsHerald());
        r.Flags!.Flags |= DialogResponses.Flag.Random;
    }
    if (t.Responses.Count > 0) t.Responses[^1].Flags!.Flags |= DialogResponses.Flag.RandomEnd;
    report.Add($"news topic {t.FormKey.ID:X3} {t.EditorID}: {cats[c].id}, {cats[c].lines.Length} lines");
}

// ---------------------------------------------------------------- title shop
var shop = herald["shop"]!.AsArray().ToDictionary(s => (string)s!["id"]!, s => (string)s!["text"]!);
var procl = herald["proclamations"]!.AsArray().ToList();
var offers = new List<FormKey>();
for (int i = 0; i < procl.Count; i++)
{
    var g = new GlobalFloat(K(0x8C0 + (uint)i), SkyrimRelease.SkyrimSE) { EditorID = $"LGD_TitleOffer{i}", Data = 0 };
    mod.Globals.Add(g);
    offers.Add(g.FormKey);
}
var branch = new DialogBranch(New(), SkyrimRelease.SkyrimSE) { EditorID = "LGD_HeraldShopBranch", Category = DialogBranch.CategoryType.Player, Flags = DialogBranch.Flag.TopLevel };
branch.Quest.SetTo(quest);
mod.DialogBranches.Add(branch);
var shopTopic = Topic(New(), "LGD_HeraldShop", "I'd like to buy a title.", branch);
branch.StartingTopic.SetTo(shopTopic);
var greetConds = new List<Condition> { IsHerald() };
for (int i = 0; i < offers.Count; i++) greetConds.Add(Glob(offers[i], CompareOperator.NotEqualTo, 0, i < offers.Count - 1));
var greet = Info(shopTopic, new[] { "shop_greet" }, new[] { shop["shop_greet"] }, greetConds.ToArray());
var noneConds = new List<Condition> { IsHerald() };
noneConds.AddRange(offers.Select(o => Glob(o, CompareOperator.EqualTo, 0)));
Info(shopTopic, new[] { "shop_none" }, new[] { shop["shop_none"] }, noneConds.ToArray());

for (int i = 0; i < procl.Count; i++)
{
    var id = (string)procl[i]!["title"]!;
    var nameEn = (string)procl[i]!["nameEn"]!;
    var tdef = titles.FirstOrDefault(x => (string?)x!["id"] == id) ?? throw new Exception($"title {id} not in titles.json");
    var price = (int)tdef["price"]!;
    var t = Topic(New(), $"LGD_HeraldTitle{i:D2}", $"Proclaim me {nameEn}. ({price} gold)", branch);
    var buy = Info(t, new[] { $"title_{id}", "shop_done" }, new[] { (string)procl[i]!["text"]!, shop["shop_done"] }, IsHerald(), Glob(offers[i], CompareOperator.EqualTo, 2));
    buy.VirtualMachineAdapter = new DialogResponsesAdapter
    {
        Scripts = { new ScriptEntry { Name = "LGD_TIF_BuyTitle", Properties = { new ScriptIntProperty { Name = "TitleIndex", Data = i } } } },
        ScriptFragments = new ScriptFragments { FileName = "LGD_TIF_BuyTitle", OnEnd = new ScriptFragment { ScriptName = "LGD_TIF_BuyTitle", FragmentName = "Fragment_0" } },
    };
    Info(t, new[] { "shop_unknown" }, new[] { shop["shop_unknown"] }, IsHerald(), Glob(offers[i], CompareOperator.EqualTo, 1));
    Info(t, new[] { "shop_poor" }, new[] { shop["shop_poor"] }, IsHerald(), Glob(offers[i], CompareOperator.EqualTo, 3));
    greet.LinkTo.Add(new FormLink<IDialogGetter>(t.FormKey));
    report.Add($"title topic {t.FormKey.ID:X3} {t.EditorID}: \"{t.Name}\" global LGD_TitleOffer{i} ({offers[i].ID:X3})");
}
var exit = Topic(New(), "LGD_HeraldShopExit", "Never mind.", branch);
var bye = Info(exit, Array.Empty<string>(), Array.Empty<string>(), IsHerald());
bye.Flags!.Flags |= DialogResponses.Flag.Goodbye;
greet.LinkTo.Add(new FormLink<IDialogGetter>(exit.FormKey));

// ---------------------------------------------------------------- courier letters (Skyrim Reputation books)
var srEsp = Path.Combine(projDir, "vendor", "SkyrimReputation", "SkyrimReputation_SSE.esp");
using var sr = SkyrimMod.CreateFromBinaryOverlay(srEsp, SkyrimRelease.SkyrimSE);
var srBooks = sr.Books.Where(b => b.EditorID != null).ToDictionary(b => b.EditorID!);
var bookIds = new Dictionary<string, FormKey>();
const string Reparations = "LegendeStimmen5.esp|LGDG_Companions_Reparations";   // EspBuilder --voices copy of SR_Companions_Reparations
uint bookNext = 0x900;
foreach (var ed in LetterTable.All.Select(l => l.Book).Distinct())
{
    var src = srBooks[ed];
    var b = (Book)src.Duplicate(K(bookNext++));
    b.EditorID = "LGD_Letter_" + ed["SR_Note_".Length..];
    var scripts = src.VirtualMachineAdapter?.Scripts.Select(s => s.Name).ToList() ?? new();
    b.VirtualMachineAdapter = null;
    mod.Books.Add(b);
    bookIds[ed] = b.FormKey;
    report.Add($"book {b.FormKey.ID:X3} {b.EditorID} \"{b.Name}\" <- {ed} {src.FormKey}; dropped scripts: {string.Join(", ", scripts)}");
}
if (bookNext > 0xA00) throw new Exception("letters overflow into 0xA00");
report.Add($"SR books not taken: {string.Join(", ", srBooks.Keys.Where(k => !bookIds.ContainsKey(k)))}");

// contracts from the Jarl and the guilds (Contracts.cs; native/src/Contracts.cpp sends them): look of a courier note
{
    var look = srBooks[LetterTable.All.First().Book];
    foreach (var (id, ed, name, text) in ContractBooks.All())
    {
        var b = (Book)look.Duplicate(K(id));
        b.EditorID = ed;
        b.Name = name;
        b.BookText = text;
        b.VirtualMachineAdapter = null;
        b.Teaches = null;
        mod.Books.Add(b);
        report.Add($"contract book {id:X3} {ed} \"{name}\"");
    }
}

// letters.json
var letters = new JsonArray();
foreach (var l in LetterTable.All)
{
    var (when, extra) = LetterTable.When(l.When);
    var o = new JsonObject
    {
        ["id"] = l.Id, ["book"] = $"{bookIds[l.Book].ID:X3}", ["plugin"] = "LegendeWelt.esp",
        ["delayDays"] = Math.Round(l.Hours / 24.0, 2), ["when"] = when,
    };
    if (extra != null) o["whenExtra"] = extra;
    o["srSource"] = l.Src;
    if (l.Approx != null) o["approx"] = l.Approx;
    // SR "not while this quest runs" -> notRunning (plugin|editor id or plugin|hex id)
    if (l.Approx?.Contains("not while SR_Companions_Reparations runs") == true) when["notRunning"] = Reparations;
    if (l.Approx?.Contains("MGRejoinQuest not running") == true) when["notRunning"] = "Skyrim.esm|0C9A0E";
    // what SR's book scripts did on receive / on read (Letters.cpp -> LGD_Main.LetterEffect)
    var onReceive = new JsonArray(); var onRead = new JsonArray();
    foreach (var sc in srBooks[l.Book].VirtualMachineAdapter?.Scripts ?? Enumerable.Empty<IScriptEntryGetter>())
    {
        int IntProp(string name) => sc.Properties.OfType<IScriptIntPropertyGetter>().First(p => p.Name == name).Data;
        switch (sc.Name)
        {
            case "SR_Note_CompSuspOnReceive_Scr": onReceive.Add(new JsonObject { ["kind"] = "start", ["quest"] = Reparations, ["ifAlive"] = "Skyrim.esm|01A697" }); break;
            case "SR_Note_CompStageOnRead_Scr": onRead.Add(new JsonObject { ["kind"] = "stage", ["quest"] = Reparations, ["amount"] = 10 }); break;
            case "SR_Note_TGSuspensionOnRead_Scr": onReceive.Add(new JsonObject { ["kind"] = "start", ["quest"] = "Skyrim.esm|0B03A2" }); break;
            case "SR_Note_SuspensionOnRead_Scr": onReceive.Add(new JsonObject { ["kind"] = "start", ["quest"] = "Skyrim.esm|0C9A0E", ["ifStage"] = new JsonArray("Skyrim.esm|01F258", 200) }); break;
            case "SR_Note_MS02OnReceive_Scr": onReceive.Add(new JsonObject { ["kind"] = "forsworn_letter" }); break;
            case "SR_Note_OnRead_ClearBountyReach": onRead.Add(new JsonObject { ["kind"] = "bounty_reach_clear" }); break;
            case "SR_Note_OnRead_AddBountyReach": onRead.Add(new JsonObject { ["kind"] = "bounty_reach", ["amount"] = IntProp("AmountAddedToBounty") }); break;
            case "SR_Note_OnRead_AddGoldReward_Lrg": onRead.Add(new JsonObject { ["kind"] = "gold_large" }); break;
            case "SR_Note_OnRead_AddGoldReward_Med": onRead.Add(new JsonObject { ["kind"] = "gold_medium" }); break;
            case "SR_Note_AddSpellOnRead_Scr": onRead.Add(new JsonObject { ["kind"] = "curse" }); break;
            case "SR_OnRead_DiscountedBookInc_Scr": case "SR_Note_OnRead_StartPointer": break;   // SR's book counter / MCM pointer
            default: throw new Exception($"letter {l.Id}: unknown SR book script {sc.Name}");
        }
    }
    if (onReceive.Count > 0) o["onReceive"] = onReceive;
    if (onRead.Count > 0) o["onRead"] = onRead;
    letters.Add(o);
}
var lettersDoc = new JsonObject
{
    ["version"] = 1,
    ["_doc"] = "Courier letters taken over from Skyrim Reputation (books LegendeWelt.esp 0x900.., built by esp\\WeltBuilder from vendor\\SkyrimReputation). " +
        "LegendeCore.dll (native\\src\\Letters.cpp) sends a letter once via the vanilla courier when every 'when' condition holds and delayDays (SR's NoteDelayHours / 24) passed. " +
        "SR sends them from courier quests started by the story manager on location change (SR_Location_CourierNotesNode -> SR_LocationCourier_* node condition -> quest event conditions -> SR_NOTE_SCR_* script: first check, wait NoteDelayHours, second check, SetStage -> SR_Factions_Courier_* fragment -> WICourierScript.AddItemToContainer). " +
        "'when' and 'whenExtra' are both required (whenExtra: further stages / notStages as lists of [edid, n], 'sex' male|female, 'skill' {actor value: base >= n}); 'notRunning' plugin|id: that quest must not run. " +
        "Fame mapping SR -> Legende (0..1000): reputation >= 1 -> 30, >= 2 -> 100, fame level 3 -> 200; Hated/Feared -> fame 200 + moral -150; Disliked -> fame 100 + moral -50. " +
        "Not mapped for any letter: SR also requires the sender alive and not your follower, the sender faction's main questline not running, and its MCM switches. " +
        "SR's book scripts become 'onReceive' / 'onRead' effects (Letters.cpp, LGD_Main.LetterEffect): gold rewards, Reach bounty clear / +1000, the hagravens' curse, " +
        "start of the Companions suspension (LegendeStimmen5.esp copy of SR_Companions_Reparations), TGBan, MGRejoinQuest, Madanach's letter for the Forsworn allegiance. Only SR's book-read counter is dropped.",
    ["letters"] = letters,
};
var lettersPath = Path.Combine(projDir, "data", "letters.json");
File.WriteAllText(lettersPath, lettersDoc.ToJsonString(new JsonSerializerOptions { WriteIndented = true, Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping }) + "\n");
report.Add($"letters: {letters.Count} entries, {bookIds.Count} books -> {lettersPath}");

// ---------------------------------------------------------------- branches of the news topics
// The herald cries with Say(topic). A player-dialogue topic without a branch is not tied to its quest in the game (its
// quest stays empty at runtime and Say says nothing), so each news topic gets its own normal branch - not top-level,
// it never shows in the dialogue menu. Created here, after all other dialogue, so no earlier form id moves.
for (int c = 0; c < cats.Count; c++)
{
    var t = mod.DialogTopics.First(x => x.FormKey == K(0x8B0 + (uint)c));
    var nb = new DialogBranch(New(), SkyrimRelease.SkyrimSE) { EditorID = $"LGD_HeraldNewsBranch{c:D2}", Category = DialogBranch.CategoryType.Player, Flags = 0 };
    nb.Quest.SetTo(quest);
    nb.StartingTopic.SetTo(t);
    mod.DialogBranches.Add(nb);
    t.Branch.SetTo(nb);
}

// ---------------------------------------------------------------- estates (Real Estate signs, data/estates.json)
if (next > 0xB00) throw new Exception("dialogue ids overflow into 0xB00 (estates)");
int estateErrors = Estates.Build(mod, skyrim, dataDir, projDir, outDir, report);

// ---------------------------------------------------------------- write plugin
int leftSr = 0;
foreach (var rec in mod.EnumerateMajorRecords())
    foreach (var l in rec.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey == sr.ModKey))
    { leftSr++; report.Add($"ERROR {rec.EditorID} links to Skyrim Reputation {l.FormKey}"); }
mod.ModHeader.Stats.NextFormID = next;
mod.ModHeader.Stats.Version = 1.7f;  // header 1.70: 1.5.97-1.6.640 skip (or crash on) 1.71 plugins without BEES; all ids are >= 0x800
var order = new[] { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }.Select(n => ModKey.FromNameAndExtension(n)).ToList();
var espPath = Path.Combine(outDir, "LegendeWelt.esp");
mod.WriteToBinary(espPath, new BinaryWriteParameters { MastersListOrdering = new MastersListOrderingByLoadOrder(order) });
report.Add($"LegendeWelt.esp: {mod.EnumerateMajorRecords().Count()} records, next id 0x{next:X}; masters: " +
    string.Join(", ", mod.EnumerateMajorRecords().SelectMany(r => r.EnumerateFormLinks()).Where(l => !l.IsNull && l.FormKey.ModKey != key).Select(l => l.FormKey.ModKey.FileName.String).Distinct()));

// ---------------------------------------------------------------- voice files (ESL: local id 00000xxx)
var xwmDir = Path.Combine(projDir, "voices", "herald", "xwm");
var voiceOut = Path.Combine(outDir, "Sound", "Voice", "LegendeWelt.esp", "LGD_HeraldVoice");
if (Directory.Exists(voiceOut)) Directory.Delete(voiceOut, true);
Directory.CreateDirectory(voiceOut);
int copied = 0, missing = 0, lips = 0;
foreach (var (t, r, lines) in voiceMap)
    for (int n = 0; n < lines.Length; n++)
    {
        var src = Path.Combine(xwmDir, lines[n] + ".xwm");
        var dst = Path.Combine(voiceOut, $"{Trunc(quest.EditorID!, 10)}_{Trunc(t.EditorID!, 15)}_{r.FormKey.ID:X8}_{n + 1}.xwm");
        if (!File.Exists(src)) { missing++; report.Add($"MISSING voice {src}"); continue; }
        File.Copy(src, dst, true);
        copied++;
        // 1.3.0: lip file under the same name, else the mouth stays shut while he speaks (Nexus report 27.12.)
        var lip = Path.Combine(projDir, "voices", "herald", "lip", lines[n] + ".lip");
        if (File.Exists(lip)) { File.Copy(lip, Path.ChangeExtension(dst, ".lip"), true); lips++; }
        else report.Add($"MISSING lip {lip}");
    }
report.Add($"voice: {copied} files copied to {voiceOut}, {missing} missing, {lips} lip files");

// ---------------------------------------------------------------- FaceGen of the template, renamed to the herald
int face = 0;
foreach (var (folder, ext, bsas) in new[] { ("meshes\\actors\\character\\facegendata\\facegeom", "nif", new[] { "Skyrim - Meshes0.bsa", "Skyrim - Meshes1.bsa" }),
                                            ("textures\\actors\\character\\facegendata\\facetint", "dds", new[] { "Skyrim - Textures0.bsa", "Skyrim - Textures1.bsa", "Skyrim - Textures2.bsa", "Skyrim - Textures3.bsa" }) })
{
    var want = $"{folder}\\skyrim.esm\\{npcSrc.FormKey.ID:x8}.{ext}";
    foreach (var bsa in bsas)
    {
        var f = Archive.CreateReader(GameRelease.SkyrimSE, Path.Combine(dataDir, bsa)).Files.FirstOrDefault(x => x.Path.Equals(want, StringComparison.OrdinalIgnoreCase));
        if (f == null) continue;
        var dst = Path.Combine(outDir, folder, "LegendeWelt.esp", $"{0x8A0:X8}.{ext}");
        Directory.CreateDirectory(Path.GetDirectoryName(dst)!);
        File.WriteAllBytes(dst, f.GetBytes());
        report.Add($"facegen {bsa}:{want} -> {dst}");
        face++;
        break;
    }
}
if (face != 2) report.Add("ERROR facegen of the template not found (herald would get the dark face)");

File.WriteAllLines(Path.Combine(outDir, "LegendeWelt.report.txt"), report);
foreach (var l in report.Where(l => !l.StartsWith("book "))) Console.WriteLine(l);
Console.WriteLine($"wrote {espPath}");
return leftSr == 0 && missing == 0 && face == 2 && estateErrors == 0 ? 0 : 1;

static string Trunc(string s, int n) => s.Length <= n ? s : s[..n];

static int Verify(string espPath, string dataDir)
{
    var esp = SkyrimMod.CreateFromBinaryOverlay(espPath, SkyrimRelease.SkyrimSE);
    var known = new HashSet<FormKey>();
    foreach (var mp in new[] { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }.Select(n => Path.Combine(dataDir, n)))
    {
        using var master = SkyrimMod.CreateFromBinaryOverlay(mp, SkyrimRelease.SkyrimSE);
        foreach (var r in master.EnumerateMajorRecords()) known.Add(r.FormKey);
    }
    bool esl = esp.ModHeader.Flags.HasFlag(SkyrimModHeader.HeaderFlag.Small);
    Console.WriteLine($"{Path.GetFileName(espPath)}: masters " + string.Join(", ", esp.ModHeader.MasterReferences.Select(m => m.Master.FileName)) + $"; ESL={esl}");
    foreach (var r in esp.EnumerateMajorRecords()) known.Add(r.FormKey);
    int bad = 0, links = 0, total = 0;
    uint maxId = 0;
    foreach (var r in esp.EnumerateMajorRecords())
    {
        total++;
        if (r.FormKey.ModKey == esp.ModKey) maxId = Math.Max(maxId, r.FormKey.ID);
        foreach (var l in r.EnumerateFormLinks())
        {
            if (l.IsNull) continue;
            links++;
            if (!known.Contains(l.FormKey) && l.FormKey != new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x14)) { bad++; Console.WriteLine($"UNRESOLVED {r.EditorID} -> {l.FormKey}"); }
        }
    }
    int infos = esp.DialogTopics.Sum(t => t.Responses.Count);
    var placed = esp.Worldspaces.Select(w => w.TopCell).Where(c => c != null).SelectMany(c => c!.Persistent).OfType<IPlacedObjectGetter>().ToList();
    int signs = placed.Count(p => p.Base.FormKey == new FormKey(esp.ModKey, 0xB00));
    int notPersistent = placed.Count(p => (p.MajorRecordFlagsRaw & 0x400) == 0);
    int newIds = esp.EnumerateMajorRecords().Count(r => r.FormKey.ModKey == esp.ModKey);
    Console.WriteLine($"records {total} ({newIds} new, {total - newIds} overrides; ESL limit 2048, highest local id 0x{maxId:X}): npcs {esp.Npcs.Count}, voice types {esp.VoiceTypes.Count}, quests {esp.Quests.Count}, packages {esp.Packages.Count}, globals {esp.Globals.Count}, branches {esp.DialogBranches.Count}, topics {esp.DialogTopics.Count}, infos {infos}, books {esp.Books.Count}, activators {esp.Activators.Count}, worldspaces {esp.Worldspaces.Count}, estate signs {signs} (not persistent {notPersistent}); links {links}, unresolved {bad}");
    if (notPersistent > 0) bad++;
    foreach (var id in new uint[] { 0x8A0, 0x8A1, 0x8A2, 0xB00 }.Concat(Enumerable.Range(0, 13).Select(i => 0x8B0u + (uint)i)).Concat(Enumerable.Range(0, 12).Select(i => 0x8C0u + (uint)i)))
        if (!esp.EnumerateMajorRecords().Any(r => r.FormKey.ID == id && r.FormKey.ModKey == esp.ModKey)) { bad++; Console.WriteLine($"MISSING fixed id 0x{id:X}"); }
    return bad == 0 && esl && total < 2048 && maxId < 0x1000 ? 0 : 1;
}
