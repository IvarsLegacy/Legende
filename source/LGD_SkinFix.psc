Scriptname LGD_SkinFix extends Quest
{Emergency repair for a matte body: removes empty NiOverride skin texture overrides from the player.
An override with an empty texture path is saved in the game and, on every equip or unequip, blanks the
skin's texture (most often the body's normal map), so the body turns matte and lights it wrongly.
Run from the console:  bat lgdskinfix   (or: stopquest LGD_SkinFix, then startquest LGD_SkinFix)
Only empty texture overrides are removed; real ones (e.g. a weight mod's normal map) are left alone.}

Event OnInit()
	If !IsRunning()
		Return ; OnInit also runs once when the game loads the quest; only repair when started on purpose
	EndIf
	Actor player = Game.GetPlayer()
	Bool female = player.GetActorBase().GetSex() == 1
	Int[] slots = new Int[5]
	slots[0] = 0x4  ; body
	slots[1] = 0x8  ; hands
	slots[2] = 0x80 ; feet
	slots[3] = 0x2  ; hair
	slots[4] = 0x1  ; head
	Int removed = 0
	Int s = 0
	While s < slots.Length
		Int fp = 0
		While fp < 2
			Int idx = 0
			While idx < 9
				If NiOverride.HasSkinOverride(player, female, fp == 1, slots[s], 9, idx)
					If NiOverride.GetSkinOverrideString(player, female, fp == 1, slots[s], 9, idx) == ""
						NiOverride.RemoveSkinOverride(player, female, fp == 1, slots[s], 9, idx)
						Debug.Trace("[Legende] skin fix: removed empty texture override, slot " + slots[s] + ", texture " + idx + ", first person " + (fp == 1))
						removed += 1
					EndIf
				EndIf
				idx += 1
			EndWhile
			fp += 1
		EndWhile
		s += 1
	EndWhile
	player.QueueNiNodeUpdate()
	If removed > 0
		Note("Legende: body textures repaired ({} broken entries removed).", removed)
	Else
		Note("Legende: body textures are fine, nothing to repair.")
	EndIf
	Stop()
EndEvent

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
