Scriptname LGD_Overlays Hidden
{Legende: ETHOS 1.2.0 transformation taken over (ETHOS_Overlays). The forms live in Legende.esp at the ETHOS id + 0x40
(E/G below), the moral value comes from LegendeCore.dll, the outcast state too (same -400/-350 rule as ETHOS).
Switches: Legende.ini [Modules] Transformation / Outcast and the in-game settings (MCM / SKSE Menu Framework).
Original note: ETHOS overlays (rewritten by Claude 2026-12-07). One full, ordered apply from the current ETHOS value.
The DLL still calls Remove/SetTexture/SetColor/SetPhase separately and in no fixed order - each of them now runs the
same complete Apply(), so the last one always leaves the right result. ETHOS uses a fixed overlay slot (the last one
of each body part) instead of searching for a free slot, so overlapping calls can't grab two slots.}

String Function TexGood() Global
	Return "textures\\Legende\\overlays\\symbol.dds"
EndFunction

String Function TexEvil() Global
	Return "textures\\Legende\\overlays\\vains.dds"
EndFunction

String Function TexDefault() Global
	Return "actors\\character\\overlays\\default.dds"
EndFunction

; ETHOS form id -> the same form in Legende.esp
Form Function E(Int ethosId) Global
	Return Game.GetFormFromFile(ethosId + 0x40, "Legende.esp")
EndFunction

GlobalVariable Function G(Int id) Global
	Return E(id) as GlobalVariable
EndFunction

; setting with a default when the global is missing (older ETHOS.esp)
Float Function GV(Int id, Float def) Global
	GlobalVariable g = G(id)
	If g
		Return g.GetValue()
	EndIf
	Return def
EndFunction

Bool Function On(Int id) Global
	Return GV(id, 1.0) != 0.0
EndFunction

Float Function Value() Global
	Return LGD_Core.GetMoral()
EndFunction

; overlays, eyes, aura, halo and horns: ETHOS "show overlays" switch and the Transformation module
Bool Function LookOn() Global
	Return LGD_Core.IsModuleOn("Transformation") && On(0x805)
EndFunction

; ---------------------------------------------------------------- old entry points (DLL, MCM)
; The DLL fires SetTexture/SetColor/SetPhase at the same time (or only Remove in the neutral range). All of them redo
; the overlays; only SetPhase and Remove - which never come together - also handle horns and halo, so two calls can't
; add or remove the item against each other.
Function Remove() Global
	ApplyAll(True)
EndFunction

Function SetTexture(Int textureCode) Global
	ApplyAll(False)
EndFunction

Function SetColor(Int colorCode) Global
	ApplyAll(False)
EndFunction

Function SetPhase(Int phaseCode) Global
	ApplyAll(True)
EndFunction

; ---------------------------------------------------------------- levels
; 0 below 100 (neutral, no overlay); 1..8 in steps of 50 up to 450+ (ETHOS range is -500..500)
Int Function Level(Float v) Global
	Float a = v
	If a < 0.0
		a = -a
	EndIf
	If a < 100.0
		Return 0
	EndIf
	Int lvl = 1 + Math.Floor((a - 100.0) / 50.0)
	If lvl > 8
		lvl = 8
	EndIf
	Return lvl
EndFunction

; every 50 points something changes and it only peaks at the maximum: levels 1-4 (100/150/200/250) fade in
; 25/50/75/100 %, levels 5-8 (300/350/400/450) then glow brighter 0.5/1.0/1.5/2.0. Going back reverses it.
Float Function LevelAlpha(Int lvl) Global
	If lvl <= 0
		Return 0.0
	ElseIf lvl >= 4
		Return 1.0
	EndIf
	Return lvl * 0.25
EndFunction

Float Function LevelGlow(Int lvl) Global
	If lvl <= 4
		Return 0.0
	EndIf
	Return (lvl - 4) * 0.5
EndFunction

; colour numbers as the MCM menus store them: good 1 White, 2 Gold, 3 Blue, 4 Green; evil 5 Red, 6 Purple, 7 Black, 8 Orange
Int Function ColorFor(Int code, Bool good) Global
	If code == 1
		Return 0xFFF4E0
	ElseIf code == 2
		Return 0xFF9800
	ElseIf code == 3
		Return 0x0099FF
	ElseIf code == 4
		Return 0x00FF66
	ElseIf code == 5
		Return 0xFF0000
	ElseIf code == 6
		Return 0x9900FF
	ElseIf code == 7
		Return 0x000000
	ElseIf code == 8
		Return 0xFF6600
	EndIf
	; nothing chosen in the MCM yet: good ends white, evil ends red
	If good
		Return 0xFFF4E0
	EndIf
	Return 0xFF0000
EndFunction

; colour of a level: good starts grey, evil starts black, both move step by step to the end colour
Int Function Blend(Int c1, Int c2, Float f) Global
	Int r1 = Math.RightShift(c1, 16) % 256
	Int g1 = Math.RightShift(c1, 8) % 256
	Int b1 = c1 % 256
	Int r2 = Math.RightShift(c2, 16) % 256
	Int g2 = Math.RightShift(c2, 8) % 256
	Int b2 = c2 % 256
	Int r = (r1 + ((r2 - r1) * f)) as Int
	Int g = (g1 + ((g2 - g1) * f)) as Int
	Int b = (b1 + ((b2 - b1) * f)) as Int
	Return r * 65536 + g * 256 + b
EndFunction

Int Function LevelColor(Int lvl, Bool good, Int endColor) Global
	Int startColor = 0x000000
	If good
		startColor = 0x808080
	EndIf
	If lvl <= 1
		Return startColor
	ElseIf lvl >= 8
		Return endColor
	EndIf
	Return Blend(startColor, endColor, (lvl - 1) / 7.0)
EndFunction

Int Function GetNumSlots(String region) Global
	If region == "Body"
		Return NiOverride.GetNumBodyOverlays()
	ElseIf region == "Hands"
		Return NiOverride.GetNumHandOverlays()
	ElseIf region == "Feet"
		Return NiOverride.GetNumFeetOverlays()
	ElseIf region == "Face"
		Return NiOverride.GetNumFaceOverlays()
	EndIf
	Return 0
EndFunction

Bool Function IsEthosTexture(String tex) Global
	Return tex == TexGood() || tex == TexEvil() || LGD_Core.IsOverlayTexture(tex) || StringUtil.Find(tex, "Legende\\overlays\\gut\\") >= 0 || StringUtil.Find(tex, "ethos overlays\\") >= 0
EndFunction

; ---------------------------------------------------------------- good face patterns (1.2)
; The face gets its own pattern instead of the body tendrils. Two texture sets: vanilla head UV (most heads) and
; COR heads (COR_AllRace.esp), which lay the face out smaller and lower on the texture.
Bool Function HeadIsCOR(Actor akTarget) Global
	Int t = GV(0x824, 0.0) as Int
	If t == 1
		Return False
	ElseIf t == 2
		Return True
	EndIf
	Int cor = Game.GetModByName("COR_AllRace.esp")
	If cor == 255
		Return False
	EndIf
	ActorBase ab = akTarget.GetActorBase()
	Int n = ab.GetNumHeadParts()
	Int i = 0
	While i < n
		HeadPart hp = ab.GetNthHeadPart(i)
		If hp && hp.GetType() == 1
			Return Math.RightShift(hp.GetFormID(), 24) == cor
		EndIf
		i += 1
	EndWhile
	Return False
EndFunction

String Function FaceTex(Actor akTarget) Global
	Int p = GV(0x81E, 11.0) as Int
	String name = ""
	If p == 1
		name = "lichtzeichnung"
	ElseIf p == 2
		name = "sternbild"
	ElseIf p == 3
		name = "filigran"
	ElseIf p == 4
		name = "schimmer"
	ElseIf p == 5
		name = "tropfen"
	ElseIf p == 6
		name = "aderlicht"
	ElseIf p == 7
		name = "diadem"
	ElseIf p == 8
		name = "schwingen"
	ElseIf p == 9
		name = "traenen"
	ElseIf p == 10
		name = "runenband"
	ElseIf p == 11
		name = "aderdiadem"
	Else
		Return TexGood()
	EndIf
	If HeadIsCOR(akTarget)
		name = "cor_" + name
	EndIf
	Return "textures\\Legende\\overlays\\gut\\gesicht_" + name + ".dds"
EndFunction

; ---------------------------------------------------------------- glowing eyes (1.2)
String Function EyeNode(Actor akTarget) Global
	ActorBase ab = akTarget.GetActorBase()
	Int n = ab.GetNumHeadParts()
	Int i = 0
	While i < n
		HeadPart hp = ab.GetNthHeadPart(i)
		If hp && hp.GetType() == 2
			Return hp.GetPartName()
		EndIf
		i += 1
	EndWhile
	Return ""
EndFunction

; from 380 the eyes start to glow (good: pale white-blue, evil: red), full at 480
Bool Function Eyes(Actor akTarget, Bool female, Float v, Bool on) Global
	String node = EyeNode(akTarget)
	If node == ""
		Return False
	EndIf
	Float a = v
	If a < 0.0
		a = -a
	EndIf
	If on && On(0x81F) && a >= 380.0
		Int color = 0x1E78FF
		If GV(0x82C, 1.0) < 0.5
			color = 0xFFFFFF
		EndIf
		Float mult = (0.5 + 2.0 * Ramp(a, 380.0, 480.0)) * GV(0x818, 1.0)
		Bool black = False
		If v < 0.0
			color = 0xFF0000
			black = GV(0x82E, 1.0) < 0.5
		EndIf
		If black
			; black eyes: dark diffuse texture, no glow
			NiOverride.AddNodeOverrideString(akTarget, female, node, 9, 0, "textures\\Legende\\overlays\\boese\\augen_schwarz.dds", True)
			NiOverride.AddNodeOverrideInt(akTarget, female, node, 0, -1, 0, True)
			NiOverride.AddNodeOverrideFloat(akTarget, female, node, 1, -1, 0.0, True)
		Else
			If NiOverride.HasNodeOverride(akTarget, female, node, 9, 0)
				NiOverride.RemoveNodeOverride(akTarget, female, node, 9, 0)
				akTarget.QueueNiNodeUpdate()   ; removing an override does not restore the drawn eye by itself
			EndIf
			NiOverride.AddNodeOverrideInt(akTarget, female, node, 0, -1, color, True)
			NiOverride.AddNodeOverrideFloat(akTarget, female, node, 1, -1, mult, True)
		EndIf
		Return True
	ElseIf NiOverride.HasNodeOverride(akTarget, female, node, 1, -1)
		NiOverride.RemoveNodeOverride(akTarget, female, node, 0, -1)
		NiOverride.RemoveNodeOverride(akTarget, female, node, 1, -1)
		If NiOverride.HasNodeOverride(akTarget, female, node, 9, 0)
			NiOverride.RemoveNodeOverride(akTarget, female, node, 9, 0)
		EndIf
		; removing the overrides does not switch the glow off on the drawn eye: redraw once
		akTarget.QueueNiNodeUpdate()
		Return True
	EndIf
	Return False
EndFunction

; ---------------------------------------------------------------- aura (1.2)
; Effects that follow the player: a ground circle (from 300), a swarm around the body (from 400) and a haze at the feet (from 480).
; Good: white haze, butterflies or motes of light. Evil: red/dark haze, flies. The effect meshes are switched at
; runtime (Art.SetModelPath), so only two effect records exist. Visual effects don't survive loading a save - the
; ETHOS watch quest puts them back every few seconds while they are earned.
String Function AuraModel(Bool good, Bool swarm) Global
	Int s
	If good && !swarm
		s = GV(0x820, 1.0) as Int
		If s == 1
			Return "Legende\\aura\\gut_dunst.nif"
		ElseIf s == 2
			Return "Legende\\aura\\gut_dunst_zart.nif"
		EndIf
	ElseIf good
		s = GV(0x821, 1.0) as Int
		If s == 1
			Return "Legende\\aura\\gut_falter_ohne_wirbel.nif"
		ElseIf s == 2
			Return "Legende\\aura\\gut_falter.nif"
		ElseIf s == 3
			Return "Legende\\aura\\gut_lichter.nif"
		EndIf
	ElseIf !swarm
		s = GV(0x822, 1.0) as Int
		If s == 1
			Return "Legende\\aura\\boese_dunst.nif"
		ElseIf s == 2
			Return "Legende\\aura\\boese_dunst_dunkel.nif"
		ElseIf s == 3
			Return "Legende\\aura\\boese_kreis.nif"
		ElseIf s == 4
			Return "Legende\\aura\\boese_kreis_rauch.nif"
		EndIf
	Else
		s = GV(0x823, 1.0) as Int
		If s == 1
			Return "Legende\\aura\\boese_fliegen_ohne_wirbel.nif"
		ElseIf s == 2
			Return "Legende\\aura\\boese_fliegen.nif"
		ElseIf s == 3
			Return "Legende\\aura\\boese_fledermaeuse.nif"
		EndIf
	EndIf
	Return ""
EndFunction

Function SetAura(Actor akTarget, Int fxId, Int artId, String model) Global
	VisualEffect fx = E(fxId) as VisualEffect
	Art artObj = E(artId) as Art
	If !fx || !artObj
		Return
	EndIf
	If model == ""
		; Stop() removes one copy per call: clear every copy (a phase change can stack several)
		Int n = 0
		While n < 8 && PO3_SKSEFunctions.HasArtObject(akTarget, artObj, False) > 0
			fx.Stop(akTarget)
			n += 1
		EndWhile
		Return
	EndIf
	Int count = PO3_SKSEFunctions.HasArtObject(akTarget, artObj, False)
	Bool playing = count > 0
	; a model refresh (halo/horns/eyes) can leave a second copy of the effect attached: go back to exactly one
	If count > 1
		Int n = 0
		While n < 8 && PO3_SKSEFunctions.HasArtObject(akTarget, artObj, False) > 0
			fx.Stop(akTarget)
			n += 1
		EndWhile
		playing = False
	EndIf
	If artObj.GetModelPath() != model
		If playing
			Int n = 0
			While n < 8 && PO3_SKSEFunctions.HasArtObject(akTarget, artObj, False) > 0
				fx.Stop(akTarget)
				n += 1
			EndWhile
			playing = False
		EndIf
		artObj.SetModelPath(model)
	EndIf
	If !playing
		fx.Play(akTarget, -1.0)
	EndIf
EndFunction

Function Aura(Actor akTarget, Float v, Bool on) Global
	Float a = v
	If a < 0.0
		a = -a
	EndIf
	Bool good = v > 0.0
	String haze = ""
	String swarm = ""
	String circle = ""
	If on && a >= 480.0
		haze = AuraModel(good, False)
	EndIf
	If on && a >= 400.0
		swarm = AuraModel(good, True)
	EndIf
	If on && !good && a >= 300.0
		Int c = GV(0x82B, 1.0) as Int
		If c == 1
			circle = "Legende\\aura\\boese_kreis.nif"
		ElseIf c == 2
			circle = "Legende\\aura\\boese_kreis_rauch.nif"
		EndIf
	ElseIf on && good && a >= 300.0
		Int gc = GV(0x82D, 1.0) as Int
		If gc == 1
			circle = "Legende\\aura\\gut_kreis.nif"
		ElseIf gc == 2
			circle = "Legende\\aura\\gut_kreis_licht.nif"
		EndIf
	EndIf
	SetAura(akTarget, 0x827, 0x825, haze)
	SetAura(akTarget, 0x828, 0x826, swarm)
	SetAura(akTarget, 0x82A, 0x829, circle)
	; no WakeWatch here: LGD_Watch.OnUpdate calls this, so it would loop. LGD_PlayerAlias wakes it on events.
EndFunction

String Function RegionTex(String region, Bool good, Bool show) Global
	If !show
		Return ""
	EndIf
	String tex = LGD_Core.GetOverlayTexture(region, good)
	If tex == ""
		If good
			Return TexGood()
		EndIf
		Return TexEvil()
	EndIf
	Return tex
EndFunction

Function ClearNode(Actor akTarget, Bool female, String node) Global
	NiOverride.AddNodeOverrideString(akTarget, female, node, 9, 0, TexDefault(), True)
	NiOverride.RemoveNodeOverride(akTarget, female, node, 0, -1)
	NiOverride.RemoveNodeOverride(akTarget, female, node, 1, -1)
	NiOverride.RemoveNodeOverride(akTarget, female, node, 2, -1)
	NiOverride.RemoveNodeOverride(akTarget, female, node, 3, -1)
	NiOverride.RemoveNodeOverride(akTarget, female, node, 7, -1)
	NiOverride.RemoveNodeOverride(akTarget, female, node, 8, -1)
EndFunction

; old versions put ETHOS into any free slot - clean those up so only the fixed slot is used
; Only writes when the node really carries something of ours / really changes: rewriting overrides on the player's
; 3D after every deed (texture swaps while the frame is drawn) was needless work at the moment of a kill.
Bool Function ClearOldSlots(Actor akTarget, Bool female, String region, Int keep) Global
	Bool changed = False
	Int n = GetNumSlots(region)
	Int i = 0
	While i < n
		If i != keep
			String node = region + " [ovl" + i + "]"
			If IsEthosTexture(NiOverride.GetNodeOverrideString(akTarget, female, node, 9, 0))
				ClearNode(akTarget, female, node)
				changed = True
			EndIf
		EndIf
		i += 1
	EndWhile
	Return changed
EndFunction

Bool Function ApplyRegion(Actor akTarget, Bool female, String region, String tex, Int color, Float alpha, Float glow) Global
	Int n = GetNumSlots(region)
	If n <= 0
		Return False
	EndIf
	Int slot = n - 1
	Bool changed = ClearOldSlots(akTarget, female, region, slot)
	String node = region + " [ovl" + slot + "]"
	String have = NiOverride.GetNodeOverrideString(akTarget, female, node, 9, 0)
	If tex == ""
		If IsEthosTexture(have)
			ClearNode(akTarget, female, node)
			changed = True
		EndIf
		Return changed
	EndIf
	If have == tex && NiOverride.GetNodeOverrideInt(akTarget, female, node, 7, -1) == color && Math.Abs(NiOverride.GetNodeOverrideFloat(akTarget, female, node, 8, -1) - alpha) < 0.01 && Math.Abs(NiOverride.GetNodeOverrideFloat(akTarget, female, node, 1, -1) - glow) < 0.01
		Return changed
	EndIf
	NiOverride.AddNodeOverrideString(akTarget, female, node, 9, 0, tex, True)
	NiOverride.AddNodeOverrideInt(akTarget, female, node, 7, -1, color, True)
	NiOverride.AddNodeOverrideInt(akTarget, female, node, 0, -1, color, True)
	NiOverride.AddNodeOverrideFloat(akTarget, female, node, 2, -1, 0.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, female, node, 3, -1, 0.0, True)
	NiOverride.AddNodeOverrideFloat(akTarget, female, node, 1, -1, glow, True)
	NiOverride.AddNodeOverrideFloat(akTarget, female, node, 8, -1, alpha, True)
	Return True
EndFunction

; 0..1 between lo and hi
Float Function Ramp(Float a, Float lo, Float hi) Global
	If a <= lo
		Return 0.0
	ElseIf a >= hi
		Return 1.0
	EndIf
	Return (a - lo) / (hi - lo)
EndFunction

; Smooth transformation, changes with every single point (ETHOS -500..500):
;  100-250  the mark slowly becomes visible (good: grey, evil: black)
;  250-350  good: grey turns into white, evil: black turns into red (or the MCM colour)
;  300-480  it starts to glow and gets brighter up to the maximum
;  from 480 halo / horns
Function ApplyValue(Actor player, Float v, Bool withHead) Global
	If withHead
		HeadVisuals(player, v)
	EndIf
	Bool female = player.GetLeveledActorBase().GetSex() == 1
	Float a = v
	If a < 0.0
		a = -a
	EndIf
	GlobalVariable enabled = G(0x805)
	Bool show = False
	Bool good = v > 0.0
	Int color = 0
	; settings: maximum strength of the overlay (0.1-1.0), glow on/off and glow strength (0-2)
	Float opacity = GV(0x819, 1.0)
	If opacity < 0.05
		opacity = 0.05
	ElseIf opacity > 1.0
		opacity = 1.0
	EndIf
	Float alpha = Ramp(a, 100.0, 250.0) * opacity
	Float glow = 0.0
	If On(0x817)
		glow = 2.0 * Ramp(a, 300.0, 480.0) * GV(0x818, 1.0)
	EndIf
	If a > 100.0 && LookOn()
		show = True
		If good
			color = Blend(0x808080, ColorFor(Math.Floor(G(0x803).GetValue()), True), Ramp(a, 250.0, 350.0))
		Else
			color = Blend(0x000000, ColorFor(Math.Floor(G(0x804).GetValue()), False), Ramp(a, 250.0, 350.0))
		EndIf
	EndIf
	; the face can be switched off in the MCM / SKSE Menu Framework (body, hands and feet stay)
	; every region can have its own texture (see Overlays.ini); colour, alpha and glow are shared
	GlobalVariable face = G(0x816)
	Bool faceOn = show && (!face || face.GetValue() != 0.0)
	String faceTex = RegionTex("Face", good, faceOn)
	If good && faceTex == TexGood()
		faceTex = FaceTex(player)
	EndIf
	Bool changed = ApplyRegion(player, female, "Face", faceTex, color, alpha, glow)
	If ApplyRegion(player, female, "Body", RegionTex("Body", good, show && On(0x81A)), color, alpha, glow)
		changed = True
	EndIf
	If ApplyRegion(player, female, "Hands", RegionTex("Hands", good, show && On(0x81B)), color, alpha, glow)
		changed = True
	EndIf
	If ApplyRegion(player, female, "Feet", RegionTex("Feet", good, show && On(0x81C)), color, alpha, glow)
		changed = True
	EndIf
	Bool systemOn = LookOn()
	If Eyes(player, female, v, systemOn)
		changed = True
	EndIf
	If changed
		NiOverride.ApplyNodeOverrides(player)
	EndIf
	Aura(player, v, systemOn)
EndFunction

; ---------------------------------------------------------------- horns and halo (Morality.esp)
; Shortly before the maximum (500): from +480 the Angelic Halo, from -480 the Demonic Horns. They go away as soon
; as the value drops below that again.
Float Function HeadThreshold() Global
	Return 480.0
EndFunction

; returns True when the worn state changed (the caller then refreshes the model once)
Bool Function SetWorn(Actor akTarget, Armor item, Bool wear) Global
	If !item
		Return False
	EndIf
	Bool changed = False
	Int have = akTarget.GetItemCount(item)
	If wear
		If have == 0
			akTarget.AddItem(item, 1, True)
		EndIf
		If !akTarget.IsEquipped(item)
			akTarget.EquipItem(item, False, True)
			; only a real change counts (beast forms or other mods can refuse the item - no redraw every tick then)
			changed = akTarget.IsEquipped(item)
		EndIf
		; overlapping calls may have added more than one
		Int extra = akTarget.GetItemCount(item) - 1
		If extra > 0
			akTarget.RemoveItem(item, extra, True)
		EndIf
	ElseIf have > 0
		changed = akTarget.IsEquipped(item)
		akTarget.UnequipItem(item, False, True)
		akTarget.RemoveItem(item, have, True)
	EndIf
	Return changed
EndFunction

Function WakeWatch(Float delay = 1.0) Global
	Quest q = E(0x809) as Quest
	If !q
		Return
	EndIf
	If !q.IsRunning()
		q.Start()
	EndIf
	LGD_Watch w = q as LGD_Watch
	If w
		w.Kick(delay)
	EndIf
EndFunction

Function HeadVisuals(Actor akTarget, Float v) Global
	Armor horns = E(0x810) as Armor
	Armor halo = E(0x814) as Armor
	GlobalVariable system = G(0x802)
	Bool on = !system || system.GetValue() != 0.0
	; halo and horns go with "Show overlays, halo and horns" and can be switched off on their own (the outcast system stays)
	Bool head = on && LookOn() && On(0x81D)
	Bool c1 = SetWorn(akTarget, halo, head && v >= HeadThreshold())
	Bool c2 = SetWorn(akTarget, horns, head && v <= -HeadThreshold())
	; silent equip/unequip by script does not always redraw the head: refresh the model once when it changed
	If c1 || c2
		akTarget.QueueNiNodeUpdate()
	EndIf
	Outcast(akTarget, v, on && LGD_Core.IsModuleOn("Outcast"))
	; no WakeWatch here: LGD_Watch.OnUpdate calls this, so it would loop. LGD_PlayerAlias wakes it on events.
EndFunction

; ---------------------------------------------------------------- outcast (very evil players)
; From -400 the player joins the ETHOS outcast faction, which is an enemy of every hold's crime faction, the Imperial
; Legion, the Stormcloaks and Raven Rock: guards attack, citizens flee. Above -350 the player is forgiven again.
Float Function OutcastJoin() Global
	Return -400.0
EndFunction

Float Function OutcastLeave() Global
	Return -350.0
EndFunction

Function MakeEnemy(Faction outcast, Int id, String file) Global
	Faction other = Game.GetFormFromFile(id, file) as Faction
	If other
		outcast.SetEnemy(other)
	EndIf
EndFunction

Function SetOutcastEnemies(Faction f) Global
	MakeEnemy(f, 0x0267EA, "Skyrim.esm")  ; Whiterun
	MakeEnemy(f, 0x0267E3, "Skyrim.esm")  ; Eastmarch
	MakeEnemy(f, 0x02816B, "Skyrim.esm")  ; Rift
	MakeEnemy(f, 0x02816C, "Skyrim.esm")  ; Reach
	MakeEnemy(f, 0x02816D, "Skyrim.esm")  ; Hjaalmarch
	MakeEnemy(f, 0x02816E, "Skyrim.esm")  ; Pale
	MakeEnemy(f, 0x02816F, "Skyrim.esm")  ; Winterhold
	MakeEnemy(f, 0x028170, "Skyrim.esm")  ; Falkreath
	MakeEnemy(f, 0x029DB0, "Skyrim.esm")  ; Haafingar
	MakeEnemy(f, 0x028848, "Skyrim.esm")  ; Imperial
	MakeEnemy(f, 0x028849, "Skyrim.esm")  ; Stormcloaks
	MakeEnemy(f, 0x018279, "Dragonborn.esm")  ; Raven Rock
EndFunction

; Evil factions the outcast joins, so bandits & co. leave the player alone (Draugr / Silver Hand on purpose not)
Faction Function EvilFaction(Int i) Global
	Int[] ids = new Int[5]
	ids[0] = 0x01BCC0  ; Bandit
	ids[1] = 0x043599  ; Forsworn
	ids[2] = 0x034B74  ; Necromancer
	ids[3] = 0x026724  ; Warlock
	ids[4] = 0x027242  ; Vampire
	Return Game.GetFormFromFile(ids[i], "Skyrim.esm") as Faction
EndFunction

; joins the evil factions the player is not already in; the outcast rank remembers which ones ETHOS added
Function JoinEvil(Actor player, Faction outcast) Global
	Int mask = 0
	Int bit = 1
	Int i = 0
	While i < 5
		Faction f = EvilFaction(i)
		If f && !player.IsInFaction(f)
			player.AddToFaction(f)
			mask += bit
		EndIf
		bit *= 2
		i += 1
	EndWhile
	player.SetFactionRank(outcast, mask)
EndFunction

; leaves only the evil factions ETHOS added itself
Function LeaveEvil(Actor player, Faction outcast) Global
	Int mask = player.GetFactionRank(outcast)
	Int bit = 1
	Int i = 0
	While i < 5
		If mask >= 0 && Math.LogicalAnd(mask, bit) != 0
			Faction f = EvilFaction(i)
			If f
				player.RemoveFromFaction(f)
			EndIf
		EndIf
		bit *= 2
		i += 1
	EndWhile
EndFunction

Function Outcast(Actor player, Float v, Bool on) Global
	Faction f = E(0x808) as Faction
	If !f
		Return
	EndIf
	Bool member = player.IsInFaction(f)
	; the DLL decides (ETHOS rule: from -400 an outcast, forgiven above -350)
	Bool outcast = LGD_Core.IsOutcast()
	If on && outcast
		SetOutcastEnemies(f)

		If !member
			player.AddToFaction(f)
			JoinEvil(player, f)
			Note("Your wickedness is known everywhere. The holds see you as an enemy - bandits and their kind as one of their own.")
			Quest q = E(0x809) as Quest
			If q && !q.IsRunning()
				q.Start()
			EndIf
			LGD_Watch w = q as LGD_Watch
			If w
				w.ProvokeWatchers()
			EndIf
		EndIf
	ElseIf member && (!on || !outcast)
		LeaveEvil(player, f)
		player.RemoveFromFaction(f)
		player.StopCombatAlarm()
		Note("You are no longer seen as an outcast.")
	EndIf
EndFunction

; Applies the current ETHOS value. If the value changes while applying, it runs again (latest value wins).
Function Apply() Global
	ApplyAll(True)
EndFunction

Function ApplyAll(Bool withHead) Global
	Actor player = Game.GetPlayer()
	If !player
		Return
	EndIf
	Int tries = 0
	Float v = Value()
	While tries < 3
		ApplyValue(player, v, withHead)
		Float now = Value()
		If now == v
			Return
		EndIf
		v = now
		tries += 1
	EndWhile
EndFunction

; 1.3.0: translated notification (falls back to English without LegendeCore.dll)
Function Note(String asText, String asArg = "") Global
	String t = LGD_Core.Translate(asText, asArg)
	If t == ""
		t = asText
		Int i = StringUtil.Find(t, "{}")
		If i >= 0
			t = StringUtil.Substring(t, 0, i) + asArg + StringUtil.Substring(t, i + 2)
		EndIf
	EndIf
	Debug.Notification(t)
EndFunction
