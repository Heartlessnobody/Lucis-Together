param($GameDir,$FlagrumDir,$WriterPath)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
$g=$GameDir; $lib=$FlagrumDir; Get-ChildItem $lib -Filter '*.dll' | Where-Object Name -match '^(Flagrum\.(Abstractions|Core)|Ionic|CommunityToolkit|K4os|Zstd|MemoryPack|Serilog|SixLabors)' | ForEach-Object {[Reflection.Assembly]::LoadFrom($_.FullName) | Out-Null}; 
$src="$g/datas/level/world/worldshare/worldshare_buddy.earc"
if((Get-FileHash $src).Hash -ne '53C634A6F69B5C148999303D5664E447915DE05E4D02C415EF04AF7C891B1276'){throw 'Unexpected game archive'}
$dst="$pwd/work/native-test.earc"
$uri='data://level/world/worldshare/worldshare_buddy.ebex'
function Read-Graph($archive){
  $bytes=[Flagrum.Core.Entities.Xml2.XmlBinary2Document]::ToXml($archive[$uri].GetReadableData())
  return [xml][Text.Encoding]::UTF8.GetString($bytes)
}
$a=[Flagrum.Core.Archive.EbonyArchive]::new($src)
try{
$x=Read-Graph $a
$objects=$x.package.objects
$owner=$objects.SelectSingleNode("object[@objectIndex='518']")
if($owner.path -ne 'entities_.player_change'){throw 'Unexpected owner'}
function New-TestNode($type,$properties){
  $id=$objects.ChildNodes.Count
  $path=$owner.path+".nodes_.[$id]"
  $node=$x.CreateElement('object')
  $attrs=[ordered]@{objectIndex="$id";ownerPath='nodes_';checked='True';type=$type;path=$path;name="[$id]";ownerIndex='518';owner=$owner.path}
  foreach($k in $attrs.Keys){$node.SetAttribute($k,$attrs[$k])}
  $node.InnerXml=$properties
  [void]$objects.AppendChild($node)
  $ref=$x.CreateElement('reference')
  $ref.SetAttribute('objectIndex',"$id")
  $ref.SetAttribute('reference','True')
  $ref.SetAttribute('object',$path)
  [void]$owner.nodes_.AppendChild($ref)
  return $node
}
function Connect-Pins($left,$lp,$right,$rp){
  for($i=0;$i -lt 2;$i++){
    $pin=$left.SelectSingleNode($lp.Replace('.','/'))
    if(!$pin){
      $pin=$x.CreateElement($lp)
      $pin.InnerXml='<connections_ />'
      [void]$left.PrependChild($pin)
    }
    $ref=$x.CreateElement('reference')
    $ref.SetAttribute('reference','True')
    $ref.SetAttribute('objectIndex',$right.objectIndex)
    $ref.SetAttribute('relativePath',$rp)
    $ref.SetAttribute('object',$right.path)
    [void]$pin.SelectSingleNode('connections_').AppendChild($ref)
    $left,$right=$right,$left
    $lp,$rp=$rp,$lp
  }
}
$party=New-TestNode 'Black.Sequence.Action.Level.Party.SequenceActionGetPartyMembers' '<Isolated_ type="bool">False</Isolated_><isExcludingUCPC_ type="bool">False</isExcludingUCPC_>'
$start=New-TestNode 'Black.Sequence.Event.SequenceEventPlayerStarted' ''
function New-Notice($text){
  return New-TestNode 'Black.Sequence.Action.Menu.SequenceActionInfoWindow' ('<Isolated_ type="bool">False</Isolated_><dialogFixId_ type="Fixid" /><keyHelpFixId_ type="Fixid" /><dialogString_ type="string">'+$text+'</dialogString_><dialogPos_ type="float4">0,0,0,0</dialogPos_><dialogSeconds_ type="float">3</dialogSeconds_><disableCloseSeconds_ type="float">0</disableCloseSeconds_><messageSpecificationType_ value="1" type="enum">SPECIFICATION_STRING</messageSpecificationType_><forceDisp_ type="bool">False</forceDisp_><enablePause_ type="bool">False</enablePause_><enableCancelClose_ type="bool">True</enableCancelClose_>')
}

$vectorTemplate='<Isolated_ type="bool">False</Isolated_><varRandomMin_><isBrowsable_ type="bool">False</isBrowsable_></varRandomMin_><varRandomMax_><isBrowsable_ type="bool">False</isBrowsable_></varRandomMax_><type_ value="3" type="enum">SVT_VECTOR</type_><typeLast_ value="3" type="enum">SVT_VECTOR</typeLast_><boolValue_ type="bool">False</boolValue_><intValue_ type="int">0</intValue_><floatValue_ type="float">0</floatValue_><vectorValue_ type="float4">0,0,0,0</vectorValue_><isRandom_ type="bool">False</isRandom_><randomMin_ type="float">0</randomMin_><randomMax_ type="float">100</randomMax_>'
$framework='SQEX.Ebony.Framework.Sequence'
function New-ControlGate([bool]$closed=$true) {
  New-TestNode "$framework.Action.SequenceActionGate" ('<closed_ type="bool">'+$closed.ToString()+'</closed_>')
}
function New-VectorSlot {
  New-TestNode "$framework.Variable.SequenceVariableVector" '<value_ type="float4">0,0,0,0</value_>'
}
function Set-PinLabel($node,$pin,$title) {
  $el=$x.CreateElement('pinName_')
  $el.SetAttribute('type','string')
  $el.InnerText=$title
  [void]$node.SelectSingleNode($pin).PrependChild($el)
}
function New-VectorWrite($source,$channel,$slot) {
  $assign=New-TestNode "$framework.Action.SequenceActionSetVariableWithProperty" $vectorTemplate
  Connect-Pins $source $channel $assign varGet_
  Connect-Pins $assign varSet_ $slot set_
  Set-PinLabel $assign varGet_ Value
  Set-PinLabel $assign varSet_ Value
  return $assign
}

$isolated='<Isolated_ type="bool">False</Isolated_>'
function New-Delay($seconds) {
  New-TestNode "$framework.Action.SequenceActionWaitTime" ('<delayType_ value="1" type="enum">DT_TIME</delayType_><time_ type="float">'+$seconds+'</time_><isRandom_ type="bool">False</isRandom_><forceAtPause_ type="bool">False</forceAtPause_><forceFrameCount_ type="bool">False</forceFrameCount_>')
}
function New-Branch($data,$channel) {
  $branch=New-TestNode 'Black.Sequence.Control.SequenceActionControlIf' $isolated
  Connect-Pins $data $channel $branch condition_
  return $branch
}
$pc=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorObject' '<kind_ value="30" type="enum">ACTOR_PC_WITHOUT_VEHICLE</kind_>'
function New-ActorTest($member,$exists=$false,$source=$party) {
  $op=if($exists){'2" type="enum">BOC_OPERATOR_NOT_NULL'}else{'0" type="enum">BOC_OPERATOR_EQUAL_EQUAL'}
  $cmp=New-TestNode 'Black.Sequence.Operator.Compare.SequenceOperatorCompareObject' ('<operatorType_ value="'+$op+'</operatorType_><operatorTypeLast_ value="'+$op+'</operatorTypeLast_>')
  Connect-Pins $source $member $cmp dynamicVarInputPin2_
  if($exists){Set-PinLabel $cmp dynamicVarInputPin2_ A}
  else{
    Connect-Pins $pc actor_ $cmp dynamicVarInputPin1_
    Set-PinLabel $cmp dynamicVarInputPin1_ A
    Set-PinLabel $cmp dynamicVarInputPin2_ B
  }
  return $cmp
}
function New-ActorCheck($member,$exists=$false) { New-Branch (New-ActorTest $member $exists) resultPin_ }
$reqType='Black.Sequence.Action.Level.System.SequenceActionRequestForcePlayerChange'
# The game's own player numbers: 0 Noctis, 1 Gladio, 2 Prompto, 3 Ignis.
$members='actorNoctisPin_','actorGladiolusPin_','actorPromptoPin_','actorIgnisPin_'
$inParty=@($members | ForEach-Object {New-ActorTest $_ $true})
$isPlayer=@($members | ForEach-Object {New-ActorTest $_})
$playerExists=New-ActorTest actor_ $true $pc

# Outside battle, with character $k present, not controlled, and no change pending. With $always, also in battle.
function New-Guard($k,$skip,[switch]$always) {
  $present=New-Branch $inParty[$k] resultPin_
  $played=New-Branch $isPlayer[$k] resultPin_
  $status=New-TestNode $reqType $isolated
  $pending=New-Branch $status isRequestedPin_
  $enter=$present;$refuse=@($played,$pending)
  if(!$always){
    $enter=New-TestNode 'Black.Sequence.Actor.SequenceActionGetBattleMode' ($isolated+'<updateStatusFlag_ type="bool">True</updateStatusFlag_><changeActivate_ type="bool">True</changeActivate_>')
    $fighting=New-Branch $enter bool_
    Connect-Pins $enter out_ $fighting in_
    Connect-Pins $fighting false_ $present in_
    $refuse+=$fighting
  }
  Connect-Pins $present true_ $played in_
  Connect-Pins $played false_ $pending in_
  if($skip){
    foreach($guard in $refuse){Connect-Pins $guard true_ $skip in_}
    Connect-Pins $present false_ $skip in_
  }
  return @{enter=$enter;go=$pending}
}
$once=New-ControlGate $false
$wait=New-Delay 5
Connect-Pins $start out_ $once activateAndClose_
Connect-Pins $once out_ $wait in_
Connect-Pins $once out_ (New-Notice 'Lucis Together 2.0 - Press F10 for the co-op menu') in_

# A Fixid is matched by its number, so new nodes must carry the one FFXV's own nodes use.
# Three ways to take a character. The event starts the game's own switch in this same
# script, as one of its quests does: that loads the character's playable body, moves and
# weapons, and turns the old character back into a companion. The game's change request
# should end up there too, but it can be ignored. The direct change only hands over
# control, so it is kept for comparison.
function New-ChangeEvent($k,$number,$mode,$camera) {
  $types=@('Int','Int','Fixid')
  $values=@(('<value_ type="int">'+$k+'</value_>'),'<value_ type="int">2</value_>','<value_><table_ type="string">param</table_><prefix_ type="string">CONTROL_SEQUENCE_</prefix_><value_ type="Fixid" fixid="17194926">PLAYER_CHANGE_NORMAL</value_></value_>')
  $id=$objects.ChildNodes.Count; $path=$owner.path+".nodes_.[$id]"; $pins='';$arguments=''
  foreach($i in 0..2){
    $pins+='<arg'+$i+'_ dynamic="True" type="SQEX.Ebony.Framework.Node.GraphVariableInputPin"><pinName_ type="string">Arg'+$i+'</pinName_><connections_ /><isBrowsable_ type="bool">True</isBrowsable_><pinValueType_ type="string">'+$types[$i]+'</pinValueType_></arg'+$i+'_>'
    $arguments+='<Arg'+$i+' dynamic="True" type="SQEX.Ebony.Framework.Sequence.Variable.Primitive.SequencePrimitive'+$types[$i]+'"><pDependencyPin_ objectIndex="'+$id+'" type="pointer" reference="True" relativePath="refInPorts_.arg'+$i+'_" object="'+$path+'">root.entities_.worldshare_buddy.'+$path+'.refInPorts_.arg'+$i+'_</pDependencyPin_>'+$values[$i]+'</Arg'+$i+'>'
  }
  $event=New-TestNode 'Black.Sequence.Event.Trigger.SequenceRemoteEventRequest' ('<refInPorts_>'+$pins+'</refInPorts_><eventId_ type="Fixid" fixid="17144314">WS_BUDDY_CHANGE_PLAYER</eventId_><arguments_>'+$arguments+'</arguments_><printLog_ type="bool">False</printLog_><notifyRange_ value="0" type="enum">LOCAL_MACHINE_REMOTE_EVENT</notifyRange_>')
  $i=0; foreach($source in $number,$mode,$camera){Connect-Pins $source get_ $event "refInPorts_.arg$($i)_"; $i++}
  return $event
}
$mode=New-TestNode "$framework.Variable.SequenceVariableInt" '<value_ type="int">2</value_>'
$camera=New-TestNode "$framework.Variable.SequenceVariableFixid" '<data_><table_ type="string">param</table_><prefix_ type="string">CONTROL_SEQUENCE_</prefix_><value_ type="Fixid" fixid="17194926">PLAYER_CHANGE_NORMAL</value_></data_>'
$saves='value="0" type="enum">SAVE_PLAYER_NOCTIS','value="1" type="enum">SAVE_PLAYER_GLADIOLUS','value="3" type="enum">SAVE_PLAYER_PROMPTO','value="2" type="enum">SAVE_PLAYER_IGNIS'
$takes=@(foreach($k in 0..3){
  $ask=New-Guard $k
  $number=New-TestNode "$framework.Variable.SequenceVariableInt" ('<value_ type="int">'+$k+'</value_>')
  $request=New-TestNode $reqType $isolated
  Connect-Pins $number get_ $request characterNoPin_
  Connect-Pins $mode get_ $request eventTypeNoPin_
  Connect-Pins $camera get_ $request cameraIDPin_
  Connect-Pins $ask.go false_ $request inPin_
  $force=New-Guard $k
  $direct=New-TestNode 'Black.Sequence.Action.Level.SequenceActionChangePlayer' ($isolated+'<playerBankNumber_ value="-1" type="enum">SAVE_PLAYER_NONE</playerBankNumber_>')
  Connect-Pins $party $members[$k] $direct newPlayer_
  Connect-Pins $force.go false_ $direct in_
  $begin=New-Guard $k
  $still=New-TestNode 'Black.Sequence.Control.GameFlag.SequenceActionControlIfGameFlagFixId' '<label_ type="Fixid" fixid="17190020">PLAYER_CHANGE_CHANGING</label_><value_ type="int">0</value_><operater_ value="0" type="enum">EQUAL</operater_>'
  $event=New-ChangeEvent $k $number $mode $camera
  Connect-Pins $begin.go false_ $still in_
  # Gladio's and Ignis's first switch ends with tips that pause the game until they are
  # closed, which would hold up the other player. FFXV shows them while this flag is 0.
  $tips=@{1='fixid="17193629">PLAYER_CHANGE_TUTORIAL_G';3='fixid="17193637">PLAYER_CHANGE_TUTORIAL_I'}[$k]
  # The game's own on/off setting for character changes is left alone. The story uses it, there
  # is no node that reads it, and locking it did not stop FFXV from putting Noctis back.
  if($tips){
    $seen=New-TestNode 'Black.Sequence.Control.GameFlag.SequenceActionControlSetGameFlagFixId' ('<label_ type="Fixid" '+$tips+'</label_><value_ type="int">1</value_><isFixid_ type="bool">False</isFixid_>')
    Connect-Pins $seen out_ $event in_
    $last=$seen
  }else{$last=$event}
  Connect-Pins $still true_ $last in_
  # The full change first hands over control directly, which also makes $k the party's
  # leader, and then starts the game's switch for the body, moves and weapons.
  $full=New-Guard $k
  $free=New-TestNode 'Black.Sequence.Control.GameFlag.SequenceActionControlIfGameFlagFixId' '<label_ type="Fixid" fixid="17190020">PLAYER_CHANGE_CHANGING</label_><value_ type="int">0</value_><operater_ value="0" type="enum">EQUAL</operater_>'
  $lead=New-TestNode 'Black.Sequence.Action.Level.SequenceActionChangePlayer' ($isolated+'<playerBankNumber_ value="-1" type="enum">SAVE_PLAYER_NONE</playerBankNumber_>')
  Connect-Pins $party $members[$k] $lead newPlayer_
  Connect-Pins $full.go false_ $free in_
  Connect-Pins $free true_ $lead in_
  Connect-Pins $lead out_ $last in_
  # The party change is how FFXV's multiplayer mode plays someone else, and how chapter 13
  # plays Gladio with Ignis: a new party with $k in the first place, then the same number for
  # the player. The save numbers swap Prompto and Ignis. It names all four, so it needs all
  # four present, or it would add someone the story has taken away.
  $regroup=New-Guard $k
  $idle=New-TestNode 'Black.Sequence.Control.GameFlag.SequenceActionControlIfGameFlagFixId' '<label_ type="Fixid" fixid="17190020">PLAYER_CHANGE_CHANGING</label_><value_ type="int">0</value_><operater_ value="0" type="enum">EQUAL</operater_>'
  Connect-Pins $regroup.go false_ $idle in_
  $from=$idle
  foreach($j in 0..3){if($j -ne $k){$here=New-Branch $inParty[$j] resultPin_;Connect-Pins $from true_ $here in_;$from=$here}}
  $order=@($k)+@(0,1,3,2|Where-Object {$_ -ne $k})
  $slots='';foreach($i in 0..3){$slots+='<partySaveBankNumber'+($i+1)+'_ '+$saves[$order[$i]]+'</partySaveBankNumber'+($i+1)+'_>'}
  $group=New-TestNode 'Black.Sequence.Actor.SequenceActionChangeParty' ($isolated+'<isUseRayCheck_ type="bool">False</isUseRayCheck_><UpperExtentOffset type="float">2</UpperExtentOffset><LowerExtentOffset type="float">3</LowerExtentOffset><isSpecifyParty_ type="bool">True</isSpecifyParty_>'+$slots+'<isSpecifyGuestParty_ type="bool">False</isSpecifyGuestParty_><partySaveBankNumber5_ value="-1" type="enum">SAVE_PLAYER_NONE</partySaveBankNumber5_><isNeedSetUserControlActor_ type="bool">True</isNeedSetUserControlActor_><drawMenu_ type="bool">False</drawMenu_><toReleasePartyOverride_ type="bool">True</toReleasePartyOverride_><joinToBattle_ type="bool">False</joinToBattle_><noRefreshParty_ type="bool">False</noRefreshParty_>')
  $play=New-TestNode 'Black.Sequence.Action.Level.SequenceActionChangePlayer' ($isolated+'<playerBankNumber_ '+$saves[$k]+'</playerBankNumber_>')
  Connect-Pins $from true_ $group in_
  Connect-Pins $group started_ $play in_
  @{regroup=$regroup;group=$group;play=$play;ask=$ask;force=$force;begin=$begin;still=$still;last=$last;full=$full;lead=$lead;free=$free;event=$event;number=$number;request=$request;direct=$direct}
})

function New-SumVector($first,$firstPin,$second,$secondPin) {
  $sum=New-TestNode 'Black.Sequence.Operator.SequenceOperatorCalculateVector' '<operatorType_ value="1" type="enum">BV_OPERATOR_ADD</operatorType_><operatorTypeLast_ value="1" type="enum">BV_OPERATOR_ADD</operatorTypeLast_><setPin_><pinName_ type="string">Set</pinName_><isBrowsable_ type="bool">False</isBrowsable_></setPin_>'
  Connect-Pins $first $firstPin $sum dynamicVarInputPin1_
  Connect-Pins $second $secondPin $sum dynamicVarInputPin2_
  Set-PinLabel $sum dynamicVarInputPin1_ A
  Set-PinLabel $sum dynamicVarInputPin2_ B
  return $sum
}

# Every tagged vector is published twice as often as it repeats: W carries the tag
# plus an alternating phase, so the DLL can tell live slots from compiled copies.
function New-TaggedWrite($reader,$slot,$marker,$port="vector_") {
  $split=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
  $join=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
  $tag=New-TestNode "$framework.Variable.SequenceConstFloat" ('<value_ type="float">'+$marker+'</value_>')
  Connect-Pins $reader $port $split v_
  foreach($axis in 'x_','y_','z_'){Connect-Pins $split $axis $join $axis}
  Connect-Pins $tag out_ $join w_
  New-VectorWrite $join out_ $slot
}
function New-ConstVector($x3,$y3,$z3,$w3=0) {
  New-TestNode "$framework.Variable.SequenceConstVector" ("<value_ type=`"float4`">$x3,$y3,$z3,$w3</value_>")
}
function New-ActorVector($kind,$source,$pin) {
  $v=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' ('<kind_ '+$kind+'</kind_>')
  Connect-Pins $source $pin $v inValue_
  return $v
}
$local=New-ActorVector 'value="0" type="enum">POSITION' $pc actor_
$rotation=New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $pc actor_
$own=New-VectorSlot
$pos=New-VectorSlot
$rot=New-VectorSlot
$facing=New-VectorSlot
$inbox=New-VectorSlot
$echo=New-VectorSlot

# Status vector, tag 6817421. X: feature bits. Y: characters standing in the world, one bit
# each, plus 16 times the same bits for the game's party list. Z: the controlled member's bit, plus 16 * (1 + the companion's number).
# Feature bits: 1 = place command, 2 = character swap, 4 = shared fight, 8 = the companion's rotation, tag 6917421,
# 128 = the party change, 64 = the save block, 512 = the party commands and the party list, 2048 = the go commands, 4096 = all four members, see Members.ps1, 16384 = the save command. 256 is added at run time on the main map (Leide, Duscae and Cleigne).
# 8192 = the report of FFXV's event mode: 1024 is added at run time while it is off. In that mode FFXV hides
# its displays and its menu. It is on in cutscenes, and while an area is loaded until the game is shown.
# 32768 = the companion and the members stay held and take orders in battle too.
$features=64255
$status=New-VectorSlot
$world=New-VectorSlot
$map=New-TestNode 'Black.Sequence.Action.WorldMap.SequenceActionGetWorldMapType' $isolated
$onMap=New-VectorWrite (New-ConstVector 256 0 0) out_ $world
# A side branch: if this node ever answers nothing, the loops below still run.
Connect-Pins $wait out_ $map in_
Connect-Pins $map LUCHIL_ $onMap in_
$calm=New-VectorSlot
$sum=New-VectorSlot
$bits=@(foreach($k in 0..3){@{party=New-ConstVector 0 (1 -shl $k) 0;player=New-ConstVector 0 0 (1 -shl $k)}})
# Who stands in the world and who is in the party are two things. In a live test the health
# panel lost Gladio at once, while he stayed where he was: FFXV's story scripts take the
# bodies away themselves. So ask for the list too, with the game's own check, which numbers
# people by save slot. It is a side branch, and answers in the next report. No bit at all
# means no answer, since Noctis is always in.
$listed=New-VectorSlot
$partyList=New-TestNode 'Black.Sequence.Action.Level.Party.SequenceActionCheckParty' ($isolated+((0..8 | ForEach-Object {'<member'+$_+'CheckType_ value="2" type="enum">CHECK_TYPE_ANY</member'+$_+'CheckType_>'}) -join ''))
$listings=@(foreach($k in 0..3){
  $listing=New-VectorWrite (New-SumVector $listed get_ (New-ConstVector 0 (16 -shl $k) 0) out_) outputPin_ $listed
  Connect-Pins $partyList "member$((0,1,3,2)[$k])ExistPin_" $listing in_
  $listing
})
function New-StatusReport($phase) {
  $first=New-VectorWrite (New-SumVector (New-SumVector (New-SumVector $sum get_ $world get_) outputPin_ $calm get_) outputPin_ $listed get_) outputPin_ $sum
  $clear=New-VectorWrite (New-ConstVector 0 0 0) out_ $listed
  Connect-Pins $first out_ $clear in_
  Connect-Pins $clear out_ $partyList inPin_
  # Another side branch. Its answer is part of the next report.
  $unsure=New-VectorWrite (New-ConstVector 0 0 0) out_ $calm
  $mode=New-TestNode 'Black.Sequence.Action.Level.LevelMode.SequenceActionGetLevelMode' ($isolated+'<blackLevelMode_ value="1" type="enum">BLM_EVENT</blackLevelMode_>')
  $isCalm=New-VectorWrite (New-ConstVector 1024 0 0) out_ $calm
  Connect-Pins $first out_ $unsure in_
  Connect-Pins $unsure out_ $mode checkMode_
  Connect-Pins $mode falsePin_ $isCalm in_
  $previous=$null
  foreach($k in 0..3){
    foreach($test in @($inParty[$k],$bits[$k].party),@($isPlayer[$k],$bits[$k].player)){
      $branch=New-Branch $test[0] resultPin_
      if($previous){Connect-Pins $previous.branch false_ $branch in_;Connect-Pins $previous.add out_ $branch in_}else{Connect-Pins $clear out_ $branch in_}
      $add=New-VectorWrite (New-SumVector $sum get_ $test[1] out_) outputPin_ $sum
      Connect-Pins $branch true_ $add in_
      $previous=@{branch=$branch;add=$add}
    }
  }
  $publish=New-TaggedWrite $sum $status (6817421+$phase) get_
  Connect-Pins $previous.branch false_ $publish in_
  Connect-Pins $previous.add out_ $publish in_
  return @{enter=$first;publish=$publish;first=$first}
}
$reports=(New-StatusReport 0),(New-StatusReport 1)

# The echoed command, shared by every lane.
$zero=New-TestNode "$framework.Variable.SequenceConstFloat" '<value_ type="float">0</value_>'
$split=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
Connect-Pins $echo get_ $split v_
$delta=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
foreach($axis in 'x_','z_'){Connect-Pins $split $axis $delta $axis}
foreach($axis in 'y_','w_'){Connect-Pins $zero out_ $delta $axis}
function New-CommandComparison($id){
  $idNode=New-TestNode "$framework.Variable.SequenceConstFloat" ('<value_ type="float">'+$id+'</value_>')
  $eq=New-TestNode "$framework.Variable.SequenceOperatorCompare" '<operator_ value="0" type="enum">EQUAL_EQUAL</operator_>'
  Connect-Pins $split y_ $eq in1_
  Connect-Pins $idNode out_ $eq in2_
  return $eq
}
function New-Threshold($value,[bool]$above){
  $limit=New-TestNode "$framework.Variable.SequenceConstFloat" ('<value_ type="float">'+$value+'</value_>')
  $gt=New-TestNode "$framework.Variable.SequenceOperatorCompare" '<operator_ value="4" type="enum">GREATER_THAN</operator_>'
  $y,$l=if($above){'in1_','in2_'}else{'in2_','in1_'}
  Connect-Pins $split y_ $gt $y
  Connect-Pins $limit out_ $gt $l
  return $gt
}
$cmp=New-Threshold 0 $true
# Positive commands below three carry a small relative Y step biased by two.
# 999997 carries a nonzero facing vector. Neither uses the ground move path.
$airCmp=New-Threshold 3 $false
$faceCmp=New-CommandComparison 999997
$idleCmp=New-CommandComparison 999998
# 999900+k requests character k, 999905+k changes to k directly, 999910+k makes
# k the companion that follows commands. None of them moves an actor.
$controlLow=New-Threshold 999899 $true
$controlHigh=New-Threshold 999960 $false
$guardCmp=New-CommandComparison 999925
$allowCmp=New-CommandComparison 999926
$shownCmp=New-CommandComparison 999927
$saveCmp=New-CommandComparison 999928
$freeCmp=New-CommandComparison 999929
$askCmp=@(foreach($k in 0..3){New-CommandComparison (999900+$k)})
$forceCmp=@(foreach($k in 0..3){New-CommandComparison (999905+$k)})
$fullCmp=@(foreach($k in 0..3){New-CommandComparison (999920+$k)})
# 999925 to 999929 belong to the travel commands.
$groupCmp=@(foreach($k in 0..3){New-CommandComparison (999930+$k)})
$eventCmp=@(foreach($k in 0..3){New-CommandComparison (999915+$k)})
$laneCmp=@(foreach($k in 0..3){New-CommandComparison (999910+$k)})
$airVector=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
foreach($axis in 'x_','y_','z_'){Connect-Pins $split $axis $airVector $axis}
Connect-Pins $zero out_ $airVector w_
$airDelta=New-SumVector $airVector out_ (New-ConstVector 0 -2 0) out_
# Above 1000000 a command puts the companion at an absolute X/Z. Its height is
# Y - 1020000. This is the game's own action for placing a party member. Its ground
# check looks 2 units up and 3 down, and leaves the actor alone without ground.
$placeCmp=New-Threshold 1000000 $true
$placeTarget=New-SumVector $airVector out_ (New-ConstVector 0 -1020000 0) out_
$stock=$objects.SelectSingleNode("object[@objectIndex='835']")
if($stock.type -ne 'Black.Sequence.Action.Actor.SequenceActionActorSetTransform'){throw 'Missing transform template'}
$placeProps=($stock.ChildNodes|Where-Object {$_.LocalName -notin 'in_','out_','actor_','position_','rotation_'}|ForEach-Object {$_.OuterXml}) -join ''
$placeProps=$placeProps.Replace('isUseRayCheck_ type="bool">False','isUseRayCheck_ type="bool">True').Replace('isForceCreateActor_EvenRayCheckNG_ type="bool">True','isForceCreateActor_EvenRayCheckNG_ type="bool">False')

# Above 1040000 a command takes this player to an absolute X/Z on the main map. This is how a second
# player gets to the host. The friend's own story state stays loaded. Saving is blocked first and stays
# blocked, so that their save stays as it was until they load one again. Only command 999926 allows it.
# There are two ways, each with its own height base. Command 999927 ends both: the DLL has seen the
# player stand on ground, so the game is shown again.
# 1100000: loads the area anew around the player, as when FFXV returns the party to a dungeon's
# entrance. FFXV holds the player until there is ground. A second one started before the first had
# ended left FFXV on its loading screen, so the DLL waits for minutes if it must.
# 1060000: for when the first way fails. Moves the player as FFXV does when it takes them back to a
# distant Regalia, waits for the land, and then looks for ground every 3 seconds. The land may be a
# dungeon that the wait does not know of, so gravity is off until the end. Without that the player
# fell through the world in a live run.
$goCmp=New-Threshold 1040000 $true
function New-SaveBlock {New-TestNode 'Black.Sequence.Action.Save.SequenceActionForbidAutoSave' ($isolated+'<notForbidFastTravel_ type="bool">False</notForbidFastTravel_><notForbidSaveAnyWhere_ type="bool">False</notForbidSaveAnyWhere_><onlyForbidReturnCamp_ type="bool">False</onlyForbidReturnCamp_><forbidType_ value="0" type="enum">TYPE_DEFAULT</forbidType_>')}
$block=New-SaveBlock
$allow=New-SaveBlock
$goBattle=New-TestNode 'Black.Sequence.Actor.SequenceActionGetBattleMode' ($isolated+'<updateStatusFlag_ type="bool">True</updateStatusFlag_><changeActivate_ type="bool">True</changeActivate_>')
$goFighting=New-Branch $goBattle bool_
$goStill=New-TestNode 'Black.Sequence.Control.GameFlag.SequenceActionControlIfGameFlagFixId' '<label_ type="Fixid" fixid="17190020">PLAYER_CHANGE_CHANGING</label_><value_ type="int">0</value_><operater_ value="0" type="enum">EQUAL</operater_>'
$goOnce=New-ControlGate $false
$goBlock=New-SaveBlock
$goSpot=New-VectorSlot
Connect-Pins $goBattle out_ $goFighting in_
Connect-Pins $goFighting false_ $goStill in_
Connect-Pins $goStill true_ $goOnce activateAndClose_
$fade='<interpMode_ value="2" type="enum">IM_SPLINE</interpMode_><time_ type="float">0.666</time_><color_ type="Color">0,0,0,1</color_><forceAtPause_ type="bool">False</forceAtPause_><fadeSound_ value="0" type="enum">NONE_SOUND_FADE</fadeSound_>'
$dark=New-TestNode 'Black.Sequence.ScreenEffect.SequenceActionColorFadeOut' ($isolated+$fade)
$light=New-TestNode 'Black.Sequence.ScreenEffect.SequenceActionColorFadeIn' ($isolated+$fade)
# After 90 seconds the script shows the game again in any case, and only then takes another trip, so
# that no old timer cuts one short.
$goShow=New-ControlGate $true
$goEnd=New-ControlGate $true
$goHold=New-ControlGate $true
$shown=New-ControlGate $false
# 999928: an ordinary save at this moment, set up as when the player goes to the training arena.
$keepNow=New-TestNode 'Black.Sequence.Action.Save.SequenceActionSave' ($isolated+'<save_type_ value="0" type="enum">SAVE_TYPE_STAY</save_type_><restartPointId_ type="Fixid" />')
Connect-Pins $pc actor_ $keepNow actor_
# 999929: leaves the event mode, as FFXV's own script does after it has loaded an area anew, and allows the
# menu, as its script does when it returns the party to a dungeon's entrance. For when FFXV has not done so itself.
$endScene=New-TestNode 'Black.Sequence.Action.Level.LevelMode.SequenceActionSetLevelModeNew' ($isolated+'<blackLevelMode_ value="1" type="enum">BLM_EVENT</blackLevelMode_><eventModeLayer_ value="0" type="enum">BEML_BASE</eventModeLayer_><eventId_ type="Fixid" /><pcControlFlag_ type="bool">False</pcControlFlag_><cameraFadeFlag_ type="bool">False</cameraFadeFlag_><isEnableMotionBlur_ type="bool">False</isEnableMotionBlur_><isNeedToShowRegalia_ type="bool">False</isNeedToShowRegalia_><preparedFadeInFrame_ type="int">-1</preparedFadeInFrame_><fadeOutFrame_ type="int">-1</fadeOutFrame_><fadeInFrame_ type="int">-1</fadeInFrame_><isEnableSkip_ type="bool">False</isEnableSkip_><eventSkipFadeOutFrame_ type="int">20</eventSkipFadeOutFrame_><eventSkipFadeInFrame_ type="int">20</eventSkipFadeInFrame_>')
$menuOn=New-TestNode 'Black.Sequence.Action.Level.System.SequenceActionSetSystemToggle' ($isolated+'<systemToggle_ value="51" type="enum">SYSTEM_TOGGLE_ITEM_MENU</systemToggle_><flag_ type="bool">True</flag_>')
$freeing=New-ControlGate $false
Connect-Pins $freeing out_ $endScene disablePin_
Connect-Pins $freeing out_ $menuOn in_
$goFail=New-Delay 90
Connect-Pins $goShow out_ $light in_
foreach($gate in $goShow,$goEnd){Connect-Pins $goFail out_ $gate activateAndClose_}
Connect-Pins $goFail out_ $goOnce open_
Connect-Pins $shown out_ $light in_
foreach($gate in $goShow,$goEnd){Connect-Pins $shown out_ $gate activateAndClose_}
# Keep the target before the one-shot inbox moves on, then let the screen go dark.
$goAnew=New-Branch (New-Threshold 1080000 $true) out_
$goWays=@(foreach($base in 1060000,1100000){
  $keep=New-VectorWrite (New-SumVector $airVector out_ (New-ConstVector 0 (-$base) 0) out_) outputPin_ $goSpot
  $pause=New-Delay '1.2'
  Connect-Pins $keep out_ $goBlock forbid_
  Connect-Pins $keep out_ $dark in_
  Connect-Pins $keep out_ $goShow open_
  Connect-Pins $keep out_ $goFail in_
  Connect-Pins $keep out_ $pause in_
  @{keep=$keep;pause=$pause}
})
Connect-Pins $goOnce out_ $goAnew in_
Connect-Pins $goAnew false_ $goWays[0].keep in_
Connect-Pins $goAnew true_ $goWays[1].keep in_
$goLoad=New-TestNode 'Black.Sequence.Action.Level.SequenceActionSetAreaReStart' ($isolated+'<restartPosition_ type="float4">0,0,0,0</restartPosition_><restartFixId_ type="Fixid" /><isUseCampPoint_ type="bool">False</isUseCampPoint_><isUseReturnInfo_ type="bool">False</isUseReturnInfo_><isClearWorldPackage_ type="bool">True</isClearWorldPackage_><isClearUniversalPackage_ type="bool">False</isClearUniversalPackage_><debugSceneLabelFixId_ type="Fixid" /><isAutoRestartPackage_ type="bool">True</isAutoRestartPackage_><isSetNewGame_ type="bool">False</isSetNewGame_><isSetNewGamePlus_ type="bool">False</isSetNewGamePlus_><isMobhuntFirstTravel_ type="bool">False</isMobhuntFirstTravel_><isReturnDungeonEntrance_ type="bool">True</isReturnDungeonEntrance_><isReturnFromTutorialToWorld_ type="bool">False</isReturnFromTutorialToWorld_><tutorialFixId0_ type="Fixid" /><tutorialFixId1_ type="Fixid" /><tutorialFixId2_ type="Fixid" /><isSetLoadGameCarnival_ type="bool">False</isSetLoadGameCarnival_>')
Connect-Pins $goWays[1].pause out_ $goLoad in_
Connect-Pins $goSpot get_ $goLoad valueRestartPosition_
Connect-Pins $rotation vector_ $goLoad valueRestartRotation_
$goAgain=New-Delay 3
function New-Move([bool]$teleport,[bool]$ground,[string]$turn,[bool]$check=$false) {
  $props=$isolated+'<entityGroupFlag_ type="bool">False</entityGroupFlag_><isTeleportCamera_ type="bool">'+$teleport+'</isTeleportCamera_><affectRotTypeForTargetActorPin_ '+$turn+'</affectRotTypeForTargetActorPin_><isUseRayCheck_ type="bool">'+$check+'</isUseRayCheck_><isForceCreateActor_EvenRayCheckNG_ type="bool">'+(!$check)+'</isForceCreateActor_EvenRayCheckNG_><upperRayOffset type="float">2</upperRayOffset><lowerRayOffset type="float">3</lowerRayOffset><bRayCastShiftBlockCollision_ type="bool">False</bRayCastShiftBlockCollision_><isRaycastBGOnly_ type="bool">False</isRaycastBGOnly_><waitCollisionAfterSetTrans_ type="bool">'+$ground+'</waitCollisionAfterSetTrans_><isAffectRotYTargetActorPin_ type="bool">False</isAffectRotYTargetActorPin_><isWorldRotationOffset_ type="bool">False</isWorldRotationOffset_><isMoveToTargetActorScene_ type="bool">False</isMoveToTargetActorScene_><rotatePositionOffsetWithTargetActorRotation type="bool">False</rotatePositionOffsetWithTargetActorRotation>'
  $move=New-TestNode $stock.type $props
  Connect-Pins $goSpot get_ $move position_
  return $move
}
$goThere=New-Move $true $true 'value="0" type="enum">ROT_NONE'
$goDown=New-Move $true $false 'value="0" type="enum">ROT_NONE' $true
foreach($move in $goThere,$goDown){Connect-Pins $pc actor_ $move actor_}
$goLand=New-TestNode 'Black.Sequence.Action.WorldMap.SequenceActionWaitTerrainLoading' ($isolated+'<waitCurve_ type="bool">True</waitCurve_><waitFoliage_ type="bool">False</waitFoliage_><waitPackages_ type="bool">True</waitPackages_>')
function New-Gravity([bool]$on){
  $node=New-TestNode 'Black.Sequence.Actor.SequenceActionActorSetGravity' ($isolated+'<gravityEnabled_ type="bool">'+$on+'</gravityEnabled_><gravityAcceleration_ type="float">9.8</gravityAcceleration_>')
  Connect-Pins $pc actor_ $node actor_
  return $node
}
$goFloat=New-Gravity $false
$goWeigh=New-Gravity $true
foreach($gate in $goEnd,$goHold){Connect-Pins $goWays[0].keep out_ $gate open_}
Connect-Pins $goWays[0].pause out_ $goFloat in_
Connect-Pins $goFloat out_ $goThere in_
Connect-Pins $goThere out_ $goLand in_
Connect-Pins $goLand finished_ $goHold in_
Connect-Pins $goHold out_ $goDown in_
Connect-Pins $goDown out_ $goAgain in_
Connect-Pins $goAgain out_ $goHold in_
Connect-Pins $goEnd out_ $goHold activateAndClose_
Connect-Pins $goEnd out_ $goWeigh in_
# The party stands around the player, as when the game returns it to a dungeon's entrance.
$last=$goWeigh
$goParty=@(foreach($spot in @('actorIgnisPin_','0 0 -1'),@('actorPromptoPin_','0 0 1'),@('actorGladiolusPin_','-1 0 0')){
  $offset=[int[]]($spot[1] -split ' ')
  $move=New-Move $false $false 'value="1" type="enum">ROT_Y'
  Connect-Pins $party $spot[0] $move actor_
  Connect-Pins (New-ConstVector $offset[0] $offset[1] $offset[2]) out_ $move positionOffset_
  Connect-Pins $last out_ $move in_
  $last=$move
  $move
})

# 999940 plus one bit per member sets the party, with the game's own action. It fills and
# empties the party the same way when it returns Noctis to Gralea, and these are the
# settings it uses there. Noctis is always in, and nobody can remove the character being
# played. Never in battle or during a character change.
# The game's save slots have Ignis and Prompto the other way round from its player numbers.
# The even numbers, one lower, do the same but also release a party override, as most of the
# story's own uses do. The DLL tries them when the first way did not bring somebody back.
$bank=@('0" type="enum">SAVE_PLAYER_NOCTIS','1" type="enum">SAVE_PLAYER_GLADIOLUS','3" type="enum">SAVE_PLAYER_PROMPTO','2" type="enum">SAVE_PLAYER_IGNIS')
# Whoever had no body before comes back about 150 units away, as a live test showed, and then
# walks for more than a minute. So he is placed beside the player as soon as he is there: three
# tries, and only the first one that finds him moves him. The mark is made before the change.
$beside=@(foreach($k in 1,2,3){
  $wasHere=New-Branch $inParty[$k] resultPin_
  $isNew=New-ControlGate $true
  Connect-Pins $wasHere false_ $isNew open_
  $may=New-Guard $k
  $where=New-VectorSlot
  $offset=New-ConstVector @{1='1.6';2='-0.8';3='-0.8'}[$k] 0 @{1='0';2='1.4';3='-1.4'}[$k]
  $aside=New-VectorWrite (New-SumVector $local vector_ $offset out_) outputPin_ $where
  $bring=New-TestNode $stock.type $placeProps
  Connect-Pins $may.go false_ $isNew activateAndClose_
  Connect-Pins $isNew out_ $aside in_
  Connect-Pins $aside out_ $bring in_
  Connect-Pins $party $members[$k] $bring actor_
  Connect-Pins $where get_ $bring position_
  Connect-Pins (New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $party $members[$k]) vector_ $bring rotation_
  @{mark=$wasHere;may=$may;isNew=$isNew;bring=$bring}
})
$soon=@(foreach($seconds in '0.5','1.5','3'){$d=New-Delay $seconds;foreach($whom in $beside){Connect-Pins $d out_ $whom.may.enter in_};$d})
$sets=@(foreach($m in 1,3,5,7,9,11,13,15){foreach($release in 0,1){
  $setBattle=New-TestNode 'Black.Sequence.Actor.SequenceActionGetBattleMode' ($isolated+'<updateStatusFlag_ type="bool">True</updateStatusFlag_><changeActivate_ type="bool">True</changeActivate_>')
  $setFighting=New-Branch $setBattle bool_
  $setStill=New-TestNode 'Black.Sequence.Control.GameFlag.SequenceActionControlIfGameFlagFixId' '<label_ type="Fixid" fixid="17190020">PLAYER_CHANGE_CHANGING</label_><value_ type="int">0</value_><operater_ value="0" type="enum">EQUAL</operater_>'
  foreach($whom in $beside){Connect-Pins $setBattle out_ $whom.mark in_}
  Connect-Pins $setBattle out_ $setFighting in_
  Connect-Pins $setFighting false_ $setStill in_
  $from=$setStill;$pin='true_'
  foreach($k in 1,2,3){if(!($m -band (1 -shl $k))){
    $away=New-Branch $isPlayer[$k] resultPin_
    Connect-Pins $from $pin $away in_
    $from=$away;$pin='false_'
  }}
  $places=''
  foreach($place in 0..3){ # in the order of the save slots
    $k=0,1,3,2 | Select-Object -Index $place
    $who=if($m -band (1 -shl $k)){$bank[$k]}else{'-1" type="enum">SAVE_PLAYER_NONE'}
    $places+='<partySaveBankNumber'+($place+1)+'_ value="'+$who+'</partySaveBankNumber'+($place+1)+'_>'
  }
  $change=New-TestNode 'Black.Sequence.Actor.SequenceActionChangeParty' ($isolated+'<isUseRayCheck_ type="bool">False</isUseRayCheck_><UpperExtentOffset type="float">2</UpperExtentOffset><LowerExtentOffset type="float">3</LowerExtentOffset><isSpecifyParty_ type="bool">True</isSpecifyParty_>'+$places+'<isSpecifyGuestParty_ type="bool">False</isSpecifyGuestParty_><partySaveBankNumber5_ value="0" type="enum">SAVE_PLAYER_NOCTIS</partySaveBankNumber5_><isNeedSetUserControlActor_ type="bool">False</isNeedSetUserControlActor_><drawMenu_ type="bool">False</drawMenu_><toReleasePartyOverride_ type="bool">'+[bool]$release+'</toReleasePartyOverride_><joinToBattle_ type="bool">False</joinToBattle_><noRefreshParty_ type="bool">False</noRefreshParty_>')
  Connect-Pins $from $pin $change in_
  foreach($d in $soon){Connect-Pins $from $pin $d in_}
  @{mask=$m;cmp=(New-CommandComparison (999940+$m-$release));enter=$setBattle;from=$from;pin=$pin;change=$change}
}})
# Chapter 13 does not take the bodies away. It moves the companions to a spot, forbids them to catch
# up, binds them and attaches them there. 999933 plus a companion's number undoes that with the same
# three actions, in the order the chapter's own script uses when they return, and places him beside
# the player. Only for somebody on the list. On somebody who was never tied it changes nothing.
# 999939 binds Gladiolus and forbids him to catch up, so that a live test can try this anywhere.
function New-Tie($k,[bool]$on){
  $actor=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorObject' ('<kind_ value="'+$kinds[$k]+'</kind_>')
  $warp=New-TestNode 'Black.Sequence.Actor.AI.Buddy.SequenceActionAIBuddyStatusChange' ($isolated+'<targetBuddy_ value="'+@{1='1" type="enum">BUDDY_TYPE_GLADIOLUS';2='2" type="enum">BUDDY_TYPE_PROMPTO';3='3" type="enum">BUDDY_TYPE_IGNIS'}[$k]+'</targetBuddy_><statusType_ value="3" type="enum">PARAMETER_TYPE_CANNOTWARP</statusType_><paramSetType_ value="0" type="enum">PARAM_SET_TYPE_SET</paramSetType_><paramSetFloatType_ value="0" type="enum">PARAM_SET_FLOAT_TYPE_SET</paramSetFloatType_><paramSetOnlySetType_ value="0" type="enum">PARAM_SET_ONLYSET_TYPE_SET</paramSetOnlySetType_><paramSetListType_ value="0" type="enum">PARAM_SET_LIST_TYPE_ADD</paramSetListType_><floatValue_ type="float">0</floatValue_><boolValue_ type="bool">'+$on+'</boolValue_><buddyTypeValue_ value="0" type="enum">BUDDY_TYPE_NOCTIS</buddyTypeValue_><locationTypeValue_ value="0" type="enum">LOCATION_TYPE_WORLDMAP</locationTypeValue_><locationID_ type="Fixid" fixid="16832691">WORLDMAP</locationID_><subLocationID_ type="Fixid" /><formationTypeID_ type="Fixid" fixid="16837208">NORMAL</formationTypeID_><partyStateValue_ value="1" type="enum">PARTY_STATE_OCCUPIED</partyStateValue_><vehicleType_ value="0" type="enum">BUDDY_VEHICLE_STATE_NORMAL</vehicleType_><temperType_ value="4" type="enum">TEMPERATURE_TYPE_NUM</temperType_>')
  $bool={param($names,$value) ($names -split ' ' | ForEach-Object {"<$($_)_ type=`"bool`">$value</$($_)_>"}) -join ''}
  $bind=New-TestNode 'Black.Sequence.Action.Actor.SequenceActionActorBind' ($isolated+'<filterLevel_ value="0" type="enum">ABFT_DEFAULT</filterLevel_>'+(& $bool 'isScopeEnd' 'False')+(& $bool 'isCollision isBGCollisionDisable isInashaDisable isResetMove' 'True')+(& $bool 'isWeaponOff isTeleport' 'False')+(& $bool 'isActiveMask isActiveCommandMask isIkMask isResetAI isResetBody isResetAnim' 'True')+(& $bool 'noAnimBlend' 'False')+(& $bool 'resetMotionPlaybackRateScaler isResetBonamik' 'True')+'<bonamikPreRollStep_ type="int">0</bonamikPreRollStep_>'+(& $bool 'useMvBonamikPreRoll' 'False')+(& $bool 'isTrajectoryAlignDisable' 'True')+(& $bool 'isAnimRootFullControl' 'False')+(& $bool 'isResetMasts' 'True')+(& $bool 'isPresence setCanUserCommand isSoundFootDisable' 'False')+'<bgEnabledInterpolationTime_ type="float">0</bgEnabledInterpolationTime_><bgEnabledSearchGroundLength_ type="float">0.1</bgEnabledSearchGroundLength_>')
  Connect-Pins $actor actor_ $warp actorPin_
  Connect-Pins $actor actor_ $bind actor_
  Connect-Pins $warp outPin_ $bind $(if($on){'bind_'}else{'unBind_'})
  @{actor=$actor;warp=$warp;bind=$bind}
}
function New-MemberCheck($k){
  $slot=(0,1,3,2)[$k]
  New-TestNode 'Black.Sequence.Action.Level.Party.SequenceActionCheckParty' ($isolated+((0..8 | ForEach-Object {if($_ -eq $slot){'<member'+$_+'CheckType_ value="0" type="enum">CHECK_TYPE_EXIST</member'+$_+'CheckType_>'}else{'<member'+$_+'CheckType_ value="2" type="enum">CHECK_TYPE_ANY</member'+$_+'CheckType_>'}}) -join ''))
}
$kinds=@{1='4" type="enum">ACTOR_GLADIOLUS';2='6" type="enum">ACTOR_PROMPTO';3='5" type="enum">ACTOR_IGNIS'}
$frees=@(foreach($k in 1,2,3){
  $untie=New-Guard $k
  $check=New-MemberCheck $k
  $tie=New-Tie $k $false
  $detach=New-TestNode 'Black.Sequence.Actor.SequenceActionActorAttach' ($isolated+'<joint_ type="Fixid" /><elementId_ type="Fixid" /><interpolateTime_ type="float">0</interpolateTime_><localRotationFlag_ type="bool">False</localRotationFlag_><offsetRotationFixFlag_ type="bool">False</offsetRotationFixFlag_><releaseOnDetach_ type="bool">False</releaseOnDetach_><useParentScale_ type="bool">False</useParentScale_><updateWhilePause_ type="bool">True</updateWhilePause_><linkageBodyMessage_ type="bool">False</linkageBodyMessage_><isCalcYOffset_ type="bool">False</isCalcYOffset_><yOffsetOriginId_ type="Fixid" /><offsetPosition_ type="float4">0,0,0,0</offsetPosition_><offsetRotation_ type="float4">0,0,0,0</offsetRotation_><isSkipPhysicsReset_ type="bool">False</isSkipPhysicsReset_><customAttach_ value="0" type="enum">AttachCustom_NONE</customAttach_><isHide_ type="bool">False</isHide_><isUseProxyWhileAttaching_ type="bool">False</isUseProxyWhileAttaching_>')
  Connect-Pins $untie.go false_ $check inPin_
  Connect-Pins $check conditionTruePin_ $tie.warp inPin_
  Connect-Pins $tie.bind out_ $detach in_
  Connect-Pins $tie.actor actor_ $detach self_
  Connect-Pins $detach out_ $beside[$k-1].isNew open_
  foreach($d in $soon){Connect-Pins $detach out_ $d in_}
  @{cmp=(New-CommandComparison (999933+$k));enter=$untie.enter;check=$check;tie=$tie;detach=$detach}
})
# 999937 and 999938 ask chapter 13's own script to tie everybody, or only Prompto, again. Elsewhere
# nothing listens to these events.
$parks=@(foreach($park in @(999937,'17078240">SQ_G_UELT_BINDPALS'),@(999938,'17078239">SQ_G_UELT_BINDPROMPTO')){
  $ask=New-TestNode 'Black.Sequence.Event.Trigger.SequenceRemoteEventRequest' ('<eventId_ type="Fixid" fixid="'+$park[1]+'</eventId_><printLog_ type="bool">False</printLog_><notifyRange_ value="0" type="enum">LOCAL_MACHINE_REMOTE_EVENT</notifyRange_>')
  @{cmp=(New-CommandComparison $park[0]);enter=$ask}
})
$tieStart=New-Guard 1
$tieOn=New-Tie 1 $true
Connect-Pins $tieStart.go false_ $tieOn.warp inPin_
$parks+=@{cmp=(New-CommandComparison 999939);enter=$tieStart.enter}
# 999956 plus a companion's number takes the body away, as the story does after it has taken
# someone out of the party. Only for somebody who is no longer on the list.
$gone=@(foreach($k in 1,2,3){
  $leave=New-Guard $k
  $check=New-MemberCheck $k
  $body=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorObject' ('<kind_ value="'+$kinds[$k]+'</kind_>')
  $delete=New-TestNode 'Black.Sequence.Action.Actor.SequenceActionActorDelete' ($isolated+'<fadeTime_ type="float">0</fadeTime_><interpMode_ value="2" type="enum">IM_SPLINE</interpMode_>')
  Connect-Pins $leave.go false_ $check inPin_
  Connect-Pins $check conditionFalsePin_ $delete in_
  Connect-Pins $body actor_ $delete actor_
  @{k=$k;cmp=(New-CommandComparison (999956+$k));enter=$leave.enter;check=$check;delete=$delete;body=$body}
})

# One lane per possible companion. Only one lane loops at a time. Telemetry keeps
# running while the player changes character.
$entries=@(foreach($k in 0..3){
  ,@(foreach($phase in 0,1){
    $alive=New-Branch $playerExists resultPin_
    $seed=New-VectorWrite (New-ConstVector $features 0 (16*($k+1))) out_ $sum
    $retry=New-Delay 1
    Connect-Pins $alive true_ $seed in_
    Connect-Pins $alive false_ $retry in_
    Connect-Pins $retry out_ $alive in_
    Connect-Pins $seed out_ $reports[$phase].enter in_
    @{alive=$alive;seed=$seed}
  })
})
function New-Lane($k){
$puppet=$members[$k]
# In a battle the game calls the whole party to the player, from any distance. With the three flags off the
# wait goes on through it, as in the game's own Titan battle (qt_ch02_0040). The DLL lets the companion go
# by sending nothing. The loop then stops the wait, so its own limit is only a last resort.
$aiWait=New-TestNode 'Black.Sequence.Action.Actor.AI.AIMode.SequenceActionExecAIModeWait' '<Isolated_ type="bool">False</Isolated_><bEndByDamage_ type="bool">False</bEndByDamage_><bEndByEncountGauge_ type="bool">False</bEndByEncountGauge_><bCancelByBattle_ type="bool">False</bCancelByBattle_><bReturnNormalModeWhenFinish_ type="bool">True</bReturnNormalModeWhenFinish_><bForceExec_ type="bool">True</bForceExec_><bWaitAction_ type="bool">False</bWaitAction_><bEnableNormalPosture_ type="bool">False</bEnableNormalPosture_><targetType_ value="1" type="enum">TURN_SELF_FRONT</targetType_><timeout_ type="float">600</timeout_><enableDistance_ type="float">0</enableDistance_><disableDistance_ type="float">0</disableDistance_><bOnceTurn_ type="bool">False</bOnceTurn_><bTurnOnly_ type="bool">False</bTurnOnly_><bKeepTargetAngle_ type="bool">False</bKeepTargetAngle_>'
$position=New-ActorVector 'value="0" type="enum">POSITION' $party $puppet
$companionRotation=New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $party $puppet
$target=New-SumVector $position vector_ $delta out_
$airTarget=New-SumVector $position vector_ $airDelta outputPin_
$goal=New-VectorSlot
$airGoal=New-VectorSlot
$faceGoal=New-VectorSlot
$placeGoal=New-VectorSlot
$stance=New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $party $puppet
$engage=New-ControlGate $false
$release=New-ControlGate $true
$reject=New-ControlGate $false
Connect-Pins $reject out_ $release activateAndClose_
Connect-Pins $engage out_ $aiWait in_
Connect-Pins $party $puppet $aiWait actor_
Connect-Pins $engage out_ $release open_
Connect-Pins $release out_ $aiWait stop_
Connect-Pins $release out_ $engage open_
function New-Phase($phase) {
  $entry=$entries[$k][$phase]
  $p=New-TaggedWrite $position $pos (6317421+$phase)
  $r=New-TaggedWrite $rotation $rot (8439513+$phase)
  $f=New-TaggedWrite $companionRotation $facing (6917421+$phase)
  $ack=New-TaggedWrite $inbox $echo (7423721+$phase) get_
  $reset=New-VectorWrite (New-ConstVector 0 -4567123 0 (7543381+$phase)) out_ $inbox
  $delay=New-Delay '0.1'
  $publish=New-TaggedWrite $local $own (6517421+$phase)
  $battle=New-TestNode 'Black.Sequence.Actor.SequenceActionGetBattleMode' ($isolated+'<updateStatusFlag_ type="bool">True</updateStatusFlag_><changeActivate_ type="bool">True</changeActivate_>')
  $inBattle=New-Branch $battle bool_
  $combatPose=New-TaggedWrite $local $own (6527421+$phase)
  Connect-Pins $entry.alive false_ $reject in_
  Connect-Pins $entry.seed out_ $p in_
  Connect-Pins $p out_ $battle in_
  Connect-Pins $battle out_ $inBattle in_
  Connect-Pins $inBattle true_ $combatPose in_
  Connect-Pins $inBattle false_ $publish in_
  Connect-Pins $combatPose out_ $r in_
  Connect-Pins $publish out_ $r in_
  Connect-Pins $r out_ $f in_
  Connect-Pins $f out_ $ack in_
  Connect-Pins $ack out_ $reset in_
  # A missing companion only releases it. The loop itself never ends here.
  Connect-Pins $delay out_ $entries[$k][1-$phase].alive in_
  $low=New-Branch $controlLow out_
  $high=New-Branch $controlHigh out_
  $active=New-Branch $cmp out_
  $go=New-Branch $goCmp out_
  Connect-Pins $reset out_ $go in_
  Connect-Pins $go true_ $goBattle in_
  Connect-Pins $go true_ $reject in_
  Connect-Pins $go true_ $delay in_
  Connect-Pins $go false_ $low in_
  Connect-Pins $low true_ $high in_
  foreach($plain in @($low,'false_'),@($high,'false_')){
    Connect-Pins $plain[0] $plain[1] $delay in_
    Connect-Pins $plain[0] $plain[1] $active in_
  }
  # Character commands release the companion first.
  Connect-Pins $high true_ $reject in_
  $from=$high;$pin='true_';$hops=@{}
  foreach($j in 0..3){
    if($j -eq $k){continue}
    $isLane=New-Branch $laneCmp[$j] out_
    Connect-Pins $from $pin $isLane in_
    $hop=New-Delay '0.1'
    Connect-Pins $isLane true_ $hop in_
    Connect-Pins $hop out_ $entries[$j][1-$phase].alive in_
    $hops[$j]=$isLane
    $from=$isLane;$pin='false_'
  }
  Connect-Pins $from false_ $delay in_
  foreach($j in 0..3){
    foreach($way in @($askCmp[$j],$takes[$j].ask),@($forceCmp[$j],$takes[$j].force),@($eventCmp[$j],$takes[$j].begin),@($fullCmp[$j],$takes[$j].full),@($groupCmp[$j],$takes[$j].regroup)){
      $isTake=New-Branch $way[0] out_
      Connect-Pins $from $pin $isTake in_
      Connect-Pins $isTake true_ $way[1].enter in_
      $from=$isTake;$pin='false_'
    }
  }
  foreach($save in @($guardCmp,$block,'forbid_'),@($allowCmp,$allow,'permit_'),@($shownCmp,$shown,'in_'),@($saveCmp,$keepNow,'in_'),@($freeCmp,$freeing,'in_')){
    $isSave=New-Branch $save[0] out_
    Connect-Pins $from $pin $isSave in_
    Connect-Pins $isSave true_ $save[1] $save[2]
    $from=$isSave
  }
  foreach($party_ in $sets+$gone+$frees+$parks){
    $isSet=New-Branch $party_.cmp out_
    Connect-Pins $from $pin $isSet in_
    Connect-Pins $isSet true_ $party_.enter in_
    $from=$isSet
  }
  Connect-Pins $active false_ $reject in_
  $guard=New-Guard $k $reject -always
  Connect-Pins $active true_ $guard.enter in_
  $safe=$guard.go
  $capture=New-VectorWrite $target outputPin_ $goal
  Connect-Pins $safe false_ $engage activateAndClose_
  $hold=New-Branch $idleCmp out_
  Connect-Pins $safe false_ $hold in_
  $face=New-Branch $faceCmp out_
  $air=New-Branch $airCmp out_
  Connect-Pins $hold false_ $face in_
  Connect-Pins $face false_ $air in_
  $place=New-Branch $placeCmp out_
  Connect-Pins $air false_ $place in_
  Connect-Pins $place false_ $capture in_
  $spot=New-VectorWrite $placeTarget outputPin_ $placeGoal
  $put=New-TestNode $stock.type $placeProps
  Connect-Pins $place true_ $spot in_
  Connect-Pins $spot out_ $put in_
  Connect-Pins $party $puppet $put actor_
  Connect-Pins $placeGoal get_ $put position_
  Connect-Pins $stance vector_ $put rotation_
  $aim=New-VectorWrite $target outputPin_ $faceGoal
  $lift=New-VectorWrite $airTarget outputPin_ $airGoal
  Connect-Pins $face true_ $aim in_
  Connect-Pins $air true_ $lift in_
  $duration='0.098'
  $mode='True'
    $turn=New-TestNode 'Black.Sequence.Actor.SequenceActionActorRotationTarget' ('<Isolated_ type="bool">False</Isolated_><spendUpdate_ type="bool">True</spendUpdate_><onlyYAxis_ type="bool">True</onlyYAxis_><ownerUpdate_ type="bool">True</ownerUpdate_><timeOut_ type="float">'+$duration+'</timeOut_><maxRotateAngle_ type="float">360</maxRotateAngle_><targetAngle_ type="float">0</targetAngle_>')
    $motion=New-TestNode 'Black.Sequence.Actor.SequenceActionActorMove' ('<Isolated_ type="bool">False</Isolated_><move_target_ value="0" type="enum">ACTOR_MOVE_CONTROL_POSITION</move_target_><acceleration_time_ type="float">0</acceleration_time_><uniform_time_ type="float">'+$duration+'</uniform_time_><deceleration_time_ type="float">0</deceleration_time_><move_only_flag_ type="bool">False</move_only_flag_><move_3d_flag_ type="bool">False</move_3d_flag_><velocity_clear_flag_ type="bool">False</velocity_clear_flag_><overwrite_flag_ type="bool">True</overwrite_flag_><overwrite_motion_ type="bool">'+$mode+'</overwrite_motion_><target_min_distance_ type="float">0.01</target_min_distance_><valueX_ type="float">0</valueX_><valueY_ type="float">0</valueY_><valueZ_ type="float">0</valueZ_><valueW_ type="float">0</valueW_>')
  Connect-Pins $party $puppet $turn inValueOwner_
  Connect-Pins $goal get_ $turn inValueTarget_
  Connect-Pins $capture out_ $turn in_
  Connect-Pins $party $puppet $motion inValue_
  Connect-Pins $goal get_ $motion vector_
  Connect-Pins $capture out_ $motion in_
  Connect-Pins $release out_ $motion stop_
    $airMove=New-TestNode 'Black.Sequence.Actor.SequenceActionActorMove' ('<Isolated_ type="bool">False</Isolated_><move_target_ value="0" type="enum">ACTOR_MOVE_CONTROL_POSITION</move_target_><acceleration_time_ type="float">0</acceleration_time_><uniform_time_ type="float">'+$duration+'</uniform_time_><deceleration_time_ type="float">0</deceleration_time_><move_only_flag_ type="bool">False</move_only_flag_><move_3d_flag_ type="bool">True</move_3d_flag_><velocity_clear_flag_ type="bool">False</velocity_clear_flag_><overwrite_flag_ type="bool">True</overwrite_flag_><overwrite_motion_ type="bool">'+$mode+'</overwrite_motion_><target_min_distance_ type="float">0.01</target_min_distance_><valueX_ type="float">0</valueX_><valueY_ type="float">0</valueY_><valueZ_ type="float">0</valueZ_><valueW_ type="float">0</valueW_>')
    $faceTurn=New-TestNode 'Black.Sequence.Actor.SequenceActionActorRotationTarget' ('<Isolated_ type="bool">False</Isolated_><spendUpdate_ type="bool">True</spendUpdate_><onlyYAxis_ type="bool">True</onlyYAxis_><ownerUpdate_ type="bool">True</ownerUpdate_><timeOut_ type="float">'+$duration+'</timeOut_><maxRotateAngle_ type="float">360</maxRotateAngle_><targetAngle_ type="float">0</targetAngle_>')
  Connect-Pins $party $puppet $faceTurn inValueOwner_
  Connect-Pins $faceGoal get_ $faceTurn inValueTarget_
  Connect-Pins $aim out_ $faceTurn in_
  Connect-Pins $party $puppet $airMove inValue_
  Connect-Pins $airGoal get_ $airMove vector_
  Connect-Pins $lift out_ $airMove in_
  Connect-Pins $release out_ $airMove stop_
  return @{face=$face;place=$place;spot=$spot;put=$put;air=$air;aim=$aim;lift=$lift;airMove=$airMove;faceTurn=$faceTurn;hold=$hold;capture=$capture;turn=$turn;begin=$p;delay=$delay;reset=$reset;ack=$ack;move=$motion;low=$low;high=$high;go=$go;hops=$hops;active=$active}
}
$s1=New-Phase 0
$s2=New-Phase 1
return @{a=$s1;b=$s2;puppet=$puppet;position=$position;goal=$goal;reject=$reject;ai=$aiWait;engage=$engage}
}
# Combat.ps1 shares this scope. It once reused the name $facing, so the lanes wrote the
# companion's rotation to the wrong node and the DLL waited for it forever.
$kept=@{};foreach($v in Get-Variable -Scope Script){if($v.Value -is [Xml.XmlNode] -or $v.Value -is [array] -or $v.Value -is [hashtable]){$kept[$v.Name]=$v.Value}}
. "$PSScriptRoot/Combat.ps1"
. "$PSScriptRoot/World.ps1"
. "$PSScriptRoot/Clock.ps1"
foreach($name in 'partyList','listings','beside','soon','sets','gone','frees','parks','own','pos','rot','facing','inbox','echo','status','sum','reports','entries','takes','members','party','pc','inParty','isPlayer','local','rotation','split','delta','goal','stock','placeProps','isolated','start','once','wait','askCmp','forceCmp','fullCmp','groupCmp','eventCmp','laneCmp','cmp','idleCmp','faceCmp','airCmp','placeCmp','airDelta','placeTarget','zero','objects','owner'){
  if($kept.ContainsKey($name) -and ![object]::ReferenceEquals($kept[$name],(Get-Variable $name -ValueOnly))){throw "Combat.ps1, World.ps1 or Clock.ps1 replaced `$$name"}
}
$lanes=@(foreach($k in 0..3){New-Lane $k})
$kept=@{};foreach($v in Get-Variable -Scope Script){if($v.Value -is [Xml.XmlNode] -or $v.Value -is [array] -or $v.Value -is [hashtable]){$kept[$v.Name]=$v.Value}}
. "$PSScriptRoot/Members.ps1"
foreach($name in $kept.Keys){
  if($name -notin 'kept','v','k','c','lane','phase' -and ![object]::ReferenceEquals($kept[$name],(Get-Variable $name -ValueOnly))){throw "Members.ps1 replaced `$$name"}
}
if(!($features -band $memberFeature)){throw 'The DLL would not be told about the members'}
# Start with Gladio as the companion, as before.
Connect-Pins $wait out_ $entries[1][0].alive in_
# Preserve pointer text as well as the reference attributes when serializing.
$source=(Get-Content $WriterPath -Raw).Replace('namespace Flagrum.Core.Entities.Xml2;', 'namespace LocalGraph;').Replace('el.AttributeList[index].Value == "Fixid"', 'el.AttributeList[index].Value == "Fixid" || el.AttributeList[index].Value == "pointer"')
if(!('LocalGraph.XmlBinary2Writer' -as [type])){Add-Type -TypeDefinition $source}
$writer=[LocalGraph.XmlBinary2Writer]::new([Text.Encoding]::UTF8.GetBytes($x.OuterXml))
$bin=$writer.Write()
$a.UpdateFile($uri,$bin)
$a.WriteToFile($dst,[Flagrum.Abstractions.LuminousGame]::FFXV)
}finally{$a.Dispose()}
$b=[Flagrum.Core.Archive.EbonyArchive]::new($dst)
$c=[Flagrum.Core.Archive.EbonyArchive]::new($src)
try{
$check=Read-Graph $b
if($b.Files.Count -ne $c.Files.Count){throw 'File count mismatch'}
foreach($file in $c.Files.Values){
  if($file.Uri -eq $uri){continue}
  if(![Linq.Enumerable]::SequenceEqual[byte]($file.GetReadableData(),$b[$file.Uri].GetReadableData())){throw $file.Uri}
}
if(![Linq.Enumerable]::SequenceEqual[byte]($bin,$b[$uri].GetReadableData())){throw 'Script mismatch'}

$expected=$x.package.objects.ChildNodes
$actual=$check.package.objects.ChildNodes
if($actual.Count -ne $expected.Count){throw 'Node count changed'}
for($i=0;$i -lt $actual.Count;$i++){
  if($expected[$i].OuterXml -cne $actual[$i].OuterXml){throw "Graph mismatch at $i"}
}
if($actual | Group-Object path | Where-Object Count -gt 1){throw 'Duplicate graph path'}
$edges=0
for($i=1155;$i -lt $actual.Count;$i++){
  $n=$actual[$i]
  foreach($link in $n.SelectNodes('.//connections_/reference')){
    $holder=$link.ParentNode.ParentNode
    $p=$holder.LocalName
    if($holder.ParentNode.LocalName -ne 'object'){$p="$($holder.ParentNode.LocalName).$p"}
    $peer=$actual[[int]$link.objectIndex]
    $back=$peer.SelectNodes("$($link.relativePath.Replace('.','/'))/connections_/reference[@objectIndex='$i' and @relativePath='$p']")
    if($peer.path -ne $link.object -or $back.Count -ne 1){throw "Invalid link $i $p"}
    $edges++
  }
}
function Assert-Links($node,$pin,$targets){
  $refs=$actual[[int]$node.objectIndex].SelectNodes("$pin/connections_/reference")
  if($refs.Count -ne $targets.Count){throw "Wrong pin count $pin on $($node.objectIndex)"}
  foreach($t in $targets){
    if($refs.object -notcontains $t.path){throw "Missing $pin on $($node.objectIndex)"}
  }
}

Assert-Links $start out_ @($once)
Assert-Links $wait out_ @($map,$entries[1][0].alive,$fightA.begin,$wFlip,$clockA.begin)
Assert-Links $wFlip in_ @($wait,$wWait)
foreach($one2 in $wSlots){Assert-Links $one2.can in_ @($one2.end)}
Assert-Links $goOnce out_ @($goAnew)
Assert-Links $goOnce open_ @($goFail)
Assert-Links $goBlock forbid_ @($goWays.keep)
Assert-Links $goLoad in_ @($goWays[1].pause)
Assert-Links $goLoad valueRestartPosition_ @($goSpot)
Assert-Links $goFloat in_ @($goWays[0].pause)
Assert-Links $goThere in_ @($goFloat)
Assert-Links $goLand in_ @($goThere)
Assert-Links $goDown in_ @($goHold)
Assert-Links $goEnd activateAndClose_ @($goFail,$shown)
Assert-Links $goWeigh in_ @($goEnd)
foreach($node in $goFloat,$goWeigh){Assert-Links $node actor_ @($pc)}
Assert-Links $goShow activateAndClose_ @($goFail,$shown)
Assert-Links $light in_ @($goShow,$shown)
Assert-Links $keepNow actor_ @($pc)
Assert-Links $endScene disablePin_ @($freeing)
if($endScene.SelectSingleNode('enablePin_')){throw 'The mod may never start an event mode'}
if($actual[[int]$keepNow.objectIndex].SelectNodes('in_/connections_/reference').Count -ne 8){throw 'Only the eight lanes may save'}
if($actual[[int]$allow.objectIndex].SelectNodes('permit_/connections_/reference').Count -ne 8){throw 'Only the eight lanes may allow saving again'}
foreach($move in @($goThere,$goDown)+$goParty){Assert-Links $move position_ @($goSpot)}
foreach($move in $goThere,$goDown){Assert-Links $move actor_ @($pc)}
Assert-Links $goOnce activateAndClose_ @($goStill)
if($sets.Count -ne 16 -or $gone.Count -ne 3){throw 'Wrong parties'}
foreach($set in $sets){
  Assert-Links $set.change in_ @($set.from)
  $node=$actual[[int]$set.change.objectIndex]
  $names=@(1..4 | ForEach-Object {$node.SelectSingleNode("partySaveBankNumber$($_)_").InnerText})
  if($names[0] -ne 'SAVE_PLAYER_NOCTIS' -or @($names -ne 'SAVE_PLAYER_NONE').Count -ne [Convert]::ToString($set.mask,2).Replace('0','').Length){throw 'Wrong party'}
}
foreach($k in 0..3){Assert-Links $partyList "member$((0,1,3,2)[$k])ExistPin_" @($listings[$k])}
foreach($whom in $beside){
  Assert-Links $whom.isNew activateAndClose_ @($whom.may.go)
}
foreach($one in $frees){
  Assert-Links $one.tie.warp inPin_ @($one.check)
  Assert-Links $one.tie.bind unBind_ @($one.tie.warp)
  Assert-Links $one.detach in_ @($one.tie.bind)
  Assert-Links $one.detach self_ @($one.tie.actor)
}
foreach($one in $gone){
  Assert-Links $one.delete in_ @($one.check)
  Assert-Links $one.delete actor_ @($one.body)
}
Assert-Links $goStill in_ @($goFighting)
foreach($k in 0..3){
  $lane=$lanes[$k];$take=$takes[$k]
  Assert-Links $take.request inPin_ @($take.ask.go)
  Assert-Links $take.direct in_ @($take.force.go)
  Assert-Links $take.last in_ @($take.still,$take.lead)
  Assert-Links $take.lead in_ @($take.free)
  Assert-Links $take.play in_ @($take.group)
  $sent=$actual[[int]$take.event.objectIndex]
  $listens=$actual[519]
  if($sent.eventId_.fixid -ne $listens.eventId_.fixid -or $sent.arguments_.Arg0.value_.InnerText -ne "$k"){throw 'Wrong change event'}
  if($take.direct.newPlayer_.connections_.reference.relativePath -ne $members[$k] -or $take.number.value_.InnerText -ne "$k"){throw 'Wrong character'}
  foreach($i in 0,1){
    $phase=$lane.a,$lane.b | Select-Object -Index $i
    $entry=$entries[$k][$i]
    Assert-Links $phase.begin in_ @($entry.seed)
    Assert-Links $phase.delay out_ @($entries[$k][1-$i].alive)
    Assert-Links $phase.low in_ @($phase.go)
    Assert-Links $phase.active in_ @($phase.low,$phase.high)
    if($phase.hops.Count -ne 3 -or $phase.hops.ContainsKey($k)){throw 'Wrong lane hops'}
    Assert-Links $phase.face in_ @($phase.hold)
    Assert-Links $phase.aim in_ @($phase.face)
    Assert-Links $phase.faceTurn in_ @($phase.aim)
    Assert-Links $phase.aim out_ @($phase.faceTurn)
    Assert-Links $phase.air in_ @($phase.face)
    Assert-Links $phase.lift in_ @($phase.air)
    Assert-Links $phase.airMove in_ @($phase.lift)
    if($phase.airMove.move_3d_flag_.InnerText -ne 'True'){throw 'Missing vertical motion'}
    Assert-Links $phase.place in_ @($phase.air)
    Assert-Links $phase.spot in_ @($phase.place)
    Assert-Links $phase.put in_ @($phase.spot)
    if($phase.spot.in_.connections_.reference.relativePath -ne 'true_'){throw 'Place command leaked to motion'}
    if($phase.put.actor_.connections_.reference.relativePath -ne $lane.puppet){throw 'Wrong placed actor'}
    if($phase.put.isUseRayCheck_.InnerText -ne 'True' -or $phase.put.isForceCreateActor_EvenRayCheckNG_.InnerText -ne 'False'){throw 'Missing ground check'}
    Assert-Links $phase.capture in_ @($phase.place)
    Assert-Links $phase.turn in_ @($phase.capture)
    Assert-Links $phase.move in_ @($phase.capture)
    Assert-Links $phase.move vector_ @($lane.goal)
    if($phase.capture.in_.connections_.reference.relativePath -ne 'false_'){throw 'Idle leaked to motion'}
    if($phase.move.inValue_.connections_.reference.relativePath -ne $members[$k]){throw 'Wrong companion'}
  }
}
foreach($phase in $fightA,$fightB){Assert-Links $phase.clear out_ @($phase.end,$fightTests[0])}
Assert-Links $fightA.begin in_ @($wait,$fightB.end)
foreach($phase in $clockA,$clockB){Assert-Links $phase.clear out_ @($phase.end,$clockTests[0])}
Assert-Links $clockA.begin in_ @($wait,$clockB.end)
Assert-Links $clockSpeed start_ @($clockTests[2])
Assert-Links $clockNormal start_ @($clockTests[3])
Assert-Links $createOnce open_ @($keepEnemy,$create,$keepSpawn)
Assert-Links $create in_ @($spawn)
foreach($aim in $fightAims){
  Assert-Links $aim.aim inSet_ @($aim.here)
  if($aim.aim.inTargets_.connections_.reference.relativePath -ne $aim.member){throw 'Wrong target'}
}
Assert-Links $keepTaken in_ @($setHealth,$kill)
foreach($pull in $fightPulls){
  Assert-Links $pull.pull in_ @($pull.played)
  if($pull.pull.in_.connections_.reference.relativePath -ne 'false_'){throw 'A fight could move the player'}
  if($pull.pull.actor_.connections_.reference.relativePath -ne $pull.member){throw "Wrong fighter"}
}
foreach($loop in $memberLoop){foreach($k in 0..3){
  $part=$loop.parts[$k]
  Assert-Links $part.guard.enter in_ @($part.from,$part.past)
  Assert-Links $part.guard.go false_ @($memberSet[$k].engage,$part.wait)
  if($part.acts.Count -ne 5){throw 'Missing member motion'}
  foreach($a in $part.acts){
    Assert-Links $a.act in_ @($a.goal)
    if($a.act.SelectSingleNode("$($a.who)/connections_/reference").relativePath -ne $members[$k]){throw 'Wrong member'}
  }
}}
if($local.inValue_.connections_.reference.relativePath -ne 'actor_'){throw 'Wrong local actor'}
"PASS four companion lanes, character swap, guarded idle, going to a friend, $($actual.Count-1155) nodes, $($edges/2) links, sibling integrity"
}finally{$b.Dispose();$c.Dispose()}
