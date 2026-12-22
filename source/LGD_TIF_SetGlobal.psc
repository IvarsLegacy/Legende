Scriptname LGD_TIF_SetGlobal extends TopicInfo Hidden
{Legende - greeting line fragment: sets a global and lets the speaker re-pick its package.}

GlobalVariable Property Target Auto
Float Property Value Auto

Function Fragment_0(ObjectReference akSpeakerRef)
	Target.SetValue(Value)
	Actor a = akSpeakerRef as Actor
	If a
		a.EvaluatePackage()
	EndIf
EndFunction
