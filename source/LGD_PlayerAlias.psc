Scriptname LGD_PlayerAlias extends ReferenceAlias
{Legende - forwards OnPlayerLoadGame to the main quest; puts halo, horns and aura back (one pass, LGD_Watch) when
something can have taken them off. Events only, no timer.}

Event OnPlayerLoadGame()
	(GetOwningQuest() as LGD_Main).OnGameLoaded()
	; a few seconds later: right after loading the actors' behavior graphs are still being built (no skeleton change then)
	LGD_Overlays.WakeWatch(5.0)
EndEvent

Event OnObjectEquipped(Form akBaseObject, ObjectReference akReference)
	; dressing again (after undressing, an outfit change, another mod's equip) can have pushed halo or horns off.
	If akBaseObject as Armor && akBaseObject != LGD_Overlays.E(0x814) && akBaseObject != LGD_Overlays.E(0x810)
		LGD_Overlays.WakeWatch()
	EndIf
EndEvent

Event OnObjectUnequipped(Form akBaseObject, ObjectReference akReference)
	; halo or horns themselves taken off (unequip all, inventory, an undress mod): they belong to the character until
	; the value drops or the player switches them off in the menu, so put them back. OStim and SexLab leave both on
	; (no-strip keywords), so this never fights a scene; other clothes coming off stay ignored.
	If akBaseObject == LGD_Overlays.E(0x814) || akBaseObject == LGD_Overlays.E(0x810)
		LGD_Overlays.WakeWatch(2.0)
	EndIf
EndEvent

Event OnRaceSwitchComplete()
	LGD_Overlays.WakeWatch()
EndEvent

Event OnLocationChange(Location akOldLoc, Location akNewLoc)
	LGD_Overlays.WakeWatch()
EndEvent
