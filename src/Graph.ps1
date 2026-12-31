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
  $attrs=@{objectIndex="$id";ownerPath='nodes_';checked='True';type=$type;path=$path;name="[$id]";ownerIndex='518';owner=$owner.path}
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
    $pin=$left.SelectSingleNode($lp)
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
function New-ActorCheck($member,$exists=$false) {
  $op=if($exists){'2" type="enum">BOC_OPERATOR_NOT_NULL'}else{'0" type="enum">BOC_OPERATOR_EQUAL_EQUAL'}
  $cmp=New-TestNode 'Black.Sequence.Operator.Compare.SequenceOperatorCompareObject' ('<operatorType_ value="'+$op+'</operatorType_><operatorTypeLast_ value="'+$op+'</operatorTypeLast_>')
  Connect-Pins $party $member $cmp dynamicVarInputPin2_
  if($exists){Set-PinLabel $cmp dynamicVarInputPin2_ A}
  else{
    Connect-Pins $pc actor_ $cmp dynamicVarInputPin1_
    Set-PinLabel $cmp dynamicVarInputPin1_ A
    Set-PinLabel $cmp dynamicVarInputPin2_ B
  }
  New-Branch $cmp resultPin_
}
$reqType='Black.Sequence.Action.Level.System.SequenceActionRequestForcePlayerChange'
function New-SafePath($trigger,$pin,$skip,$required='actorNoctisPin_') {
  $battle=New-TestNode 'Black.Sequence.Actor.SequenceActionGetBattleMode' ($isolated+'<updateStatusFlag_ type="bool">True</updateStatusFlag_><changeActivate_ type="bool">True</changeActivate_>')
  $checkBattle=New-Branch $battle bool_
  $validN=New-ActorCheck actorNoctisPin_ $true
  $validG=New-ActorCheck actorGladiolusPin_ $true
  $isN=New-ActorCheck $required
  $status=New-TestNode $reqType $isolated
  $pending=New-Branch $status isRequestedPin_
  Connect-Pins $trigger $pin $battle in_
  Connect-Pins $battle out_ $checkBattle in_
  Connect-Pins $checkBattle false_ $validN in_
  Connect-Pins $validN true_ $validG in_
  Connect-Pins $validG true_ $isN in_
  Connect-Pins $isN true_ $pending in_
  Connect-Pins $checkBattle true_ $skip in_
  foreach($guard in @($validN,$validG,$isN)){Connect-Pins $guard false_ $skip in_}
  Connect-Pins $pending true_ $skip in_
  return $pending
}
$once=New-ControlGate $false
$wait=New-Delay 5
Connect-Pins $start out_ $once activateAndClose_
Connect-Pins $once out_ $wait in_
Connect-Pins $once out_ (New-Notice 'Lucis Together 1.9.1 - Open the lobby to Host / Join') in_
$first=New-SafePath $wait out_ (New-Notice 'LT skipped - need idle Noctis and Gladio outside battle')


# The host loop accepts a one-shot Join request from the local overlay.
$joinOnce=New-ControlGate $false
$joinSafe=New-SafePath $joinOnce out_ (New-Notice 'Join blocked - return to free roam')
$target=New-TestNode "$framework.Variable.SequenceVariableInt" '<value_ type="int">1</value_>'
$mode=New-TestNode "$framework.Variable.SequenceVariableInt" '<value_ type="int">2</value_>'
$camera=New-TestNode "$framework.Variable.SequenceVariableFixid" '<data_><table_ type="string">param</table_><prefix_ type="string">CONTROL_SEQUENCE_</prefix_><value_ type="Fixid">PLAYER_CHANGE_NORMAL</value_></data_>'
$request=New-TestNode $reqType $isolated
Connect-Pins $target get_ $request characterNoPin_
Connect-Pins $mode get_ $request eventTypeNoPin_
Connect-Pins $camera get_ $request cameraIDPin_
Connect-Pins $joinSafe false_ $request inPin_
# Watchdog starts independently in case the native request never emits finishedPin_.
$watch=New-Delay 7
Connect-Pins $joinSafe false_ $watch in_
Connect-Pins $joinSafe false_ (New-Notice 'LT A - requesting native change') in_
function New-Readback($timer) {
  $valid=New-ActorCheck actorGladiolusPin_ $true
  $matches=New-ActorCheck actorGladiolusPin_
  Connect-Pins $timer out_ $valid in_
  Connect-Pins $valid true_ $matches in_
  Connect-Pins $valid false_ (New-Notice 'LT stopped - Gladio unavailable') in_
  return $matches
}
$aResult=New-Readback $watch
$second=New-SafePath $aResult false_ (New-Notice 'LT A unconfirmed - second change blocked')
$direct=New-TestNode 'Black.Sequence.Action.Level.SequenceActionChangePlayer' ($isolated+'<playerBankNumber_ value="-1" type="enum">SAVE_PLAYER_NONE</playerBankNumber_>')
Connect-Pins $party actorGladiolusPin_ $direct newPlayer_
Connect-Pins $second false_ $direct in_
Connect-Pins $second false_ (New-Notice 'LT B - trying direct player change') in_
$watchB=New-Delay 5
Connect-Pins $second false_ $watchB in_
$bResult=New-Readback $watchB
Connect-Pins $bResult false_ (New-Notice 'LT B - Gladio is not the active player') in_

function New-SumVector($first,$firstPin,$second,$secondPin) {
  $sum=New-TestNode 'Black.Sequence.Operator.SequenceOperatorCalculateVector' '<operatorType_ value="1" type="enum">BV_OPERATOR_ADD</operatorType_><operatorTypeLast_ value="1" type="enum">BV_OPERATOR_ADD</operatorTypeLast_><setPin_><pinName_ type="string">Set</pinName_><isBrowsable_ type="bool">False</isBrowsable_></setPin_>'
  Connect-Pins $first $firstPin $sum dynamicVarInputPin1_
  Connect-Pins $second $secondPin $sum dynamicVarInputPin2_
  Set-PinLabel $sum dynamicVarInputPin1_ A
  Set-PinLabel $sum dynamicVarInputPin2_ B
  return $sum
}

function New-Side([bool]$isClient){
$controlled=if($isClient){'actorGladiolusPin_'}else{'actorNoctisPin_'}
$puppet=if($isClient){'actorNoctisPin_'}else{'actorGladiolusPin_'}
$localTag=if($isClient){6617421}else{6517421}
$aiWait=New-TestNode 'Black.Sequence.Action.Actor.AI.AIMode.SequenceActionExecAIModeWait' '<Isolated_ type="bool">False</Isolated_><bEndByDamage_ type="bool">True</bEndByDamage_><bEndByEncountGauge_ type="bool">True</bEndByEncountGauge_><bCancelByBattle_ type="bool">True</bCancelByBattle_><bReturnNormalModeWhenFinish_ type="bool">True</bReturnNormalModeWhenFinish_><bForceExec_ type="bool">True</bForceExec_><bWaitAction_ type="bool">False</bWaitAction_><bEnableNormalPosture_ type="bool">False</bEnableNormalPosture_><targetType_ value="1" type="enum">TURN_SELF_FRONT</targetType_><timeout_ type="float">42</timeout_><enableDistance_ type="float">0</enableDistance_><disableDistance_ type="float">0</disableDistance_><bOnceTurn_ type="bool">False</bOnceTurn_><bTurnOnly_ type="bool">False</bTurnOnly_><bKeepTargetAngle_ type="bool">False</bKeepTargetAngle_>'
$position=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' '<kind_ value="0" type="enum">POSITION</kind_>'
$rotation=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' '<kind_ value="9" type="enum">ROTATION_DEGREE</kind_>'
$local=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' '<kind_ value="0" type="enum">POSITION</kind_>'
$own=New-VectorSlot
Connect-Pins $party $controlled $local inValue_
Connect-Pins $party $controlled $rotation inValue_
Connect-Pins $party $puppet $position inValue_
# W is private to the telemetry copies. Each tick consumes one external command.
$pos=New-VectorSlot
$rot=New-VectorSlot
function New-TaggedWrite($reader,$slot,$marker,$port="vector_") {
  $split=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
  $join=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
  $tag=New-TestNode "$framework.Variable.SequenceConstFloat" ('<value_ type="float">'+$marker+'</value_>')
  Connect-Pins $reader $port $split v_
  foreach($axis in 'x_','y_','z_'){Connect-Pins $split $axis $join $axis}
  Connect-Pins $tag out_ $join w_
  New-VectorWrite $join out_ $slot
}
$inbox=New-VectorSlot
$echo=New-VectorSlot
$goal=New-VectorSlot
$zero=New-TestNode "$framework.Variable.SequenceConstFloat" '<value_ type="float">0</value_>'
$split=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
Connect-Pins $echo get_ $split v_
$delta=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
foreach($axis in 'x_','z_'){Connect-Pins $split $axis $delta $axis}
foreach($axis in 'y_','w_'){Connect-Pins $zero out_ $delta $axis}
$target=New-SumVector $position vector_ $delta out_
$cmp=New-TestNode "$framework.Variable.SequenceOperatorCompare" '<operator_ value="4" type="enum">GREATER_THAN</operator_>'
Connect-Pins $split y_ $cmp in1_
Connect-Pins $zero out_ $cmp in2_
function New-CommandComparison($id){
  $idNode=New-TestNode "$framework.Variable.SequenceConstFloat" ('<value_ type="float">'+$id+'</value_>')
  $eq=New-TestNode "$framework.Variable.SequenceOperatorCompare" '<operator_ value="0" type="enum">EQUAL_EQUAL</operator_>'
  Connect-Pins $split y_ $eq in1_
  Connect-Pins $idNode out_ $eq in2_
  return $eq
}
# Positive commands below three carry a small relative Y step biased by two.
# 999997 carries a nonzero facing vector. Neither uses the ground move path.
$faceCmp=New-CommandComparison 999997
$three=New-TestNode "$framework.Variable.SequenceConstFloat" '<value_ type="float">3</value_>'
$airCmp=New-TestNode "$framework.Variable.SequenceOperatorCompare" '<operator_ value="4" type="enum">GREATER_THAN</operator_>'
Connect-Pins $three out_ $airCmp in1_
Connect-Pins $split y_ $airCmp in2_
$bias=New-TestNode "$framework.Variable.SequenceConstVector" '<value_ type="float4">0,-2,0,0</value_>'
$airVector=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
foreach($axis in 'x_','y_','z_'){Connect-Pins $split $axis $airVector $axis}
Connect-Pins $zero out_ $airVector w_
$airDelta=New-SumVector $airVector out_ $bias out_
$airTarget=New-SumVector $position vector_ $airDelta outputPin_
$airGoal=New-VectorSlot
$faceGoal=New-VectorSlot
$idleCmp=New-CommandComparison 999998
if(!$isClient){$joinCmp=New-CommandComparison 999999}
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
  $p=New-TaggedWrite $position $pos (6317421+$phase)
  $r=New-TaggedWrite $rotation $rot (8439513+$phase)
  $ack=New-TaggedWrite $inbox $echo (7423721+$phase) get_
  $empty=New-TestNode "$framework.Variable.SequenceConstVector" ('<value_ type="float4">0,-4567123,0,'+(7543381+$phase)+'</value_>')
  $reset=New-VectorWrite $empty out_ $inbox
  $delay=New-Delay '0.1'
  $publish=New-TaggedWrite $local $own ($localTag+$phase)
  $battle=New-TestNode 'Black.Sequence.Actor.SequenceActionGetBattleMode' ($isolated+'<updateStatusFlag_ type="bool">True</updateStatusFlag_><changeActivate_ type="bool">True</changeActivate_>')
  $inBattle=New-Branch $battle bool_
  $combatPose=New-TaggedWrite $local $own ($localTag+10000+$phase)
  Connect-Pins $p out_ $battle in_
  Connect-Pins $battle out_ $inBattle in_
  Connect-Pins $inBattle true_ $combatPose in_
  Connect-Pins $inBattle false_ $publish in_
  Connect-Pins $combatPose out_ $r in_
  Connect-Pins $publish out_ $r in_
  Connect-Pins $r out_ $ack in_
  Connect-Pins $ack out_ $reset in_
    # Reserved IDs never reach the actor. Idle keeps the AI wait alive.
  $route=$reset
  if(!$isClient){
    $joinTest=New-Branch $joinCmp out_
    Connect-Pins $reset out_ $joinTest in_
    Connect-Pins $joinTest true_ $joinOnce activateAndClose_
    Connect-Pins $joinTest false_ $delay in_
  }else{Connect-Pins $reset out_ $delay in_}
  $check=New-ActorCheck $controlled
  $exists=New-ActorCheck $puppet $true
  Connect-Pins $delay out_ $exists in_
  Connect-Pins $exists false_ $reject in_
  Connect-Pins $exists true_ $check in_
  Connect-Pins $check false_ $reject in_
  $active=New-Branch $cmp out_
    if($isClient){Connect-Pins $reset out_ $active in_}
  else{Connect-Pins $joinTest false_ $active in_}
  Connect-Pins $active false_ $reject in_
  $safe=New-SafePath $active true_ $reject $controlled
  $capture=New-VectorWrite $target outputPin_ $goal
  Connect-Pins $safe false_ $engage activateAndClose_
  $hold=New-Branch $idleCmp out_
  Connect-Pins $safe false_ $hold in_
  $face=New-Branch $faceCmp out_
  $air=New-Branch $airCmp out_
  Connect-Pins $hold false_ $face in_
  Connect-Pins $face false_ $air in_
  Connect-Pins $air false_ $capture in_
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
  return @{face=$face;air=$air;aim=$aim;lift=$lift;airMove=$airMove;faceTurn=$faceTurn;hold=$hold;capture=$capture;turn=$turn;begin=$p;end=$check;reset=$reset;ack=$ack;move=$motion}
}
$s1=New-Phase 0
$s2=New-Phase 1
if($isClient){
  foreach($result in @($aResult,$bResult)){Connect-Pins $result true_ $s1.begin in_}
}else{Connect-Pins $first false_ $s1.begin in_}
Connect-Pins $s1.end true_ $s2.begin in_
Connect-Pins $s2.end true_ $s1.begin in_

return @{a=$s1;b=$s2;controlled=$controlled;puppet=$puppet;local=$local;position=$position;rotation=$rotation;goal=$goal}
}
. "$PSScriptRoot/Combat.ps1"
$hostSide=New-Side $false
$clientSide=New-Side $true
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
    $p=$link.ParentNode.ParentNode.LocalName
    $peer=$actual[[int]$link.objectIndex]
    $back=$peer.SelectNodes("$($link.relativePath)/connections_/reference[@objectIndex='$i' and @relativePath='$p']")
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

Assert-Links $hostSide.a.begin in_ @($first,$hostSide.b.end)
Assert-Links $clientSide.a.begin in_ @($aResult,$bResult,$clientSide.b.end)
Assert-Links $request inPin_ @($joinSafe)
Assert-Links $direct in_ @($second)
foreach($side in $hostSide,$clientSide){
  foreach($phase in $side.a,$side.b){
    Assert-Links $phase.face in_ @($phase.hold)
    Assert-Links $phase.aim in_ @($phase.face)
    Assert-Links $phase.faceTurn in_ @($phase.aim)
    Assert-Links $phase.aim out_ @($phase.faceTurn)
    Assert-Links $phase.air in_ @($phase.face)
    Assert-Links $phase.lift in_ @($phase.air)
    Assert-Links $phase.airMove in_ @($phase.lift)
    if($phase.airMove.move_3d_flag_.InnerText -ne 'True'){throw 'Missing vertical motion'}
    Assert-Links $phase.capture in_ @($phase.air)
    Assert-Links $phase.turn in_ @($phase.capture)
    Assert-Links $phase.move in_ @($phase.capture)
    Assert-Links $phase.move vector_ @($side.goal)
    if($phase.capture.in_.connections_.reference.relativePath -ne 'false_'){throw 'Idle leaked to motion'}
    if($phase.move.inValue_.connections_.reference.relativePath -ne $side.puppet){throw 'Wrong remote actor'}
  }
  if($side.local.inValue_.connections_.reference.relativePath -ne $side.controlled){throw 'Wrong local actor'}
}
foreach($phase in $fightA,$fightB){Assert-Links $phase.clear out_ @($phase.end,$fightTests[0])}
Assert-Links $fightA.begin in_ @($wait,$fightB.end)
Assert-Links $createOnce open_ @($keepEnemy,$create)
Assert-Links $keepTaken in_ @($setHealth,$kill)
foreach($pull in $fightPulls){
  Assert-Links $pull.pull in_ @($pull.played)
  if($pull.pull.in_.connections_.reference.relativePath -ne 'false_'){throw 'A fight could move the player'}
  if($pull.pull.inValue_.connections_.reference.relativePath -ne $pull.member){throw "Wrong fighter"}
}
"PASS shared role graph, guarded idle, $($edges/2) links, sibling integrity"
}finally{$b.Dispose();$c.Dispose()}
