Scriptname ULANA Hidden
{ULANA for Skyrim SE: the bridge between the SKSE plugin (ULANA.dll) and the game's scripts.
 The plugin calls the Global functions below to perform ULANA's actions; the powers and spells call
 Command(). No setting lives here: every mod setting is in ULANA's Game Mod tab.}

; ---- implemented by ULANA.dll ----

; 1 Add to conversation, 2 Remove from conversation, 3 End conversation, 4 Add Followers to Conversation (the plugin runs it on the main thread)
Function Command(Int aiCommand) Global Native

; ULANA.esp's vanilla dialogue lines: 1 Add akSpeaker to the conversation (starts one if none), 2 Remove akSpeaker
; from it (never ends the conversation). Main thread, like Command.
Function DialogueCommand(Actor akSpeaker, Int aiCommand) Global Native

; ---- called by ULANA.dll (participants kept in place) ----

; The participants of the running conversation (at most 10; an empty array: none) go into the aliases of the quest
; ULANAHold, whose packages keep them there while it lasts: a follower keeps following the player closely
; (ULANAHoldFollow: teammate, not told to wait, the player not riding), anyone else stays where they are
; (ULANAHoldStay). They look at the player. Called with the whole list each time it changes; only what changed
; is touched. The plugin leaves out anyone a quest drives (a scene, a quest alias with packages).
Function HoldParticipants(Actor[] akActors) Global
	Quest hold = Game.GetFormFromFile(0x00000880, "ULANA.esp") as Quest
	If !hold
		Return
	EndIf
	If !hold.IsRunning()
		hold.Start()
	EndIf
	Actor player = Game.GetPlayer()
	Int i = 0
	While i < 10
		ReferenceAlias slot = hold.GetAlias(i) as ReferenceAlias
		If slot
			Actor old = slot.GetActorRef()
			Actor want = None
			If i < akActors.Length
				want = akActors[i]
			EndIf
			If old != want
				If old
					slot.Clear()
					If akActors.Find(old) < 0
						old.ClearLookAt()
					EndIf
					old.EvaluatePackage()
				EndIf
				If want
					slot.ForceRefTo(want)
					want.SetLookAt(player)
					want.EvaluatePackage()
				EndIf
			EndIf
		EndIf
		i += 1
	EndWhile
EndFunction

; ---- called by ULANA.dll (actions); each returns "" on success, else the reason ----

String Function Follow(Actor akActor) Global
	If !akActor || akActor.IsDead()
		Return "not available"
	EndIf
	If akActor.IsPlayerTeammate()
		Return ""
	EndIf
	DialogueFollowerScript followers = Game.GetFormFromFile(0x000750BA, "Skyrim.esm") as DialogueFollowerScript
	If !followers
		Return "the follower system is not available"
	EndIf
	Actor current = followers.pFollowerAlias.GetActorRef()
	If current && current != akActor && !current.IsDead()
		Return "the player already has a follower"
	EndIf
	followers.SetFollower(akActor)
	Return ""
EndFunction

String Function OpenInventory(Actor akActor) Global
	If !akActor || akActor.IsDead()
		Return "not available"
	EndIf
	If akActor.IsInCombat()
		Return "in combat"
	EndIf
	akActor.OpenInventory(True)
	Return ""
EndFunction

; Lowers the relationship with the player by one rank, never below Rival (-1, no hostility). Returns the old rank.
Int Function Offend(Actor akActor) Global
	Actor player = Game.GetPlayer()
	Int rank = akActor.GetRelationshipRank(player)
	If rank > -1
		akActor.SetRelationshipRank(player, rank - 1)
	EndIf
	Return rank
EndFunction

; Puts the relationship rank back (the rank Offend returned the first time), never lower than it is now
; (the character may have become a follower since, which raises it).
Function Forgive(Actor akActor, Int aiRank) Global
	Actor player = Game.GetPlayer()
	If akActor && akActor.GetRelationshipRank(player) < aiRank
		akActor.SetRelationshipRank(player, aiRank)
	EndIf
EndFunction
