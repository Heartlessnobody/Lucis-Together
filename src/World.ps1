# The game's own enemies. Graph.ps1 dot-sources this after Combat.ps1 and it uses the helpers of both.
#
# A third loop. It keeps up to eight enemies in numbered places, 0 to 7. An enemy keeps its place
# until the game takes it away, so the DLL can follow each one. Every 0.1 s it publishes all places
# and takes one order for each. $wTick is 0 or 1 and is added to each tag, as in the other loops.
#
#   7611001+20k  health, highest health, remote damage taken so far (all 0: empty)
#   7621001+20k  position
#   7631001+20k  character number less 16777216, where it faces, and where it came from:
#                1 the game's own, 2 made from a number, 3 copied from another
#   7641001+20k  order: move it to this position
#   7651001+20k  order: X the remote damage taken so far, Y 1 to only apply that, 2 to remove it,
#                3 to let it die without a reward
#   7661001      order for all: X, Y the number, Z a place from 0
#   7671001      position for that order
#   7681001      answers. X: X + 1 if the game's battle has an enemy X, or minus X - 1. Y: its place
#                + 1, or 0. Z: 1 creating, 2 created, 3 failed
#
#   1 look up enemy X, from 0, of the battle around the player, and give it a place if it has none
#   2 create the character with number X at the position, for place Z
#   3 make a copy of the enemy at place X, for place Z
#   4 let the shared fight's orders (Combat.ps1) apply to the enemy at place X, for its battle area
#
# The number is the one STATUS_CHARACTER_ID gives, a CHARACTER_PARAM. It is not a row of the table
# TERITORY_CHARACTER_ID, which the game's own test arena uses: asking that table for it found no file.
$wCount=8
function New-Number($start=0){New-TestNode "$framework.Variable.SequenceVariableFloat" "<value_ type=`"float`">$start</value_>"}
function New-Same($left,$leftPin,$right,$rightPin){
  $op='value="0" type="enum">BOC_OPERATOR_EQUAL_EQUAL'
  $same=New-TestNode 'Black.Sequence.Operator.Compare.SequenceOperatorCompareObject' "<operatorType_ $op</operatorType_><operatorTypeLast_ $op</operatorTypeLast_>"
  Connect-Pins $left $leftPin $same dynamicVarInputPin2_
  Connect-Pins $right $rightPin $same dynamicVarInputPin1_
  Set-PinLabel $same dynamicVarInputPin1_ A
  Set-PinLabel $same dynamicVarInputPin2_ B
  New-Branch $same resultPin_
}
function New-There($who){
  $op='value="2" type="enum">BOC_OPERATOR_NOT_NULL'
  $test=New-TestNode 'Black.Sequence.Operator.Compare.SequenceOperatorCompareObject' "<operatorType_ $op</operatorType_><operatorTypeLast_ $op</operatorTypeLast_>"
  Connect-Pins $who get_ $test dynamicVarInputPin2_
  Set-PinLabel $test dynamicVarInputPin2_ A
  New-Branch $test resultPin_
}
function New-Parts($slot){
  $parts=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
  Connect-Pins $slot get_ $parts v_
  return $parts
}
$wOne=New-Constant 1
$wIdle=New-Constant -4567123
$wTick=New-Number
function New-WorldWrite($slot,$tag,$x3,$y3,$z3){ # each a node and its pin
  $mark=New-TestNode "$framework.Variable.SequenceOperatorAdd" ''
  Connect-Pins (New-Constant $tag) out_ $mark in1_
  Connect-Pins $wTick get_ $mark in2_
  $join=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
  Connect-Pins $x3[0] $x3[1] $join x_
  Connect-Pins $y3[0] $y3[1] $join y_
  Connect-Pins $z3[0] $z3[1] $join z_
  Connect-Pins $mark out_ $join w_
  New-VectorWrite $join out_ $slot
}
$wZero=@($none,'out_')
function New-WorldInbox($tag){
  $in=New-VectorSlot;$do=New-VectorSlot
  $take=New-TaggedWrite $in $do 0 get_
  $clear=New-WorldWrite $in $tag $wZero @($wIdle,'out_') $wZero
  Connect-Pins $take out_ $clear in_
  @{take=$take;clear=$clear;do=$do;parts=(New-Parts $do)}
}
$wSlots=@(foreach($k in 0..($wCount-1)){
  $who=New-TestNode "$framework.Variable.SequenceVariableObject" ''
  $hurt=New-Number;$origin=New-Number
  $there=New-There $who
  $now=New-ReadHealth $hp $who;$most=New-ReadHealth $hpMax $who
  $kindId=New-ReadHealth 'value="13" type="enum">STATUS_CHARACTER_ID' $who
  $at=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' '<kind_ value="0" type="enum">POSITION</kind_>'
  $turn=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' '<kind_ value="9" type="enum">ROTATION_DEGREE</kind_>'
  $xyz=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
  $yaw=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
  Connect-Pins $who get_ $at inValue_;Connect-Pins $who get_ $turn inValue_
  Connect-Pins $at vector_ $xyz v_;Connect-Pins $turn vector_ $yaw v_
  $wA=New-VectorSlot;$wB=New-VectorSlot;$wC=New-VectorSlot
  $spot=New-WorldInbox (7641001+20*$k);$act=New-WorldInbox (7651001+20*$k)
  $filled=@(
    (New-WorldWrite $wA (7611001+20*$k) @($now.number,'o_') @($most.number,'o_') @($hurt,'get_')),
    (New-WorldWrite $wB (7621001+20*$k) @($xyz,'x_') @($xyz,'y_') @($xyz,'z_')),
    (New-WorldWrite $wC (7631001+20*$k) @((New-SmallNumber $kindId.read int_),'o_') @($yaw,'y_') @($origin,'get_')))
  $empty=@(
    (New-WorldWrite $wA (7611001+20*$k) $wZero $wZero $wZero),
    (New-WorldWrite $wB (7621001+20*$k) $wZero $wZero $wZero),
    (New-WorldWrite $wC (7631001+20*$k) $wZero $wZero $wZero))
  Connect-Pins $there true_ $now.read in_
  Connect-Pins $now.read out_ $most.read in_
  Connect-Pins $most.read out_ $kindId.read in_
  Connect-Pins $kindId.read out_ $filled[0] in_
  Connect-Pins $there false_ $empty[0] in_
  foreach($path in @($filled,$null),@($empty,$null)){
    Connect-Pins $path[0][0] out_ $path[0][1] in_
    Connect-Pins $path[0][1] out_ $path[0][2] in_
    Connect-Pins $path[0][2] out_ $spot.take in_
  }
  Connect-Pins $spot.clear out_ $act.take in_
  # Run its orders. An empty place ignores them.
  $can=New-There $who
  Connect-Pins $act.clear out_ $can in_
  $stay=New-FloatTest $spot.parts y_ $wIdle out_ $equal
  Connect-Pins $can true_ $stay in_
  $push=New-TestNode $stock.type $placeProps
  Connect-Pins $who get_ $push actor_
  Connect-Pins $spot.do get_ $push position_
  Connect-Pins $turn vector_ $push rotation_
  Connect-Pins $stay false_ $push in_
  $wGone=New-FloatTest $act.parts y_ (New-Constant 2) out_ $equal
  Connect-Pins $can true_ $wGone in_
  $remove=New-TestNode 'Black.Sequence.Action.Actor.SequenceActionActorDelete' ($isolated+'<fadeTime_ type="float">0</fadeTime_><interpMode_ value="2" type="enum">IM_SPLINE</interpMode_>')
  Connect-Pins $who get_ $remove actor_
  Connect-Pins $wGone true_ $remove in_
  # Remote damage, as command 2 of Combat.ps1.
  $some=New-FloatTest $act.parts y_ $wOne out_ $equal
  $quiet=New-FloatTest $act.parts y_ (New-Constant 3) out_ $equal
  Connect-Pins $wGone false_ $quiet in_
  Connect-Pins $quiet false_ $some in_
  $fall=New-TestNode 'Black.Sequence.Action.Actor.Status.SequenceActionActorSetDeath' ($isolated+'<bGetExp_ type="bool">False</bGetExp_>')
  Connect-Pins $who get_ $fall inActor_
  Connect-Pins $quiet true_ $fall in_
  $more=New-FloatTest $act.parts x_ $hurt get_ $greater
  Connect-Pins $some true_ $more in_
  $fresh=New-ReadHealth $hp $who
  Connect-Pins $more true_ $fresh.read in_
  $left=New-Minus $fresh.number o_ (New-Minus $act.parts x_ $hurt get_) out_
  $lives=New-FloatTest $left out_ $none out_ $greater
  Connect-Pins $fresh.read out_ $lives in_
  $whole=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToInt" ''
  Connect-Pins $left out_ $whole v_
  $set=New-TestNode 'Black.Sequence.Actor.SequenceActionActorSetStatusInt' ($isolated+'<target_ value="0" type="enum">TARGET_OWN</target_><kind_ '+$hp+'</kind_><value_ type="int">1</value_>')
  Connect-Pins $who get_ $set inValue_
  Connect-Pins $whole o_ $set int_
  Connect-Pins $lives true_ $set in_
  $die=New-TestNode 'Black.Sequence.Action.Actor.Status.SequenceActionActorSetDeath' ($isolated+'<bGetExp_ type="bool">True</bGetExp_>')
  Connect-Pins $who get_ $die inActor_
  Connect-Pins $lives false_ $die in_
  $count=New-Assign $act.parts x_ $hurt 2 SVT_FLOAT
  Connect-Pins $set out_ $count in_
  Connect-Pins $die out_ $count in_
  @{who=$who;hurt=$hurt;origin=$origin;there=$there;can=$can;end=$act.clear;push=$push;remove=$remove;die=$die}
})
# The orders for all of them.
$wSpot=New-WorldInbox 7671001
$wOrder=New-WorldInbox 7661001
$wAnswer=New-VectorSlot
$wIndex=New-Number;$wPlace=New-Number;$wBorn=New-Number
$wTell=New-WorldWrite $wAnswer 7681001 @($wIndex,'get_') @($wPlace,'get_') @($wBorn,'get_')
Connect-Pins $wTell out_ $wSpot.take in_
Connect-Pins $wSpot.clear out_ $wOrder.take in_
$wTests=@(foreach($number in 1..4){New-FloatTest $wOrder.parts y_ (New-Constant $number) out_ $equal})
foreach($i in 1..3){Connect-Pins $wTests[$i-1] false_ $wTests[$i] in_}
Connect-Pins $wOrder.clear out_ $wTests[0] in_
# 1
$wList=New-TestNode 'Black.Sequence.Action.Level.SequenceActionGetBattleAreaSpawnList' ($isolated+'<prefixType_ value="0" type="enum">TERITORY_FIXID_PREFIX_TERITORY_LAYOUT</prefixType_><teritoryFixId_ type="Fixid" /><teritoryFixId_sub_ type="Fixid" /><isUseGroupTeritoryFixid_ type="bool">False</isUseGroupTeritoryFixid_><isUpdate_ type="bool">False</isUpdate_><isCheckBattleAreaInPlayer_ type="bool">True</isCheckBattleAreaInPlayer_><bExcludeDead_ type="bool">False</bExcludeDead_>')
$wItem=New-TestNode 'Black.Sequence.Variable.SequenceVariableGetInList' ($isolated+'<getIndex_ type="int">0</getIndex_>')
$wAsked=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToInt" ''
Connect-Pins $wOrder.parts x_ $wAsked v_
Connect-Pins $wList spawnActorListPin_ $wItem list_
Connect-Pins $wAsked o_ $wItem nodeIndex_
Connect-Pins $wTests[0] true_ $wList in_
Connect-Pins $wList createdList_ $wItem in_
$wYes=New-Assign (New-Minus $wOrder.parts x_ $minusOne out_) out_ $wIndex 2 SVT_FLOAT
$wNo=New-Assign (New-Minus $minusOne out_ $wOrder.parts x_) out_ $wIndex 2 SVT_FLOAT
Connect-Pins $wList failedList_ $wNo in_
Connect-Pins $wItem failure_ $wNo in_
$wLost=New-Assign $none out_ $wPlace 2 SVT_FLOAT
Connect-Pins $wNo out_ $wLost in_
Connect-Pins $wItem success_ $wYes in_
$from=$wYes;$pin='out_'
foreach($k in 0..($wCount-1)){
  $known=New-Same $wSlots[$k].who get_ $wItem element_
  Connect-Pins $from $pin $known in_
  Connect-Pins $known true_ (New-Assign (New-Constant ($k+1)) out_ $wPlace 2 SVT_FLOAT) in_
  $from=$known;$pin='false_'
}
foreach($k in 0..($wCount-1)){
  $used=New-There $wSlots[$k].who
  Connect-Pins $from $pin $used in_
  $keep=New-Assign $wItem element_ $wSlots[$k].who 6 SVT_OBJECT
  $zero2=New-Assign $none out_ $wSlots[$k].hurt 2 SVT_FLOAT
  $own1=New-Assign $wOne out_ $wSlots[$k].origin 2 SVT_FLOAT
  $told=New-Assign (New-Constant ($k+1)) out_ $wPlace 2 SVT_FLOAT
  Connect-Pins $used false_ $keep in_
  Connect-Pins $keep out_ $zero2 in_;Connect-Pins $zero2 out_ $own1 in_;Connect-Pins $own1 out_ $told in_
  $from=$used;$pin='true_'
}
Connect-Pins $from $pin (New-Assign $none out_ $wPlace 2 SVT_FLOAT) in_
# 2 and 3. One at a time, the DLL waits for the answer.
$wPick=New-TestNode "$framework.Variable.SequenceVariableObject" ''
$wNew=New-TestNode "$framework.Variable.SequenceVariableObject" ''
$wGoal=New-Number;$wWay=New-Number
$wWhere=New-VectorSlot
function New-Begin($way){
  $first=New-Assign $wOrder.parts z_ $wGoal 2 SVT_FLOAT
  $second=New-Assign (New-Constant $way) out_ $wWay 2 SVT_FLOAT
  $third=New-Assign $wOne out_ $wBorn 2 SVT_FLOAT
  $fourth=New-VectorWrite $wSpot.do get_ $wWhere
  Connect-Pins $first out_ $second in_;Connect-Pins $second out_ $third in_;Connect-Pins $third out_ $fourth in_
  @{in=$first;out=$fourth}
}
$wMake=New-Begin 2
Connect-Pins $wTests[1] true_ $wMake.in in_
# enemies.csv: a character's number less 16777216, and its file. Read from the game's own list of
# characters. The first group whose last number is not below the asked one holds it.
$wFile=New-TestNode "$framework.Variable.SequenceVariableString" ''
$wKnown=@(Import-Csv -LiteralPath (Join-Path $PSScriptRoot 'enemies.csv')|Sort-Object {[int]$_.number})
$wNamed=@();$from=$wMake.out;$pin='out_'
for($at2=0;$at2 -lt $wKnown.Count;$at2+=11){
  $group=@($wKnown[$at2..([Math]::Min($at2+10,$wKnown.Count-1))])
  $cases='';$results=''
  foreach($i in 1..11){
    $one2=if($i -le $group.Count){$group[$i-1]}else{$null}
    $cases+="<condition${i}_ type=`"int`">$(if($one2){$one2.number}else{-1})</condition${i}_>"
    if($one2){$results+="<resultValue${i}_ type=`"string`">$($one2.file)</resultValue${i}_>"}
  }
  $switch2=New-TestNode "$framework.Variable.Conversion.SequenceOperatorSwitchValueIntToString" ($cases+$results)
  Connect-Pins $wAsked o_ $switch2 inputValuePin_
  $name2=New-Assign $switch2 outputValue_ $wFile 4 SVT_STRING
  $beyond=New-FloatTest $wOrder.parts x_ (New-Constant ([int]$group[-1].number)) out_ $greater
  Connect-Pins $from $pin $beyond in_
  Connect-Pins $beyond false_ $name2 in_
  $wNamed+=$name2;$from=$beyond;$pin='true_'
}
$wCrew=New-TestNode $crew.type (($crew.ChildNodes|Where-Object {$_.LocalName -notin 'spawnSet_','charaEntry_'}|ForEach-Object {$_.OuterXml}) -join '').Replace('autoLoadCharaEntry_ type="bool">False','autoLoadCharaEntry_ type="bool">True')
$wSpawn=New-TestNode $spawn.type (($spawn.ChildNodes|Where-Object {$_.LocalName -notin 'in_','spawnSets_','position_','failed_','eachSpawned_','lastSpawned_'}|ForEach-Object {$_.OuterXml}) -join '')
Connect-Pins $wFile get_ $wCrew inCharEntryPath_
Connect-Pins $wCrew spawnSet_ $wSpawn spawnSets_
Connect-Pins $wWhere get_ $wSpawn position_
foreach($name2 in $wNamed){Connect-Pins $name2 out_ $wSpawn in_}
$wFail=New-Assign (New-Constant 3) out_ $wBorn 2 SVT_FLOAT
Connect-Pins $wSpawn failed_ $wFail in_
Connect-Pins $from $pin $wFail in_
$wKeep=New-Assign $wSpawn lastSpawned_ $wNew 6 SVT_OBJECT
Connect-Pins $wSpawn eachSpawned_ $wKeep in_
function New-Pick($test,$next){ # the enemy at place X
  $from=$test;$pin='true_'
  foreach($k in 0..($wCount-1)){
    $is=New-FloatTest $wOrder.parts x_ (New-Constant $k) out_ $equal
    Connect-Pins $from $pin $is in_
    $exists2=New-There $wSlots[$k].who
    Connect-Pins $is true_ $exists2 in_
    $hold=New-Assign $wSlots[$k].who get_ $wPick 6 SVT_OBJECT
    Connect-Pins $exists2 true_ $hold in_
    Connect-Pins $hold out_ $next in_
    $from=$is;$pin='false_'
  }
}
$wCopy=New-Begin 3
New-Pick $wTests[2] $wCopy.in
$wClone=New-TestNode 'Black.Sequence.Actor.SequenceActionActorCloneCreate' ($isolated+'<isGenerateInactive_ type="bool">False</isGenerateInactive_>')
Connect-Pins $wPick get_ $wClone actorIPin_
Connect-Pins $wCopy.out out_ $wClone in_
Connect-Pins $wClone failedOPin_ $wFail in_
$wKeepClone=New-Assign $wClone cloneActorOPin_ $wNew 6 SVT_OBJECT
Connect-Pins $wClone finishedOPin_ $wKeepClone in_
$from=@($wKeep,$wKeepClone);$pin='out_'
foreach($k in 0..($wCount-1)){
  $is=New-FloatTest $wGoal get_ (New-Constant $k) out_ $equal
  foreach($source2 in $from){Connect-Pins $source2 $pin $is in_}
  $keep=New-Assign $wNew get_ $wSlots[$k].who 6 SVT_OBJECT
  $zero2=New-Assign $none out_ $wSlots[$k].hurt 2 SVT_FLOAT
  $own1=New-Assign $wWay get_ $wSlots[$k].origin 2 SVT_FLOAT
  $told=New-Assign (New-Constant 2) out_ $wBorn 2 SVT_FLOAT
  Connect-Pins $is true_ $keep in_
  Connect-Pins $keep out_ $zero2 in_;Connect-Pins $zero2 out_ $own1 in_;Connect-Pins $own1 out_ $told in_
  $from=@($is);$pin='false_'
}
# 4
$wFocus=New-Assign $wPick get_ $enemy 6 SVT_OBJECT
New-Pick $wTests[3] $wFocus
$wFocusTaken=New-Assign $none out_ $taken 2 SVT_FLOAT
Connect-Pins $wFocus out_ $wFocusTaken in_
# The loop.
$wWait=New-Delay '0.1'
$wFlip=New-Assign (New-Minus $wOne out_ $wTick get_) out_ $wTick 2 SVT_FLOAT
Connect-Pins $wait out_ $wFlip in_
Connect-Pins $wWait out_ $wFlip in_
Connect-Pins $wFlip out_ $wSlots[0].there in_
foreach($k in 1..($wCount-1)){Connect-Pins $wSlots[$k-1].end out_ $wSlots[$k].there in_}
Connect-Pins $wSlots[-1].end out_ $wTell in_
Connect-Pins $wOrder.clear out_ $wWait in_
