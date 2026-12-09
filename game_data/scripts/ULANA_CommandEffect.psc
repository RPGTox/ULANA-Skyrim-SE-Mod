Scriptname ULANA_CommandEffect extends ActiveMagicEffect
{The Talk / Remove / End / Gather powers and spells: the command goes to the plugin.}

Int Property CommandId Auto
{1 Talk, 2 Remove, 3 End, 4 Gather}

Event OnEffectStart(Actor akTarget, Actor akCaster)
	If akCaster == Game.GetPlayer()
		ULANA.Command(CommandId)
	EndIf
EndEvent
