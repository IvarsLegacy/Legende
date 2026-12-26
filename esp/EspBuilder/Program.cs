// Legende - builds Legende.esp (ESL flagged).
// Usage: EspBuilder <output folder> <Skyrim Data folder>
//
// Form layout (the DLL looks these up by local id, keep them stable):
//   0x800 LGD_JudgementFaction   rank 0..8 = how this NPC sees the player (Legende::Level)
//   0x801 LGD_BehaviorFaction    rank = Legende::Behavior of a running reaction (0 none)
//   0x803..0x807 globals         moral, fame, outcast, standing here, overlay phase (mirrored by the DLL)
//   0x810 LGD_MainQuest          script LGD_Main (MCM, menus)
//   0x811 LGD_ReactQuest        14 reactor aliases with the reaction packages; script LGD_React assigns them
//   0x820.. packages
//   0x8A0 LGD_SkinFix            emergency repair of empty skin texture overrides (console: bat lgdskinfix)
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;

if (args.Length > 0 && args[0] == "--types") { var lt = typeof(LocationFallback).GetProperty("Type")!.PropertyType; Console.WriteLine(lt.FullName + ": " + string.Join(", ", Enum.GetNames(lt))); foreach (var t in typeof(APackageTarget).Assembly.GetTypes().Where(t => t.IsSubclassOf(typeof(APackageTarget)) || t.IsSubclassOf(typeof(ALocationTarget)) || t.Name == "LocationTargetRadius" || t.Name.StartsWith("LocationFallback"))) Console.WriteLine(t.Name + ": " + string.Join(", ", t.GetProperties().Select(pp => pp.PropertyType.Name + " " + pp.Name))); return; }
if (args.Length > 0 && args[0] == "--dumpall")
{
    // every record of a plugin with its editor id and the main fields (used to take over ETHOS.esp)
    var m = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    Console.WriteLine("masters: " + string.Join(", ", m.ModHeader.MasterReferences.Select(x => x.Master.FileName)) + " flags=" + m.ModHeader.Flags);
    foreach (var rec in m.EnumerateMajorRecords())
    {
        string extra = rec switch
        {
            IGlobalGetter g => " value=" + ((g as IGlobalFloatGetter)?.Data?.ToString() ?? (g as IGlobalShortGetter)?.Data?.ToString() ?? (g as IGlobalIntGetter)?.Data?.ToString()),
            IArmorGetter a => $" arma=[{string.Join(",", a.Armature.Select(x => x.FormKey.ToString()))}] slots={a.BodyTemplate?.FirstPersonFlags} kw=[{string.Join(",", a.Keywords?.Select(k => k.FormKey.ToString()) ?? new string[0])}] name={a.Name?.String}",
            IArmorAddonGetter aa => $" male={aa.WorldModel?.Male?.File} female={aa.WorldModel?.Female?.File} race={aa.Race.FormKey} extra=[{string.Join(",", aa.AdditionalRaces.Select(x => x.FormKey.ToString()))}] slots={aa.BodyTemplate?.FirstPersonFlags}",
            IArtObjectGetter ao => $" model={ao.Model?.File} type={ao.Type}",
            IVisualEffectGetter ve => $" art={ve.EffectArt.FormKey} shader={ve.Shader.FormKey} flags={ve.Flags}",
            IFactionGetter f => $" flags={f.Flags} relations=[{string.Join(",", f.Relations.Select(x => x.Target.FormKey + ":" + x.Reaction))}]",
            IQuestGetter q => $" flags={q.Flags} prio={q.Priority} scripts=[{string.Join(",", q.VirtualMachineAdapter?.Scripts.Select(s => s.Name + "(" + string.Join(";", s.Properties.Select(p => p.Name)) + ")") ?? new string[0])}] aliases={q.Aliases.Count}",
            _ => ""
        };
        Console.WriteLine($"{rec.Registration.ClassType.Name} {rec.FormKey} {rec.EditorID}{extra}");
    }
    return;
}
if (args.Length > 0 && args[0] == "--idles")
{
    // all IDLE records of the given plugins: editor id, animation event, conditions count, parent
    foreach (var path in args.Skip(1))
    {
        using var m = SkyrimMod.CreateFromBinaryOverlay(path, SkyrimRelease.SkyrimSE);
        foreach (var i in m.IdleAnimations)
            Console.WriteLine($"{Path.GetFileName(path)}\t{i.FormKey.ID:X6}\t{i.EditorID}\t{i.AnimationEvent}\t{i.Filename}\tconds={i.Conditions.Count}\tflags={i.Flags}");
    }
    return;
}
if (args.Length > 0 && args[0] == "--voices") { Environment.ExitCode = Voices.Build(args[1], args[2], args[3], args[4], args.Length > 5 ? args[5] : null); return; }
if (args.Length > 0 && args[0] == "--who")
{   // every record of the plugin that links to one of the named records (editor ids)
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var all = sr.EnumerateMajorRecords().ToList();
    var want = all.Where(r => args.Skip(2).Contains(r.EditorID)).Select(r => r.FormKey).ToHashSet();
    foreach (var r in all)
        foreach (var l in r.EnumerateFormLinks().Where(l => want.Contains(l.FormKey)).Select(l => l.FormKey).Distinct())
            Console.WriteLine($"{r.GetType().Name.Replace("BinaryOverlay", "")} {r.FormKey.ID:X6} {r.EditorID} -> {all.First(x => x.FormKey == l).EditorID}");
    return;
}
if (args.Length > 0 && args[0] == "--books")
{   // books with scripts, their properties, and which quests reference each book
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var all = sr.EnumerateMajorRecords().ToList();
    var eds = all.ToDictionary(r => r.FormKey, r => r.EditorID ?? "");
    foreach (var b in sr.Books.Where(b => b.VirtualMachineAdapter != null && b.VirtualMachineAdapter.Scripts.Count > 0))
    {
        var users = all.OfType<IQuestGetter>().Where(q => q.EnumerateFormLinks().Any(l => l.FormKey == b.FormKey)).Select(q => q.EditorID);
        Console.WriteLine($"BOOK {b.FormKey.ID:X6} {b.EditorID} quests=[{string.Join(",", users)}]");
        foreach (var sc in b.VirtualMachineAdapter!.Scripts)
            Console.WriteLine($"   {sc.Name}: " + string.Join("; ", sc.Properties.Select(pp => pp.Name + "=" + (pp is IScriptObjectPropertyGetter op ? eds.GetValueOrDefault(op.Object.FormKey, op.Object.FormKey.ToString()) : pp is IScriptIntPropertyGetter ip ? ip.Data.ToString() : pp is IScriptFloatPropertyGetter fp ? fp.Data.ToString() : "?"))));
    }
    return;
}
if (args.Length > 0 && args[0] == "--links")
{   // closure of SR records linked from the named records (follows quest -> topics too), by type
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var all = sr.EnumerateMajorRecords().ToDictionary(r => r.FormKey);
    var topicsOf = sr.DialogTopics.GroupBy(t => t.Quest.FormKey).ToDictionary(g => g.Key, g => g.ToList());
    var seen = new HashSet<FormKey>(); var stack = new Stack<FormKey>(all.Values.Where(r => args.Skip(2).Contains(r.EditorID)).Select(r => r.FormKey));
    while (stack.Count > 0)
    {
        var k = stack.Pop(); if (!seen.Add(k) || !all.TryGetValue(k, out var r)) continue;
        var ty = r.GetType().Name.Replace("BinaryOverlay", "");
        Console.WriteLine($"{ty} {k.ID:X6} {r.EditorID}" + (r is IQuestGetter q ? $" aliases={q.Aliases.Count} stages={string.Join(",", q.Stages.Select(s => s.Index))} vm={string.Join(",", q.VirtualMachineAdapter?.Scripts.Select(s => s.Name) ?? new string[0])} frag={q.VirtualMachineAdapter?.Fragments.Count}" : "") + (r is IDialogResponsesGetter d && d.VirtualMachineAdapter != null ? " vm=" + string.Join(",", d.VirtualMachineAdapter.Scripts.Select(s => s.Name)) : ""));
        if (r is IQuestGetter && args.Length > 0 && topicsOf.TryGetValue(k, out var ts)) foreach (var t in ts) stack.Push(t.FormKey);
        if (ty.StartsWith("Quest") && !args.Skip(2).Contains(r.EditorID)) continue;   // do not walk into other quests
        foreach (var l in r.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey == sr.ModKey)) stack.Push(l.FormKey);
    }
    return;
}
if (args.Length > 0 && args[0] == "--qfull")
{
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var eds = sr.EnumerateMajorRecords().ToDictionary(r => r.FormKey, r => r.EditorID ?? "");
    string N(FormKey k) => eds.TryGetValue(k, out var e) ? e : k.ToString();
    foreach (var n in sr.StoryManagerQuestNodes.Where(n => args.Skip(2).Contains(n.EditorID)))
    {
        Console.WriteLine($"SMQN {n.EditorID} parent={N(n.Parent.FormKey)} quests={string.Join(",", n.Quests.Select(q => N(q.Quest.FormKey)))} flags={n.Flags} qflags={n.QuestFlags}");
        foreach (var cd in n.Conditions) Console.WriteLine($"   {cd.Data.GetType().Name} {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue : 0)} {(cd.Flags.HasFlag(Condition.Flag.OR) ? "OR" : "")} {string.Join(" ", cd.Data.EnumerateFormLinks().Select(l => N(l.FormKey)))} run={cd.Data.RunOnType}");
    }
    foreach (var q in sr.Quests.Where(q => args.Skip(2).Contains(q.EditorID)))
    {
        Console.WriteLine($"QUST {q.EditorID} prio={q.Priority} flags={q.Flags} type={q.Type} event={q.Event}");
        foreach (var cd in q.EventConditions) Console.WriteLine($"   evcond {cd.Data.GetType().Name} {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue : 0)} {string.Join(" ", cd.Data.EnumerateFormLinks().Select(l => N(l.FormKey)))} run={cd.Data.RunOnType}");
        foreach (var a in q.Aliases) Console.WriteLine($"   alias {a.ID} {a.Name} type={a.Type} forced={N(a.ForcedReference?.FormKey ?? FormKey.Null)} unique={N(a.UniqueActor?.FormKey ?? FormKey.Null)} flags={a.Flags} factions={string.Join(",", a.Factions.Select(f => N(f.FormKey)))} pkgs={a.PackageData.Count} spells={a.Spells.Count} items={a.Items?.Count}");
        foreach (var st in q.Stages) Console.WriteLine($"   stage {st.Index} flags={st.Flags} logs={st.LogEntries.Count}");
        foreach (var o in q.Objectives) Console.WriteLine($"   obj {o.Index} {o.DisplayText} targets={o.Targets.Count}");
        if (q.VirtualMachineAdapter is { } vm) { foreach (var sc in vm.Scripts) Console.WriteLine($"   script {sc.Name}: " + string.Join("; ", sc.Properties.Select(pp => pp.Name + "=" + (pp is IScriptObjectPropertyGetter op ? N(op.Object.FormKey) : pp is IScriptIntPropertyGetter ip ? ip.Data.ToString() : "?")))); foreach (var f in vm.Fragments) Console.WriteLine($"   frag stage {f.Stage} {f.ScriptName} {f.FragmentName}"); foreach (var af in vm.Aliases) Console.WriteLine($"   aliasScript {af.Property.Alias} " + string.Join(",", af.Scripts.Select(x => x.Name))); }
    }
    return;
}
if (args.Length > 0 && args[0] == "--pkgflags")
{   // enum names of the package flags, and the flags of some packages: --pkgflags <esp> [edid ...]
    foreach (var t in typeof(Package).GetNestedTypes().Where(t => t.IsEnum)) Console.WriteLine(t.Name + ": " + string.Join(", ", Enum.GetNames(t)));
    foreach (var p in typeof(Package).GetProperties().Where(p => p.PropertyType.IsEnum || Nullable.GetUnderlyingType(p.PropertyType)?.IsEnum == true)) Console.WriteLine("prop " + p.Name + " " + p.PropertyType.Name);
    if (args.Length > 1)
    {
        var m = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
        foreach (var p in m.Packages.Where(p => args.Skip(2).Contains(p.EditorID)))
            Console.WriteLine($"{p.EditorID}: flags={p.Flags} interrupt={p.InterruptOverride} iflags={p.InteruptFlags}");
    }
    return;
}
if (args.Length > 0 && args[0] == "--pkgtpl")
{   // packages built on a template: --pkgtpl <esp> <template local id hex>
    var m = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var id = Convert.ToUInt32(args[2], 16);
    foreach (var p in m.Packages.Where(p => p.PackageTemplate.FormKey.ID == id || p.FormKey.ID == id))
        Console.WriteLine($"{p.FormKey.ID:X6} {p.EditorID} conds={p.Conditions.Count} data: " + string.Join("; ", p.Data.Select(kv => $"{kv.Key}:{kv.Value.Name}={kv.Value.GetType().Name.Replace("BinaryOverlay", "")}")));
    return;
}
if (args.Length > 0 && args[0] == "--find")
{   // records whose editor id contains a text: --find <esp> <text> [type]
    var m = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    foreach (var r in m.EnumerateMajorRecords().Where(r => r.EditorID != null && r.EditorID.Contains(args[2], StringComparison.OrdinalIgnoreCase)))
    {
        var t = r.GetType().Name.Replace("BinaryOverlay", "");
        if (args.Length > 3 && t != args[3]) continue;
        Console.WriteLine($"{t} {r.FormKey.ID:X6} {r.EditorID} {(r is IKeyGetter kg ? kg.Name?.String : "")}");
    }
    return;
}
if (args.Length > 0 && args[0] == "--dumpq")
{   // quest dialogue conditions + distinct info conditions of the named quests, SR forms by editor id
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var eds = sr.EnumerateMajorRecords().ToDictionary(r => r.FormKey, r => r.EditorID ?? "");
    string L(IConditionGetter cd) => $"{cd.Data.GetType().Name.Replace("ConditionData", "")} {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue.ToString() : (cd is IConditionGlobalGetter cg ? eds.GetValueOrDefault(cg.ComparisonValue.FormKey, cg.ComparisonValue.FormKey.ToString()) : ""))} {(cd.Flags.HasFlag(Condition.Flag.OR) ? "OR" : "")} " + string.Join(" ", cd.Data.EnumerateFormLinks().Select(l => eds.GetValueOrDefault(l.FormKey, l.FormKey.ToString()))) + " run=" + cd.Data.RunOnType + (cd.Data is GetVMQuestVariableConditionData vq ? " var=" + vq.VariableName : "") + (cd.Data is GetStageDoneConditionData sd ? " stage=" + sd.Stage : "");
    foreach (var q in sr.Quests.Where(q => args.Skip(2).Contains(q.EditorID)))
    {
        Console.WriteLine($"QUST {q.FormKey} {q.EditorID} flags={q.Flags} stages={string.Join(",", q.Stages.Select(s => s.Index))} aliases={q.Aliases.Count} script={q.VirtualMachineAdapter?.Scripts.FirstOrDefault()?.Name}");
        foreach (var cd in q.DialogConditions) Console.WriteLine("   qcond " + L(cd));
        var counts = new Dictionary<string, int>();
        foreach (var t in sr.DialogTopics.Where(t => t.Quest.FormKey == q.FormKey))
        {
            Console.WriteLine($"  DIAL {t.EditorID} sub={t.Subtype} cat={t.Category} infos={t.Responses.Count}");
            foreach (var r in t.Responses) foreach (var cd in r.Conditions) { var s = L(cd); counts[s] = counts.GetValueOrDefault(s) + 1; }
            foreach (var r in t.Responses.Where(r => r.VirtualMachineAdapter?.ScriptFragments != null).Take(3)) Console.WriteLine($"    frag {r.FormKey.ID:X6} {r.VirtualMachineAdapter!.ScriptFragments!.FileName}");
        }
        foreach (var kv in counts.OrderByDescending(k => k.Value)) Console.WriteLine($"   icond x{kv.Value} {kv.Key}");
    }
    return;
}
if (args.Length > 0 && args[0] == "--dumpdial")
{
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    Console.WriteLine("masters: " + string.Join(", ", sr.ModHeader.MasterReferences.Select(m => m.Master.FileName)));
    foreach (var fa in sr.Factions) Console.WriteLine($"FACT {fa.FormKey} {fa.EditorID}");
    foreach (var gl in sr.Globals) Console.WriteLine($"GLOB {gl.FormKey} {gl.EditorID}");
    foreach (var q in sr.Quests) Console.WriteLine($"QUST {q.FormKey} {q.EditorID} dialogue-conds {q.DialogConditions.Count}");
    foreach (var vt in sr.VoiceTypes) Console.WriteLine($"VTYP {vt.FormKey} {vt.EditorID}");
    foreach (var t in sr.DialogTopics)
    {
        Console.WriteLine($"DIAL {t.FormKey} {t.EditorID} quest={t.Quest.FormKey} cat={t.Category} sub={t.Subtype} infos={t.Responses.Count}");
        foreach (var r in t.Responses.Take(int.Parse(args[2])))
        {
            Console.WriteLine($"  INFO {r.FormKey} resp={r.Responses.Count} flags={r.Flags?.Flags}");
            foreach (var cd in r.Conditions) Console.WriteLine($"     cond {cd.Data.GetType().Name.Replace("ConditionData","")} {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue : 0)} {(cd.Flags.HasFlag(Condition.Flag.OR) ? "OR" : "")} " + string.Join(" ", cd.Data.EnumerateFormLinks().Select(l => l.FormKey.ToString())) + " run=" + cd.Data.RunOnType);
            foreach (var x in r.Responses) Console.WriteLine($"     \"{x.Text}\"");
        }
    }
    return;
}
if (args.Length > 0 && args[0] == "--srrefs")
{
    var sr = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var want = args[2].Split(",").ToHashSet();
    var byKey = sr.EnumerateMajorRecords().ToDictionary(r => r.FormKey);
    string Name(FormKey k) => byKey.TryGetValue(k, out var r) ? $"{r.GetType().Name.Replace("BinaryOverlay","")} {r.EditorID}" : k.ToString();
    var qs = sr.Quests.Where(q => want.Contains(q.EditorID!)).ToList();
    foreach (var q in qs)
    {
        Console.WriteLine($"QUEST {q.EditorID} prio {q.Priority} flags {q.Flags}");
        foreach (var cd in q.DialogConditions) Console.WriteLine($"   qcond {cd.Data.GetType().Name.Replace("ConditionData","")} {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue : 0)} {(cd.Flags.HasFlag(Condition.Flag.OR) ? "OR" : "")} " + string.Join(" ", cd.Data.EnumerateFormLinks().Where(l => !l.IsNull).Select(l => Name(l.FormKey))) + " run=" + cd.Data.RunOnType);
    }
    var hist = new Dictionary<string, int>();
    var funcs = new Dictionary<string, int>();
    int infos = 0;
    foreach (var t in sr.DialogTopics.Where(t => qs.Any(q => q.FormKey == t.Quest.FormKey)))
        foreach (var r in t.Responses)
        {
            infos++;
            foreach (var cd in r.Conditions)
            {
                var fn = cd.Data.GetType().Name.Replace("ConditionData", "");
                funcs[fn] = funcs.GetValueOrDefault(fn) + 1;
                foreach (var l in cd.Data.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey == sr.ModKey))
                { var n = fn + " -> " + Name(l.FormKey); hist[n] = hist.GetValueOrDefault(n) + 1; }
            }
            foreach (var l in r.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey == sr.ModKey))
                if (!r.Conditions.Any(cd => cd.Data.EnumerateFormLinks().Any(x => x.FormKey == l.FormKey)))
                { var n = "nonCond -> " + Name(l.FormKey).Split(" ")[0]; hist[n] = hist.GetValueOrDefault(n) + 1; }
        }
    var vm = new Dictionary<string, int>();
    foreach (var t in sr.DialogTopics.Where(t => qs.Any(q => q.FormKey == t.Quest.FormKey)))
        foreach (var r in t.Responses)
        {
            if (r.VirtualMachineAdapter != null)
                foreach (var s in r.VirtualMachineAdapter.Scripts) { var k = "script " + s.Name + " props " + string.Join(",", s.Properties.Select(p => p.Name)); vm[k] = vm.GetValueOrDefault(k) + 1; }
            if (r.VirtualMachineAdapter?.ScriptFragments != null) { var fr = r.VirtualMachineAdapter.ScriptFragments; var k = $"fragments {fr.FileName} begin={fr.OnBegin?.FragmentName} end={fr.OnEnd?.FragmentName}"; vm["frag"] = vm.GetValueOrDefault("frag") + 1; if (vm.Count < 60) vm[k] = 1; }
            foreach (var cd in r.Conditions)
            {
                if (cd.Data is IGetVMQuestVariableConditionDataGetter gv) { var k = $"GetVMQuestVariable {Name(gv.Quest.Link.FormKey)} {gv.VariableName} {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue : 0)}"; vm[k] = vm.GetValueOrDefault(k) + 1; }
                if (cd.Data is IGetStageDoneConditionDataGetter sd && sd.Quest.Link.FormKey.ModKey == sr.ModKey) { var k = $"GetStageDone SR {Name(sd.Quest.Link.FormKey)}"; vm[k] = vm.GetValueOrDefault(k) + 1; }
                if (cd is IConditionGlobalGetter cg) { var k = $"compare-to-global {Name(cg.ComparisonValue.FormKey)}"; vm[k] = vm.GetValueOrDefault(k) + 1; }
            }
            if (r.ResponseData.FormKey.ModKey == sr.ModKey) vm["sharedinfo-use"] = vm.GetValueOrDefault("sharedinfo-use") + 1;
        }
    foreach (var kv in vm.OrderBy(k => k.Key)) Console.WriteLine($"  {kv.Key}: {kv.Value}");
    Console.WriteLine($"infos {infos}");
    foreach (var kv in funcs.OrderByDescending(k => k.Value)) Console.WriteLine($"  func {kv.Key}: {kv.Value}");
    foreach (var kv in hist.OrderByDescending(k => k.Value)) Console.WriteLine($"  ref {kv.Key}: {kv.Value}");
    return;
}
if (args.Length > 0 && args[0] == "--verify")
{
    var esp = SkyrimMod.CreateFromBinaryOverlay(args[1], SkyrimRelease.SkyrimSE);
    var known = new HashSet<FormKey>();
    foreach (var mp in new[] { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }.Select(n => Path.Combine(args[2], n)).Concat(args.Skip(3)))
    {
        using var master = SkyrimMod.CreateFromBinaryOverlay(mp, SkyrimRelease.SkyrimSE);
        foreach (var r in master.EnumerateMajorRecords()) known.Add(r.FormKey);
    }
    Console.WriteLine($"{Path.GetFileName(args[1])}: masters " + string.Join(", ", esp.ModHeader.MasterReferences.Select(m => m.Master.FileName)) + $"; ESL={esp.ModHeader.Flags.HasFlag(SkyrimModHeader.HeaderFlag.Small)}");
    foreach (var r in esp.EnumerateMajorRecords()) known.Add(r.FormKey);
    int bad = 0, links = 0;
    foreach (var r in esp.EnumerateMajorRecords())
        foreach (var l in r.EnumerateFormLinks())
        {
            if (l.IsNull) continue;
            links++;
            if (!known.Contains(l.FormKey) && l.FormKey != new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x14)) { bad++; Console.WriteLine($"UNRESOLVED {r.EditorID} -> {l.FormKey}"); }
        }
    Console.WriteLine($"records: factions {esp.Factions.Count}, globals {esp.Globals.Count}, quests {esp.Quests.Count}, packages {esp.Packages.Count}, topics {esp.DialogTopics.Count}, lines {esp.DialogTopics.Sum(t => t.Responses.Count)}, lists {esp.FormLists.Count}, messages {esp.Messages.Count}; links {links}, unresolved {bad}");
    if (esp.DialogTopics.Count > 0) return;
    foreach (var q in esp.Quests) foreach (var a in q.Aliases) Console.WriteLine($"  {q.EditorID}/{a.Name}: {a.PackageData.Count} packages");
    foreach (var pk in esp.Packages) Console.WriteLine($"  {pk.EditorID}: {pk.Conditions.Count} conditions, template {pk.PackageTemplate.FormKey}");
    return;
}
var outDir = args.Length > 0 ? args[0] : ".";
var dataDir = args.Length > 1 ? args[1] : @"C:\Steam\steamapps\common\Skyrim Special Edition\Data";
var key = ModKey.FromNameAndExtension("Legende.esp");
var mod = new SkyrimMod(key, SkyrimRelease.SkyrimSE);
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;
mod.ModHeader.Author = "Claude";
mod.ModHeader.Description = "Legende - reputation, morality, fame and titles";
var sk = ModKey.FromNameAndExtension("Skyrim.esm");
var playerRef = new FormKey(sk, 0x000014);
ScriptEntry Script(string name) => new ScriptEntry { Name = name };

// ---------------------------------------------------------------- factions & globals
Faction Fac(uint id, string ed)
{
    var f = new Faction(new FormKey(key, id), SkyrimRelease.SkyrimSE) { EditorID = ed, Flags = Faction.FactionFlag.HiddenFromPC };
    for (int r = 0; r <= 25; r++) f.Ranks.Add(new Rank { Number = (uint)r });
    mod.Factions.Add(f);
    return f;
}
var judge = Fac(0x800, "LGD_JudgementFaction");
var behave = Fac(0x801, "LGD_BehaviorFaction");
void Glob(uint id, string ed) => mod.Globals.Add(new GlobalFloat(new FormKey(key, id), SkyrimRelease.SkyrimSE) { EditorID = ed, Data = 0 });
Glob(0x803, "LGD_Moral");
Glob(0x804, "LGD_Fame");
Glob(0x805, "LGD_Outcast");
Glob(0x806, "LGD_StandingHere");
Glob(0x807, "LGD_OverlayPhase");

// ---------------------------------------------------------------- barter perks (Skyrim Reputation price bands; LegendeCore.dll adds exactly one)
// 0x880 + band: 0 best (+15%) .. 6 worst (-40%); band 3 = normal prices has no perk effect
float[] buyBand = { 0.85f, 0.90f, 0.95f, 1.0f, 1.10f, 1.25f, 1.40f };
for (uint b = 0; b < 7; b++)
{
    var perk = new Perk(new FormKey(key, 0x880 + b), SkyrimRelease.SkyrimSE) { EditorID = $"LGD_BarterBand{b}", Name = "Legende Reputation", Playable = false, Hidden = true, NumRanks = 1 };
    if (b != 3)
    {
        float sell = Math.Clamp(2.0f - buyBand[b], 0.6f, 1.15f);
        perk.Effects.Add(new PerkEntryPointModifyValue { EntryPoint = APerkEntryPointEffect.EntryType.ModBuyPrices, Modification = PerkEntryPointModifyValue.ModificationType.Multiply, Value = buyBand[b], PerkConditionTabCount = 3, Rank = 0, Priority = 0 });
        perk.Effects.Add(new PerkEntryPointModifyValue { EntryPoint = APerkEntryPointEffect.EntryType.ModSellPrices, Modification = PerkEntryPointModifyValue.ModificationType.Multiply, Value = sell, PerkConditionTabCount = 3, Rank = 0, Priority = 0 });
    }
    mod.Perks.Add(perk);
    // 0x8B0 + band: the same at half strength, used while Economy Overhaul's haggling perks move prices too (Effects.cpp)
    var half = new Perk(new FormKey(key, 0x8B0 + b), SkyrimRelease.SkyrimSE) { EditorID = $"LGD_BarterBandHalf{b}", Name = "Legende Reputation", Playable = false, Hidden = true, NumRanks = 1 };
    if (b != 3)
    {
        float buyH = 1.0f + (buyBand[b] - 1.0f) * 0.5f, sellH = 1.0f + (Math.Clamp(2.0f - buyBand[b], 0.6f, 1.15f) - 1.0f) * 0.5f;
        half.Effects.Add(new PerkEntryPointModifyValue { EntryPoint = APerkEntryPointEffect.EntryType.ModBuyPrices, Modification = PerkEntryPointModifyValue.ModificationType.Multiply, Value = buyH, PerkConditionTabCount = 3, Rank = 0, Priority = 0 });
        half.Effects.Add(new PerkEntryPointModifyValue { EntryPoint = APerkEntryPointEffect.EntryType.ModSellPrices, Modification = PerkEntryPointModifyValue.ModificationType.Multiply, Value = sellH, PerkConditionTabCount = 3, Rank = 0, Priority = 0 });
    }
    mod.Perks.Add(half);
}

// ---------------------------------------------------------------- lesser power "Legende" (opens the Prisma book; LegendeCore.dll listens for the cast)
var bookEffect = new MagicEffect(new FormKey(key, 0x891), SkyrimRelease.SkyrimSE)
{
    EditorID = "LGD_BookEffect", Name = "Legende",
    Archetype = new MagicEffectArchetype(MagicEffectArchetype.TypeEnum.Script),
    CastType = CastType.FireAndForget, TargetType = TargetType.Self,
    Flags = MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoMagnitude | MagicEffect.Flag.NoArea | MagicEffect.Flag.Painless | MagicEffect.Flag.NoHitEvent,
    MagicSkill = ActorValue.None, ResistValue = ActorValue.None, CastingSoundLevel = SoundLevel.Silent,
    Description = "Opens the Book of Legend: property, reputation, titles, chronicle.",
};
mod.MagicEffects.Add(bookEffect);
var bookPower = new Spell(new FormKey(key, 0x890), SkyrimRelease.SkyrimSE)
{
    EditorID = "LGD_BookPower", Name = "Book of Legend",
    Type = SpellType.LesserPower, CastType = CastType.FireAndForget, TargetType = TargetType.Self,
    BaseCost = 0, Flags = SpellDataFlag.ManualCostCalc | SpellDataFlag.NoAbsorbOrReflect, ChargeTime = 0,
    Description = "Opens the Book of Legend: property, reputation, titles, chronicle. Costs nothing.",
};
bookPower.Effects.Add(new Effect { BaseEffect = bookEffect.ToNullableLink(), Data = new EffectData { Magnitude = 0, Area = 0, Duration = 0 } });
mod.Spells.Add(bookPower);

// ---------------------------------------------------------------- main quest
var main = new Quest(new FormKey(key, 0x810), SkyrimRelease.SkyrimSE)
{
    EditorID = "LGD_MainQuest", Priority = 50, Flags = Quest.Flag.StartGameEnabled | Quest.Flag.RunOnce, Type = Quest.TypeEnum.None,
};
main.Aliases.Add(new QuestAlias { ID = 0, Name = "Player", ForcedReference = new FormLinkNullable<IPlacedGetter>(playerRef), Flags = QuestAlias.Flag.AllowReserved });
main.VirtualMachineAdapter = new QuestAdapter
{
    Scripts = { Script("LGD_Main") },
    Aliases = { new QuestFragmentAlias { Property = new ScriptObjectProperty { Object = main.ToLink<ISkyrimMajorRecordGetter>(), Alias = 0 }, Scripts = { Script("LGD_PlayerAlias") } } },
};
mod.Quests.Add(main);

// ---------------------------------------------------------------- emergency skin repair (console: bat lgdskinfix)
var skinFix = new Quest(new FormKey(key, 0x8A0), SkyrimRelease.SkyrimSE)
{
    EditorID = "LGD_SkinFix", Priority = 0, Flags = 0, Type = Quest.TypeEnum.None,
};
skinFix.VirtualMachineAdapter = new QuestAdapter { Scripts = { Script("LGD_SkinFix") } };
mod.Quests.Add(skinFix);

// ---------------------------------------------------------------- reaction quest + packages
using var skyrim = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(dataDir, "Skyrim.esm"), SkyrimRelease.SkyrimSE);
var vanilla = skyrim.Packages.Where(p => p.EditorID != null).ToDictionary(p => p.EditorID!);

var react = new Quest(new FormKey(key, 0x811), SkyrimRelease.SkyrimSE)
{
    EditorID = "LGD_ReactQuest", Priority = 40, Flags = Quest.Flag.StartGameEnabled, Type = Quest.TypeEnum.None,
};
var aliasFlags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowReuseInQuest;
var reactors = new List<QuestAlias>();
for (uint i = 0; i < 14; i++)  // 12 reactions at once (user 23.12.) + 2 spare while one is being cleared
{
    var a = new QuestAlias { ID = i, Name = $"Reactor{i}", Flags = aliasFlags };
    react.Aliases.Add(a);
    reactors.Add(a);
}
react.VirtualMachineAdapter = new QuestAdapter { Scripts = { Script("LGD_React") } };
mod.Quests.Add(react);

// Behavior ids (Legende.h): 1 Admire 2 FanFollow 3 ChildFollow 4 Curious 5 Whisper 6 Mock 7 Contempt 8 ThrowRotten
//                           9 Fear 10 StepAside 11 Suspicion 12 Hostile 13 Mob 14 Worry
//                           15 Bow 16 Kneel 17 Wave 18 Salute 19 Pray 20 Beg 21 Bless (Wave/Salute/Pray: no package, gesture only)
Condition BehaviorIs(int v, bool or)
{
    var d = new GetFactionRankConditionData { RunOnType = Condition.RunOnType.Subject };
    d.Faction.Link.SetTo(behave.FormKey);
    var c = new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = v, Data = d };
    if (or) c.Flags |= Condition.Flag.OR;
    return c;
}
var report = new List<string>();
Package? Clone(string vanillaEd, uint id, string ed, int[] behaviors, Action<Package>? edit = null)
{
    if (!vanilla.TryGetValue(vanillaEd, out var src)) { report.Add($"MISSING template {vanillaEd} for {ed}"); return null; }
    var p = (Package)src.Duplicate(new FormKey(key, id), (Mutagen.Bethesda.Plugins.Records.MajorRecord.TranslationMask?)null);
    p.EditorID = ed;
    p.Conditions.Clear();
    p.OwnerQuest.Clear();
    for (int i = 0; i < behaviors.Length; i++) p.Conditions.Add(BehaviorIs(behaviors[i], i < behaviors.Length - 1));
    p.OnBegin = null; p.OnEnd = null; p.OnChange = null;
    p.ScheduleHour = -1; p.ScheduleDurationInMinutes = 0;
    // every target / location input now points at the player
    foreach (var k in p.Data.Keys.ToList())
    {
        switch (p.Data[k])
        {
            case PackageDataTarget t:
                RetargetToPlayer(t);
                break;
            case PackageDataLocation l:
                p.Data[k] = new PackageDataLocation { Name = l.Name, Flags = l.Flags, Location = new LocationTargetRadius { Target = new LocationTarget { Link = new FormLink<IPlacedGetter>(playerRef) }, Radius = 600 } };
                break;
        }
    }
    edit?.Invoke(p);
    mod.Packages.Add(p);
    report.Add($"{ed} <- {vanillaEd}: " + string.Join(", ", p.Data.Select(kv => $"{kv.Key}:{kv.Value.GetType().Name}")));
    return p;
}
void FollowDist(Package p, float min, float max)
{
    foreach (var k in p.Data.Keys.ToList())
        if (p.Data[k] is PackageDataFloat f)
            p.Data[k] = new PackageDataFloat { Name = f.Name, Flags = f.Flags, Data = k == p.Data.Keys.Min(x => p.Data[x] is PackageDataFloat ? x : int.MaxValue) ? min : max };
}
void SetLocations(Package p, LocationTargetRadius.LocationType type, uint radius)
{
    foreach (var k in p.Data.Keys.ToList())
        if (p.Data[k] is PackageDataLocation l)
            p.Data[k] = new PackageDataLocation { Name = l.Name, Flags = l.Flags, Location = new LocationTargetRadius { Target = new LocationFallback { Type = type }, Radius = radius } };
}
var pkgs = new List<Package?>
{
    Clone("HowlSummonedWolfFollowPlayer", 0x820, "LGD_PkgFanFollow", new[] { 2, 3 }, p => FollowDist(p, 220, 420)),
    Clone("HowlSummonedWolfFollowPlayer", 0x821, "LGD_PkgShadowPlayer", new[] { 11 }, p => FollowDist(p, 500, 900)),
    Clone("HowlSummonedWolfFollowPlayer", 0x822, "LGD_PkgApproach", new[] { 4, 5, 6, 7, 8, 14, 15, 16, 17, 18, 20, 21 }, p => FollowDist(p, 260, 520)),   // 21.12.: wave / salute too - they come over and stay with you instead of walking on
    Clone("BardAudienceStayInLocationAndApplaud", 0x823, "LGD_PkgApplaud", new[] { 1 }),
    // run away from you (template FleeFrom). It used FleeTo (DB09NobleFlee, "run home") before: someone already near home
    // stood still (in-game 20.12.: package ran, 0 units moved).
    Clone("MQ104BBackAwayFromDragon", 0x824, "LGD_PkgFlee", new[] { 9 }, p =>
    {
        SetLocations(p, LocationTargetRadius.LocationType.NearEditorLocation, 400);
        foreach (var k in p.Data.Keys.ToList())
        {
            if (p.Data[k] is PackageDataBool b && k == 0) p.Data[k] = new PackageDataBool { Name = b.Name, Flags = b.Flags, Data = true };   // Flee From? yes
            if (p.Data[k] is PackageDataFloat f && k == 1) p.Data[k] = new PackageDataFloat { Name = f.Name, Flags = f.Flags, Data = 1500 };  // distance to flee
        }
    }),
    // pray (fear): stay where you are and keep praying - without a package the NPC walked on after one prayer (21.12.)
    Clone("DoNothing", 0x826, "LGD_PkgStay", new[] { 19 }),
    Clone("TG04GulumEiEndingCower", 0x825, "LGD_PkgCower", new[] { 10 }, p => SetLocations(p, LocationTargetRadius.LocationType.NearSelf, 200)),   // step aside, cower where they are
};
// 1.2.1 (Nexus 25.12., "people sprint from the market to wave at you"): whoever comes over walks
foreach (var p in pkgs.Where(p => p != null && (p.EditorID is "LGD_PkgFanFollow" or "LGD_PkgShadowPlayer" or "LGD_PkgApproach" or "LGD_PkgApplaud")))
{
    p!.Flags |= Package.Flag.PreferredSpeed;
    p.PreferredSpeed = Package.Speed.Walk;
}
foreach (var p in pkgs.Where(p => p != null))
    foreach (var a in reactors) a.PackageData.Add(p!.ToLink());

// ---------------------------------------------------------------- ETHOS 1.2.0 taken over (records at ETHOS id + 0x40)
// globals (settings), outcast faction, watch quest, MCM quest, halo/horns (ARMO/ARMA -> meshes of volvaga0's
// "Angelic Halos and Demonic Horns"), aura effects (ARTO + RFCT, meshes\ETHOS\aura). ETHOS_Value (0x800) is not
// taken: the moral value lives in the DLL (LGD_Moral 0x803 mirrors it).
var ethosPath = args.Length > 2 ? args[2] : Path.Combine(outDir, "..", "vendor", "ETHOS", "ETHOS.esp");
using (var ethos = SkyrimMod.CreateFromBinaryOverlay(ethosPath, SkyrimRelease.SkyrimSE))
{
    var ek = ethos.ModKey;
    var map = new Dictionary<FormKey, FormKey>();
    foreach (var r in ethos.EnumerateMajorRecords())
        if (r.FormKey.ModKey == ek && r.FormKey.ID != 0x800 && r.FormKey.ID != 0x807) map[r.FormKey] = new FormKey(key, r.FormKey.ID + 0x40);
    string Ed(string? e) => e == null ? "" : e.StartsWith("Ethos_mcm", StringComparison.OrdinalIgnoreCase) ? "LGD_MCMQuest"
        : e == "ETHOS_OutcastWatchQuest" ? "LGD_WatchQuest" : "LGD_" + e.Substring(e.IndexOf('_') + 1);
    T Take<T>(T src) where T : class, ISkyrimMajorRecordGetter
    {
        var dup = (ISkyrimMajorRecord)((ISkyrimMajorRecordGetter)src).Duplicate(map[src.FormKey], (Mutagen.Bethesda.Plugins.Records.MajorRecord.TranslationMask?)null);
        dup.RemapLinks(map);
        dup.EditorID = Ed(src.EditorID);
        report.Add($"ETHOS {src.FormKey} {src.EditorID} -> {dup.FormKey} {dup.EditorID}");
        return (T)(object)dup;
    }
    foreach (var g in ethos.Globals.Where(g => g.FormKey.ID != 0x800)) mod.Globals.Add((Global)(object)Take(g));
    foreach (var f in ethos.Factions) mod.Factions.Add((Faction)(object)Take(f));
    foreach (var a in ethos.ArmorAddons) mod.ArmorAddons.Add((ArmorAddon)(object)Take(a));
    foreach (var a in ethos.Armors) mod.Armors.Add((Armor)(object)Take(a));
    foreach (var a in ethos.ArtObjects)
    {
        var na = (ArtObject)(object)Take(a);
        // own folder: meshes\Legende\aura (tools\take_aura_assets.py copies and renames the files)
        if (na.Model?.File is { } mf && mf.ToString().StartsWith("ETHOS\\aura\\", StringComparison.OrdinalIgnoreCase))
            na.Model.File = "Legende\\aura\\" + mf.ToString().Substring("ETHOS\\aura\\".Length);
        report.Add($"  model {na.EditorID}: {na.Model?.File}");
        mod.ArtObjects.Add(na);
    }
    foreach (var v in ethos.VisualEffects) mod.VisualEffects.Add((VisualEffect)(object)Take(v));
    // no MCM (0x807): all settings are in the SKSE Menu Framework page of the DLL
    foreach (var q in ethos.Quests.Where(q => q.FormKey.ID != 0x807))
    {
        var nq = (Quest)(object)Take(q);
        if (string.Equals(nq.Filter, "ETHOS", StringComparison.OrdinalIgnoreCase)) nq.Filter = "Legende";
        if (nq.VirtualMachineAdapter != null)
        {
            foreach (var s in nq.VirtualMachineAdapter.Scripts)
            {
                if (s.Name == "ETHOS_MCM")
                {
                    s.Name = "LGD_MCM";
                    s.Properties.Clear();  // LGD_MCM finds its forms itself
                    s.Properties.Add(new ScriptStringProperty { Name = "ModName", Data = "Legende" });
                }
                else if (s.Name == "ETHOS_OutcastWatch") s.Name = "LGD_Watch";
            }
            foreach (var al in nq.VirtualMachineAdapter.Aliases)
                report.Add($"  alias scripts of {nq.EditorID}: " + string.Join(",", al.Scripts.Select(x => x.Name)));
        }
        mod.Quests.Add(nq);
    }
}

mod.ModHeader.Stats.NextFormID = 0x870;
mod.ModHeader.Stats.Version = 1.7f;  // header 1.70: 1.5.97-1.6.640 skip (or crash on) 1.71 plugins without BEES; all ids are >= 0x800
var outPath = Path.Combine(outDir, "Legende.esp");
mod.WriteToBinary(outPath);
File.WriteAllLines(Path.Combine(outDir, "Legende.esp.report.txt"), report);
foreach (var r in report) Console.WriteLine(r);
Console.WriteLine($"wrote {outPath}");

static void RetargetToPlayer(PackageDataTarget t)
{
    var st = new PackageTargetSpecificReference { CountOrDistance = t.Target?.CountOrDistance ?? 0 };
    st.Reference.SetTo(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x000014));
    t.Target = st;
    t.Type = PackageDataTarget.Types.SingleRef;
}
