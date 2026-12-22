// Legende - WeltBuilder analysis helpers (--dumpsr): Skyrim Reputation's courier letters (books, quests, story manager nodes).
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;

static class Dump
{
    public static void SR(string srEsp, string dataDir)
    {
        using var sr = SkyrimMod.CreateFromBinaryOverlay(srEsp, SkyrimRelease.SkyrimSE);
        using var sk = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(dataDir, "Skyrim.esm"), SkyrimRelease.SkyrimSE);
        var byKey = new Dictionary<FormKey, IMajorRecordGetter>();
        foreach (var r in sk.EnumerateMajorRecords()) byKey[r.FormKey] = r;
        foreach (var r in sr.EnumerateMajorRecords()) byKey[r.FormKey] = r;
        string N(FormKey k) => byKey.TryGetValue(k, out var r) ? (r.EditorID ?? k.ToString()) : k.ToString();
        string Props(IEnumerable<IScriptPropertyGetter> ps) => string.Join("; ", ps.Select(p => p.Name + "=" + p switch
        {
            IScriptObjectPropertyGetter o => N(o.Object.FormKey) + (o.Alias >= 0 ? $"(alias {o.Alias})" : ""),
            IScriptFloatPropertyGetter f => f.Data.ToString(),
            IScriptIntPropertyGetter i => i.Data.ToString(),
            IScriptBoolPropertyGetter b => b.Data.ToString(),
            IScriptStringPropertyGetter s => s.Data,
            _ => p.GetType().Name,
        }));
        string Cond(IConditionGetter cd) => $"{cd.Data.GetType().Name.Replace("ConditionData", "")}({string.Join(",", cd.Data.EnumerateFormLinks().Where(l => !l.IsNull).Select(l => N(l.FormKey)))}{(cd.Data is IGetVMQuestVariableConditionDataGetter vq ? "," + vq.VariableName : "")}{(cd.Data is IGetStageDoneConditionDataGetter sd ? "," + sd.Stage : "")}) {cd.CompareOperator} {(cd is IConditionFloatGetter cf ? cf.ComparisonValue.ToString() : cd is IConditionGlobalGetter cg ? N(cg.ComparisonValue.FormKey) : "")}{(cd.Flags.HasFlag(Condition.Flag.OR) ? " OR" : "")} run={cd.Data.RunOnType}";
        Console.WriteLine("== BOOKS");
        foreach (var b in sr.Books)
        {
            Console.WriteLine($"BOOK {b.FormKey.ID:X6} {b.EditorID} name=\"{b.Name?.String}\" model={b.Model?.File} art={N(b.InventoryArt.FormKey)} flags={b.Flags} type={b.Type} teach={b.Teaches?.GetType().Name} value={b.Value} textlen={b.BookText?.String?.Length}");
            if (b.VirtualMachineAdapter != null) foreach (var s in b.VirtualMachineAdapter.Scripts) Console.WriteLine($"    script {s.Name}: {Props(s.Properties)}");
        }
        Console.WriteLine("== QUESTS");
        foreach (var q in sr.Quests)
        {
            var vm = q.VirtualMachineAdapter;
            var names = vm?.Scripts.Select(s => s.Name).ToList() ?? new();
            if (!names.Any(n => n.Contains("ourier", StringComparison.OrdinalIgnoreCase) || n.Contains("Note", StringComparison.OrdinalIgnoreCase)) && !(vm?.FileName ?? "").Contains("ourier", StringComparison.OrdinalIgnoreCase)) continue;
            Console.WriteLine($"QUEST {q.FormKey.ID:X6} {q.EditorID} flags={q.Flags} prio={q.Priority} event={q.Event} frag={vm?.FileName}");
            foreach (var s in vm!.Scripts) Console.WriteLine($"    script {s.Name}: {Props(s.Properties)}");
            if (vm is IQuestAdapterGetter qa) foreach (var f in qa.Fragments) Console.WriteLine($"    fragment stage {f.Stage} idx {f.StageIndex} -> {f.FragmentName}");
            foreach (var st in q.Stages) foreach (var le in st.LogEntries) if (le.Conditions.Count > 0) Console.WriteLine($"    stage {st.Index} conds: " + string.Join(" | ", le.Conditions.Select(Cond)));
            foreach (var cd in q.DialogConditions) Console.WriteLine($"    dlgcond {Cond(cd)}");
            foreach (var cd in q.EventConditions) Console.WriteLine($"    evcond {Cond(cd)}");
            foreach (var a in q.Aliases) Console.WriteLine($"    alias {a.ID} {a.Name} forced={N(a.ForcedReference.FormKey)} conds={string.Join(" | ", a.Conditions.Select(Cond))}");
        }
        Console.WriteLine("== SM NODES");
        foreach (var n in sr.StoryManagerQuestNodes)
        {
            Console.WriteLine($"SMQN {n.FormKey.ID:X6} {n.EditorID} parent={N(n.Parent.FormKey)} quests=[{string.Join(",", n.Quests.Select(x => N(x.Quest.FormKey)))}] conds: {string.Join(" | ", n.Conditions.Select(Cond))}");
        }
        foreach (var n in sr.StoryManagerBranchNodes) Console.WriteLine($"SMBN {n.FormKey.ID:X6} {n.EditorID} parent={N(n.Parent.FormKey)} conds: {string.Join(" | ", n.Conditions.Select(Cond))}");
        foreach (var n in sr.StoryManagerEventNodes) Console.WriteLine($"SMEN {n.FormKey.ID:X6} {n.EditorID} type={n.Type} conds: {string.Join(" | ", n.Conditions.Select(Cond))}");
    }

    // small look-ups used while choosing templates: --qf <esm> <quest edid>, --booktext <esp> <edid..>, --npc <esm> <regex>,
    // --outfit <esm> <id|part..>, --bsa <path part> <bsa..>, --pkg <esm> <regex>
    public static bool Tools(string[] args)
    {
        if (args[0] == "--qf")
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var q in m.Quests.Where(q => q.EditorID == args[2]))
                if (q.VirtualMachineAdapter is Mutagen.Bethesda.Skyrim.IQuestAdapterGetter qa)
                    foreach (var f in qa.Fragments) Console.WriteLine($"stage {f.Stage} -> {f.FragmentName}");
            return true;
        }
        if (args[0] == "--booktext")
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var b in m.Books.Where(b => args.Skip(2).Contains(b.EditorID))) Console.WriteLine($"== {b.EditorID}\n{b.BookText?.String}\n");
            return true;
        }
        if (args[0] == "--npc")
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var n in m.Npcs.Where(n => n.EditorID != null && System.Text.RegularExpressions.Regex.IsMatch(n.EditorID, args[2])))
                Console.WriteLine($"{n.FormKey.ID:X6} {n.EditorID} name={n.Name?.String} flags={n.Configuration.Flags} tmpl={n.Template.FormKey} tflags={n.Configuration.TemplateFlags} race={n.Race.FormKey} voice={n.Voice.FormKey} outfit={n.DefaultOutfit.FormKey} class={n.Class.FormKey} facs={n.Factions.Count} pkgs={n.Packages.Count} scripts={string.Join(",", n.VirtualMachineAdapter?.Scripts.Select(s => s.Name) ?? new string[0])} items={n.Items?.Count} death={n.DeathItem.FormKey} combat={n.CombatStyle.FormKey}");
            return true;
        }
        if (args[0] == "--outfit")
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            var ed = m.EnumerateMajorRecords().ToDictionary(r => r.FormKey, r => r.EditorID);
            foreach (var o in m.Outfits.Where(o => args.Skip(2).Any(a => $"{o.FormKey.ID:X6}" == a || (o.EditorID ?? "").Contains(a))))
                Console.WriteLine($"{o.FormKey.ID:X6} {o.EditorID}: " + string.Join(", ", o.Items?.Select(i => ed.GetValueOrDefault(i.FormKey)) ?? new string?[0]));
            return true;
        }
        if (args[0] == "--bsa")
        {
            foreach (var f in args.Skip(2))
            {
                var a = Mutagen.Bethesda.Archives.Archive.CreateReader(Mutagen.Bethesda.GameRelease.SkyrimSE, f);
                foreach (var e in a.Files.Where(x => x.Path.Contains(args[1], StringComparison.OrdinalIgnoreCase))) Console.WriteLine($"{Path.GetFileName(f)}: {e.Path} {e.Size}");
            }
            return true;
        }
        if (args[0] == "--pkg")
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var p in m.Packages.Where(p => p.EditorID != null && System.Text.RegularExpressions.Regex.IsMatch(p.EditorID, args[2])))
                Console.WriteLine($"{p.FormKey.ID:X6} {p.EditorID} tmpl={p.PackageTemplate.FormKey} conds={p.Conditions.Count} sched={p.ScheduleHour}/{p.ScheduleDurationInMinutes} data: " + string.Join("; ", p.Data.Select(kv => $"{kv.Key}:{kv.Value.Name}=" + (kv.Value is Mutagen.Bethesda.Skyrim.IPackageDataLocationGetter l ? (l.Location.Target?.GetType().Name + " " + (l.Location.Target is Mutagen.Bethesda.Skyrim.ILocationFallbackGetter fb ? fb.Type.ToString() : "") + " r" + l.Location.Radius) : kv.Value is Mutagen.Bethesda.Skyrim.IPackageDataBoolGetter b ? b.Data.ToString() : kv.Value is Mutagen.Bethesda.Skyrim.IPackageDataFloatGetter f ? f.Data.ToString() : kv.Value.GetType().Name))));
            return true;
        }
        if (args[0] == "--ids")   // --ids <esp>: own records (local id, type, EDID, name) for comparing builds
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var r in m.EnumerateMajorRecords().Where(r => r.FormKey.ModKey == m.ModKey).OrderBy(r => r.FormKey.ID))
                Console.WriteLine($"{r.FormKey.ID:X3} {r.GetType().Name.Replace("BinaryOverlay", "")} {r.EditorID} {(r as Mutagen.Bethesda.Plugins.Aspects.INamedGetter)?.Name}");
            return true;
        }
        if (args[0] == "--links")   // --links <esp> <master name>: records of <esp> linking into <master name>
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var r in m.EnumerateMajorRecords())
                foreach (var l in r.EnumerateFormLinks().Where(l => !l.IsNull && l.FormKey.ModKey.FileName.String.Equals(args[2], StringComparison.OrdinalIgnoreCase)))
                    Console.WriteLine($"{r.GetType().Name} {r.FormKey} {r.EditorID} -> {l.FormKey} ({l.Type.Name})");
            return true;
        }
        if (args[0] == "--dumpwelt")
        {
            using var m = Mutagen.Bethesda.Skyrim.SkyrimMod.CreateFromBinaryOverlay(args[1], Mutagen.Bethesda.Skyrim.SkyrimRelease.SkyrimSE);
            foreach (var b in m.DialogBranches) Console.WriteLine($"DLBR {b.FormKey.ID:X3} {b.EditorID} cat={b.Category} flags={b.Flags} start={b.StartingTopic.FormKey.ID:X3}");
            foreach (var t in m.DialogTopics)
            {
                Console.WriteLine($"DIAL {t.FormKey.ID:X3} {t.EditorID} \"{t.Name?.String}\" cat={t.Category} sub={t.Subtype}/{t.SubtypeName} branch={t.Branch.FormKey.ID:X3} prio={t.Priority}");
                foreach (var r in t.Responses)
                    Console.WriteLine($"   INFO {r.FormKey.ID:X3} flags={r.Flags?.Flags} conds={r.Conditions.Count} links=[{string.Join(",", r.LinkTo.Select(l => l.FormKey.ID.ToString("X3")))}] frag={r.VirtualMachineAdapter?.ScriptFragments?.FileName} props={string.Join(",", r.VirtualMachineAdapter?.Scripts.SelectMany(s => s.Properties).Select(p => p.Name + "=" + (p as Mutagen.Bethesda.Skyrim.IScriptIntPropertyGetter)?.Data) ?? new string[0])} :: {string.Join(" / ", r.Responses.Select(x => x.Text.String))}");
            }
            foreach (var n in m.Npcs) Console.WriteLine($"NPC {n.EditorID} {n.Name?.String} flags={n.Configuration.Flags} voice={n.Voice.FormKey} outfit={n.DefaultOutfit.FormKey} pkgs={n.Packages.Count} facs={n.Factions.Count} items={n.Items?.Count}");
            return true;
        }
        return false;
    }
}
