# One shared fight. Graph.ps1 dot-sources this file, so it uses that file's helpers.
#
# This is its own two-phase loop with its own tagged vectors. It does not touch
# the movement loop. Each update it publishes the enemy, takes one command from
# the DLL and runs it. The DLL and the peers decide everything else.
#
#   7121521  health, highest health, remote damage taken so far (all 0: no enemy)
#   7221637  enemy position. Without an enemy: how the last battle area went, see command 9
#   7321843  command position
#   7331957  command: X value, Y number
#   7441871  the player's health, the whole party's health, and how the enemy was made: 1 the way
#            the game makes its own, 2 the plain way. All 0 without an enemy
#   7551233  who the enemy targets, 1 to 4 as in the party or 0, where it faces, and its last motion.
#            Without an enemy: the answer to command 14: character number, health, and X + 1, or
#            minus X - 1 when there is no such enemy
#
# The game's numbers for motions and characters are above what a float holds exactly, so 16777216
# is taken off here and added again.
#
#   1 create the enemy at the command position      3 remove it
#   2 raise the remote damage taken to X            8 move it to the command position
#   9 start the battle: put a battle area around the enemy, add the enemy to it
#     and fill the encounter gauge
#  10 end the battle: empty the encounter gauge and delete the battle area
#  11 the same, but also clear everything the game remembers about that area
#  12 tell the enemy to target party member X, 1 to 4, or the player when X is 0
#  13 make the enemy play motion X, a motion number as the script reports it
#  14 without an enemy of ours: look up enemy X, from 0, of the game's own battle around the player
#   4 to 7 place Noctis, Gladio, Prompto or Ignis there, unless the player is that one
#
# Command 2 carries a running total, so repeating or losing one does no harm.
$enemyEntry='character/es/es00/entry/es00_000_1sword.ebex'
$enemy=New-TestNode "$framework.Variable.SequenceVariableObject" ''
$taken=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$fightState=New-VectorSlot
$fightPlace=New-VectorSlot
$fightSpot=New-VectorSlot
$fightCommand=New-VectorSlot
$fightParty=New-VectorSlot
$fightAim=New-VectorSlot
$doSpot=New-VectorSlot
$doCommand=New-VectorSlot
function New-Constant($value){New-TestNode "$framework.Variable.SequenceConstFloat" "<value_ type=`"float`">$value</value_>"}
$none=New-Constant 0
function New-Assign($source,$pin,$slot,$value,$name,$into='set_'){
  $assign=New-TestNode "$framework.Action.SequenceActionSetVariableWithProperty" $vectorTemplate.Replace('value="3" type="enum">SVT_VECTOR',"value=`"$value`" type=`"enum`">$name")
  Connect-Pins $source $pin $assign varGet_
  Connect-Pins $assign varSet_ $slot $into
  Set-PinLabel $assign varGet_ Value
  Set-PinLabel $assign varSet_ Value
  return $assign
}
function New-FloatTest($left,$leftPin,$right,$rightPin,$operator){
  $test=New-TestNode "$framework.Variable.SequenceOperatorCompare" "<operator_ $operator</operator_>"
  Connect-Pins $left $leftPin $test in1_
  Connect-Pins $right $rightPin $test in2_
  New-Branch $test out_
}
$greater='value="4" type="enum">GREATER_THAN'
$equal='value="0" type="enum">EQUAL_EQUAL'
# The game's own scripts add every enemy they create to a battle area. Without one, an enemy
# in the open field stands still and battle mode never starts. The game can make an area while
# it runs, under an id meant for that. These are the first area ids in the DYNAMIC_BATTLE_TEST and
# DYNAMIC_BATTLE_ROAD rows (column TERITORY_LAYOUT) of the game's sequence_table. The game does not
# care about the names, which are ours.
$testId=New-TestNode "$framework.Variable.SequenceConstFixid" '<data_><table_ type="string">param</table_><value_ type="Fixid" fixid="17073029">DYNAMIC_BATTLE_TEST_AREA</value_></data_>'
$roadId=New-TestNode "$framework.Variable.SequenceConstFixid" '<data_><table_ type="string">param</table_><value_ type="Fixid" fixid="17072302">DYNAMIC_BATTLE_ROAD_AREA</value_></data_>'
$areaId=New-TestNode "$framework.Variable.SequenceVariableFixid" '<data_><table_ type="string">param</table_><value_ type="Fixid" /></data_>'
function New-AreaNode($kind,$properties){
  $node=New-TestNode "Black.Sequence.Action.Level.SequenceAction$kind" ($isolated+'<teritoryFixId_ type="Fixid" />'+$properties)
  Connect-Pins $areaId get_ $node battleAreaFixidIn_
  return $node
}
function New-AreaDelete{New-AreaNode SetDynamicBattleAreaDelete ''}
function New-EnemyCheck{
  $op='value="2" type="enum">BOC_OPERATOR_NOT_NULL'
  $test=New-TestNode 'Black.Sequence.Operator.Compare.SequenceOperatorCompareObject' "<operatorType_ $op</operatorType_><operatorTypeLast_ $op</operatorTypeLast_>"
  Connect-Pins $enemy get_ $test dynamicVarInputPin2_
  Set-PinLabel $test dynamicVarInputPin2_ A
  New-Branch $test resultPin_
}
function New-ReadHealth($kind,$who=$enemy,$pin='get_'){
  $read=New-TestNode 'Black.Sequence.Actor.SequenceActionActorGetStatusInt' ($isolated+'<target_ value="0" type="enum">TARGET_OWN</target_><kind_ '+$kind+'</kind_>')
  Connect-Pins $who $pin $read inValue_
  $number=New-TestNode "$framework.Variable.Conversion.SequenceConversionIntToFloat" ''
  Connect-Pins $read int_ $number v_
  @{read=$read;number=$number}
}
$hp='value="15" type="enum">STATUS_HP'
$hpMax='value="16" type="enum">STATUS_HP_MAX'
$enemyPosition=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorVector' '<kind_ value="0" type="enum">POSITION</kind_>'
Connect-Pins $enemy get_ $enemyPosition inValue_
$order=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
Connect-Pins $doCommand get_ $order v_

# ---- commands. Each test passes on to the next one when it does not match.
$fightTests=@()
foreach($number in 1..14){
  $test=New-FloatTest $order y_ (New-Constant $number) out_ $equal
  if($fightTests){Connect-Pins $fightTests[-1] false_ $test in_}
  $fightTests+=$test
}
# 1: create. The gate holds back a second request while the first is loading.
$absent=New-EnemyCheck
Connect-Pins $fightTests[0] true_ $absent in_
$createOnce=New-ControlGate $false
Connect-Pins $absent false_ $createOnce activateAndClose_
$createAt=New-VectorSlot
$keepSpot=New-VectorWrite $doSpot get_ $createAt
$clearTaken=New-Assign $none out_ $taken 2 SVT_FLOAT
Connect-Pins $createOnce out_ $clearTaken in_
Connect-Pins $clearTaken out_ $keepSpot in_
Connect-Pins $createOnce out_ (New-AreaDelete) in_
$create=New-TestNode 'Black.Sequence.Actor.SequenceActionActorCreate' ($isolated+'<isUseRayCheck_ type="bool">False</isUseRayCheck_><isForceCreateActor_EvenRayCheckNG_ type="bool">False</isForceCreateActor_EvenRayCheckNG_><upperRayOffset type="float">2</upperRayOffset><lowerRayOffset type="float">3</lowerRayOffset><isSameActorRayCheckNG_ type="bool">True</isSameActorRayCheckNG_><isHoldLODLevel_ type="bool">False</isHoldLODLevel_><deleteActorsAtDestroy_ type="bool">True</deleteActorsAtDestroy_><setInactiveAtSpawn_ type="bool">False</setInactiveAtSpawn_><setFadeAtSpawn_ type="bool">False</setFadeAtSpawn_><failAtNoResource_ type="bool">False</failAtNoResource_><deleteWhenEnterTray_ type="bool">False</deleteWhenEnterTray_><useSystemTime_ type="bool">False</useSystemTime_><actoryType_ value="0" type="enum">NONE</actoryType_><CharaEntry_ type="string">'+$enemyEntry+'</CharaEntry_><defaultAIControllerType_ value="2" type="enum">CONTROLLER_TYPE_SEQUENCE_VS0</defaultAIControllerType_><overwriteInteractionParamId_ type="Fixid" fixid="16817363">NONE</overwriteInteractionParamId_><isOverwriteDefaultControllerType_ type="bool">False</isOverwriteDefaultControllerType_><overrideAIParamId_ type="Fixid" fixid="16822291">NONE</overrideAIParamId_><bAsync_ type="bool">False</bAsync_>')
Connect-Pins $createAt get_ $create position_
$keepEnemy=New-Assign $create createdActor_ $enemy 6 SVT_OBJECT
Connect-Pins $create finished_ $keepEnemy in_
Connect-Pins $keepEnemy out_ $createOnce open_
Connect-Pins $create failed_ $createOnce open_
Connect-Pins $create failed_ (New-Notice 'LT fight - could not create the enemy') in_
# The game's own scripts make their fight enemies with the scene control node below, which gives them
# a team and a battle role. In the real game an enemy from the plain node woke up, walked to the
# player and never attacked. So the plain node is only for when the other one fails.
$crew=New-TestNode 'Black.Sequence.Actor.SceneControl.SequenceActionSCPersonalSetting' ($isolated+'<actorType_ value="0" type="enum">NONE</actorType_><autoLoadCharaEntry_ type="bool">False</autoLoadCharaEntry_><charaEntry_ type="string">'+$enemyEntry+'</charaEntry_><overwriteParameterID_ type="Fixid" fixid="16841192">NONE</overwriteParameterID_><defaultAIControllerType_ value="2" type="enum">CONTROLLER_TYPE_SEQUENCE_VS0</defaultAIControllerType_><overwriteInteractionParamId_ type="Fixid" fixid="16817363">NONE</overwriteInteractionParamId_><teritoryFixId_ type="Fixid" /><isOverwriteDefaultControllerType_ type="bool">False</isOverwriteDefaultControllerType_><overrideAIParamId_ type="Fixid" fixid="16822291">NONE</overrideAIParamId_><maxSpawnNum_ type="int">1</maxSpawnNum_><minSpawnNum_ type="int">1</minSpawnNum_><maxAliveNum_ type="int">0</maxAliveNum_><minAliveNum_ type="int">0</minAliveNum_>')
$spawn=New-TestNode 'Black.Sequence.Action.Actor.SceneControl.SequenceActionSCActorCreate' ($isolated+'<isUseRayCheck_ type="bool">False</isUseRayCheck_><isForceCreateActor_EvenRayCheckNG_ type="bool">False</isForceCreateActor_EvenRayCheckNG_><upperRayOffset type="float">2</upperRayOffset><lowerRayOffset type="float">3</lowerRayOffset><isSameActorRayCheckNG_ type="bool">True</isSameActorRayCheckNG_><isHoldLODLevel_ type="bool">False</isHoldLODLevel_><deleteActorsAtDestroy_ type="bool">True</deleteActorsAtDestroy_><setInactiveAtSpawn_ type="bool">False</setInactiveAtSpawn_><setFadeAtSpawn_ type="bool">False</setFadeAtSpawn_><failAtNoResource_ type="bool">False</failAtNoResource_><deleteWhenEnterTray_ type="bool">False</deleteWhenEnterTray_><useSystemTime_ type="bool">False</useSystemTime_><spawnPointType_ value="0" type="enum">BSSPT_SpecifiedPointOnly</spawnPointType_><spawnRadius_ type="float">4</spawnRadius_><isUseEachBlackPathNodeRadius_ type="bool">False</isUseEachBlackPathNodeRadius_><retryCountWhenRadius_ type="int">5</retryCountWhenRadius_><retryLimitRayCheckNGCount_ type="int">10</retryLimitRayCheckNGCount_><teamName_ type="string">NOTEAM</teamName_><teamType_ type="string">NOTYPE</teamType_><teamNameId_ type="Fixid" fixid="16890896">NO_TEAM</teamNameId_><teamTypeId_ type="Fixid" fixid="16890897">NO_TYPE</teamTypeId_><teamParamID_ type="Fixid" fixid="16844984">INVALID_ID</teamParamID_><tacticsID_ type="Fixid" fixid="16832996">TACTICS_NONE</tacticsID_><roleSetType_ value="0" type="enum">ROLE_SET_TYPE_VS0</roleSetType_><bAutoTeamMerge_ type="bool">False</bAutoTeamMerge_><spawnWeightType1_ value="0" type="enum">BSSWT_NoWeight</spawnWeightType1_><spawnWeightType2_ value="0" type="enum">BSSWT_NoWeight</spawnWeightType2_><spawnWeightType3_ value="0" type="enum">BSSWT_NoWeight</spawnWeightType3_><spawnPointWeightThreshhold_ type="float">10</spawnPointWeightThreshhold_><spawnPointSamePointWeightImpact_ type="float">15</spawnPointSamePointWeightImpact_><afterSpawnWaitTime_ type="float">2</afterSpawnWaitTime_><isDeathActorRecover_ type="bool">False</isDeathActorRecover_><m_SceneNoWhenActivated type="int">0</m_SceneNoWhenActivated><m_bIsScriptActivated type="bool">False</m_bIsScriptActivated><m_SelectRotationType value="0" type="enum">BlkSCSRT_SpecificVector</m_SelectRotationType><autoRandomYawMin_ type="int">-180</autoRandomYawMin_><autoRandomYawMax_ type="int">180</autoRandomYawMax_><TimeBetweenPawnSpawns type="float">0</TimeBetweenPawnSpawns><MinTimeBetweenPawnSpawns type="float">0</MinTimeBetweenPawnSpawns><isIKRayCheck_ type="bool">False</isIKRayCheck_>')
Connect-Pins $crew spawnSet_ $spawn spawnSets_
Connect-Pins $createAt get_ $spawn position_
Connect-Pins $keepSpot out_ $spawn in_
Connect-Pins $spawn failed_ $create in_
$made=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$keepSpawn=New-Assign $spawn lastSpawned_ $enemy 6 SVT_OBJECT
$madeSpawn=New-Assign (New-Constant 1) out_ $made 2 SVT_FLOAT
$madePlain=New-Assign (New-Constant 2) out_ $made 2 SVT_FLOAT
Connect-Pins $spawn eachSpawned_ $keepSpawn in_
Connect-Pins $keepSpawn out_ $createOnce open_
Connect-Pins $keepSpawn out_ $madeSpawn in_
Connect-Pins $keepEnemy out_ $madePlain in_
# 2: remote damage. Health is read again here, so a local hit in between still counts.
$present=New-EnemyCheck
Connect-Pins $fightTests[1] true_ $present in_
$more=New-FloatTest $order x_ $taken get_ $greater
Connect-Pins $present true_ $more in_
$fresh=New-ReadHealth $hp
Connect-Pins $more true_ $fresh.read in_
$change=New-TestNode "$framework.Variable.SequenceOperatorSubtract" ''
Connect-Pins $order x_ $change in1_
Connect-Pins $taken get_ $change in2_
$left=New-TestNode "$framework.Variable.SequenceOperatorSubtract" ''
Connect-Pins $fresh.number o_ $left in1_
Connect-Pins $change out_ $left in2_
$alive=New-FloatTest $left out_ $none out_ $greater
Connect-Pins $fresh.read out_ $alive in_
$whole=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToInt" ''
Connect-Pins $left out_ $whole v_
$setHealth=New-TestNode 'Black.Sequence.Actor.SequenceActionActorSetStatusInt' ($isolated+'<target_ value="0" type="enum">TARGET_OWN</target_><kind_ '+$hp+'</kind_><value_ type="int">1</value_>')
Connect-Pins $enemy get_ $setHealth inValue_
Connect-Pins $whole o_ $setHealth int_
Connect-Pins $alive true_ $setHealth in_
$kill=New-TestNode 'Black.Sequence.Action.Actor.Status.SequenceActionActorSetDeath' ($isolated+'<bGetExp_ type="bool">True</bGetExp_>')
Connect-Pins $enemy get_ $kill inActor_
Connect-Pins $alive false_ $kill in_
$keepTaken=New-Assign $order x_ $taken 2 SVT_FLOAT
Connect-Pins $setHealth out_ $keepTaken in_
Connect-Pins $kill out_ $keepTaken in_
# 3: remove
$removable=New-EnemyCheck
Connect-Pins $fightTests[2] true_ $removable in_
$remove=New-TestNode 'Black.Sequence.Action.Actor.SequenceActionActorDelete' ($isolated+'<fadeTime_ type="float">0.5</fadeTime_><interpMode_ value="2" type="enum">IM_SPLINE</interpMode_>')
Connect-Pins $enemy get_ $remove actor_
Connect-Pins $removable true_ $remove in_
Connect-Pins $removable true_ (New-AreaDelete) in_
# 4 to 7: companions
$fightPulls=@()
foreach($i in 0..3){
  $here=New-Branch $inParty[$i] resultPin_
  $played=New-Branch $isPlayer[$i] resultPin_
  # In battle a companion's own AI overrides ActorMove, even while it is told to wait. So place it at once.
  $pull=New-TestNode 'Black.Sequence.Actor.SequenceActionActorTeleport' ($isolated+'<isTeleportCamera_ type="bool">False</isTeleportCamera_><isUseDegree_ type="bool">True</isUseDegree_>')
  $pullTurn=New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $party $members[$i]
  Connect-Pins $party $members[$i] $pull actor_
  Connect-Pins $doSpot get_ $pull position_
  Connect-Pins $pullTurn vector_ $pull rotation_
  Connect-Pins $fightTests[3+$i] true_ $here in_
  Connect-Pins $here true_ $played in_
  Connect-Pins $played false_ $pull in_
  $fightPulls+=@{played=$played;pull=$pull;member=$members[$i]}
}
# 8: enemy
$movable=New-EnemyCheck
Connect-Pins $fightTests[7] true_ $movable in_
# Its own AI would override a walk, so it goes there at once. The DLL asks for small steps.
$push=New-TestNode 'Black.Sequence.Action.Actor.SequenceActionActorSetTransform' ($isolated+'<entityGroupFlag_ type="bool">False</entityGroupFlag_><isTeleportCamera_ type="bool">False</isTeleportCamera_><affectRotTypeForTargetActorPin_ value="0" type="enum">ROT_NONE</affectRotTypeForTargetActorPin_><isUseRayCheck_ type="bool">False</isUseRayCheck_><isForceCreateActor_EvenRayCheckNG_ type="bool">True</isForceCreateActor_EvenRayCheckNG_><upperRayOffset type="float">2</upperRayOffset><lowerRayOffset type="float">3</lowerRayOffset><bRayCastShiftBlockCollision_ type="bool">False</bRayCastShiftBlockCollision_><waitCollisionAfterSetTrans_ type="bool">False</waitCollisionAfterSetTrans_><isAffectRotYTargetActorPin_ type="bool">False</isAffectRotYTargetActorPin_><isWorldRotationOffset_ type="bool">False</isWorldRotationOffset_><isMoveToTargetActorScene_ type="bool">False</isMoveToTargetActorScene_><rotatePositionOffsetWithTargetActorRotation type="bool">False</rotatePositionOffsetWithTargetActorRotation>')
$enemyTurn=New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $enemy get_
Connect-Pins $enemy get_ $push actor_
Connect-Pins $doSpot get_ $push position_
Connect-Pins $enemyTurn vector_ $push rotation_
Connect-Pins $movable true_ $push in_
# 9: start the battle. Making the area again fails when it is already there, so both ways lead on.
$fightable=New-EnemyCheck
Connect-Pins $fightTests[8] true_ $fightable in_
# The rest copies the game's own use_dynamic_battle_fixid script: the area is centred on an actor and
# only reaches upward, so that actor goes 50 units down while a 100 unit high area is made, then
# back up. The enemy joins as a list with one actor.
$area=New-AreaNode SetDynamicBattleArea '<overwriteTeritoryHeight_ type="float">100</overwriteTeritoryHeight_><battleAreaConditionFixId_ type="Fixid" fixid="16874710">BA_DEFAULT</battleAreaConditionFixId_><battleAreaRadius_ type="float">40</battleAreaRadius_>'
Connect-Pins $enemy get_ $area dynamicBattleAreaObject_
function New-Shift($height){
  $shift=New-TestNode 'Black.Sequence.Action.Actor.SequenceActionActorSetTransform' ($isolated+'<entityGroupFlag_ type="bool">False</entityGroupFlag_><isTeleportCamera_ type="bool">False</isTeleportCamera_><affectRotTypeForTargetActorPin_ value="0" type="enum">ROT_NONE</affectRotTypeForTargetActorPin_><isUseRayCheck_ type="bool">False</isUseRayCheck_><isForceCreateActor_EvenRayCheckNG_ type="bool">True</isForceCreateActor_EvenRayCheckNG_><upperRayOffset type="float">2</upperRayOffset><lowerRayOffset type="float">3</lowerRayOffset><bRayCastShiftBlockCollision_ type="bool">False</bRayCastShiftBlockCollision_><waitCollisionAfterSetTrans_ type="bool">False</waitCollisionAfterSetTrans_><isAffectRotYTargetActorPin_ type="bool">False</isAffectRotYTargetActorPin_><isWorldRotationOffset_ type="bool">False</isWorldRotationOffset_><isMoveToTargetActorScene_ type="bool">False</isMoveToTargetActorScene_><rotatePositionOffsetWithTargetActorRotation type="bool">False</rotatePositionOffsetWithTargetActorRotation>')
  Connect-Pins $enemy get_ $shift actor_
  Connect-Pins $enemy get_ $shift targetActorPin_
  Connect-Pins (New-ConstVector 0 $height 0 0) out_ $shift positionOffset_
  return $shift
}
$lower=New-Shift -50
$raise=New-Shift 50
$second=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$which=New-FloatTest $second get_ $none out_ $greater
Connect-Pins $fightable true_ $which in_
$useRoad=New-Assign $roadId out_ $areaId 8 SVT_FIXID
$useTest=New-Assign $testId out_ $areaId 8 SVT_FIXID
Connect-Pins $which true_ $useRoad in_
Connect-Pins $which false_ $useTest in_
Connect-Pins $useRoad out_ $lower in_
Connect-Pins $useTest out_ $lower in_
Connect-Pins $lower out_ $area in_
Connect-Pins $area successed_ $raise in_
Connect-Pins $area failed_ $raise in_
$foes=New-TestNode 'Black.Sequence.Variable.SequenceVariableList' '<bIsClear_ type="bool">False</bIsClear_>'
$noFoes=New-TestNode 'Black.Sequence.Variable.SequenceVariableListDelete2' ($isolated+'<clearAll_ type="bool">True</clearAll_>')
Connect-Pins $foes getContainer_ $noFoes list_
$addFoe=New-Assign $enemy get_ $foes 6 SVT_OBJECT addElement_
Connect-Pins $noFoes out_ $addFoe in_
$join=New-AreaNode SetActorsInDynamicBattleArea ''
Connect-Pins $foes getContainer_ $join actorListIn_
# The game's script sets the condition from the same table row before it adds anyone.
$condition=New-TestNode 'Black.Sequence.Action.Level.SequenceActionSetBattleAreaCondition' ($isolated+'<prefixType_ value="0" type="enum">TERITORY_FIXID_PREFIX_TERITORY_LAYOUT</prefixType_><battleTeritoryFixid_ type="Fixid" /><battleTeritoryFixid_sub_ type="Fixid" /><battleAreaConditionFixid_ type="Fixid" />')
$normal=New-TestNode "$framework.Variable.SequenceConstFixid" '<data_><table_ type="string">param</table_><value_ type="Fixid" fixid="16874710">BA_DEFAULT</value_></data_>'
Connect-Pins $areaId get_ $condition valueBattleAreaFixid_
Connect-Pins $normal out_ $condition valueBattleAreaConditionFixid_
Connect-Pins $addFoe out_ $condition in_
Connect-Pins $condition isChanged_ $join in_
Connect-Pins $condition isFailed_ $join in_
# Joining right after the area was made failed in the real game, so wait first. After a failure,
# delete the area and try the other id, up to six times in all. The results go to the log once the
# enemy is gone: area 1 made, 2 failed; join 1 or 2 with the first or second id, 3 failed. There is
# no message box, because one pauses the game.
$areaResult=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$joinResult=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$tries=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$joinOnce=New-ControlGate $false
foreach($way in @{pin='successed_';number=1},@{pin='failed_';number=2}){
  $note=New-Assign (New-Constant $way.number) out_ $areaResult 2 SVT_FLOAT
  Connect-Pins $area $way.pin $note in_
  Connect-Pins $area $way.pin $joinOnce activateAndClose_
}
function New-Minus($left,$leftPin,$right,$rightPin){
  $minus=New-TestNode "$framework.Variable.SequenceOperatorSubtract" ''
  Connect-Pins $left $leftPin $minus in1_
  Connect-Pins $right $rightPin $minus in2_
  return $minus
}
$minusOne=New-Constant -1
$joinSoon=New-Delay '0.5'
$joinable=New-EnemyCheck
$joined=New-Assign (New-Minus $second get_ $minusOne out_) out_ $joinResult 2 SVT_FLOAT
$missed=New-Assign (New-Constant 3) out_ $joinResult 2 SVT_FLOAT
$other=New-Assign (New-Minus (New-Constant 1) out_ $second get_) out_ $second 2 SVT_FLOAT
$count=New-Assign (New-Minus $tries get_ $minusOne out_) out_ $tries 2 SVT_FLOAT
$again=New-FloatTest (New-Constant 6) out_ $tries get_ $greater
$dropArea=New-AreaDelete
$retry=New-Delay '0.5'
$still=New-EnemyCheck
Connect-Pins $joinOnce out_ $joinSoon in_
Connect-Pins $joinSoon out_ $joinable in_
Connect-Pins $joinable true_ $noFoes in_
Connect-Pins $joinable false_ $joinOnce open_
Connect-Pins $join successed_ $joined in_
Connect-Pins $joined out_ $joinOnce open_
Connect-Pins $join failed_ $missed in_
Connect-Pins $missed out_ $dropArea in_
Connect-Pins $missed out_ $count in_
Connect-Pins $count out_ $other in_
Connect-Pins $other out_ $joinOnce open_
Connect-Pins $other out_ $again in_
Connect-Pins $again true_ $retry in_
Connect-Pins $retry out_ $still in_
Connect-Pins $still true_ $which in_
Connect-Pins $createOnce out_ (New-Assign $none out_ $tries 2 SVT_FLOAT) in_
function New-ForceTarget{
  $force=New-TestNode 'Black.Sequence.Action.Actor.AI.Recognition.SequenceActionAISetForceTarget' ($isolated+'<slot_ value="8" type="enum">TARGET_SLOT_TYPE_LEVEL</slot_><setBodyTarget_ type="bool">False</setBodyTarget_>')
  Connect-Pins $enemy get_ $force inActor_
  return $force
}
$provoke=New-ForceTarget
Connect-Pins $pc actor_ $provoke inTargets_
# 12: only when the enemy does not choose a target by itself.
$targetable=New-EnemyCheck
Connect-Pins $fightTests[11] true_ $targetable in_
$whom=New-FloatTest $none out_ $order x_ $equal
Connect-Pins $targetable true_ $whom in_
# In the real game a later target did not replace the first within 5 s. So let go of it first.
Connect-Pins $whom true_ $provoke inReset_
Connect-Pins $whom true_ $provoke inSet_
$from=$whom
$fightAims=@(foreach($i in 0..3){
  $is=New-FloatTest $order x_ (New-Constant ($i+1)) out_ $equal
  Connect-Pins $from false_ $is in_
  $here=New-Branch $inParty[$i] resultPin_
  Connect-Pins $is true_ $here in_
  $aim=New-ForceTarget
  Connect-Pins $party $members[$i] $aim inTargets_
  Connect-Pins $here true_ $aim inReset_
  Connect-Pins $here true_ $aim inSet_
  $from=$is
  @{here=$here;aim=$aim;member=$members[$i]}
})
# 13: a motion by its number.
function New-Whole($value){New-TestNode "$framework.Variable.SequenceConstInt" "<value_ type=`"int`">$value</value_>"}
function New-IntSum($left,$leftPin,$right){
  $sum=New-TestNode 'Black.Sequence.Operator.SequenceOperatorCalculateInt' '<operatorType_ value="1" type="enum">BI_OPERATOR_ADD</operatorType_><operatorTypeLast_ value="1" type="enum">BI_OPERATOR_ADD</operatorTypeLast_>'
  Connect-Pins $left $leftPin $sum dynamicVarInputPin2_
  Connect-Pins (New-Whole $right) out_ $sum dynamicVarInputPin3_
  Set-PinLabel $sum dynamicVarInputPin2_ A
  Set-PinLabel $sum dynamicVarInputPin3_ B
  return $sum
}
$asked=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToInt" ''
Connect-Pins $order x_ $asked v_
$motionId=New-TestNode 'Black.Sequence.Operator.SequenceOperatorIntFixidToFixid' ''
Connect-Pins (New-IntSum $asked o_ 16777216) dynamicVarOutputPin1_ $motionId in_
$playable=New-EnemyCheck
Connect-Pins $fightTests[12] true_ $playable in_
$play=New-TestNode 'Black.Sequence.Actor.SequenceActionActorPlayMotion' ($isolated+'<motionId_Fix_ type="Fixid" /><waitMotionEnd_ type="bool">False</waitMotionEnd_><waitOneFrame_ type="bool">False</waitOneFrame_><messageTimeOut_ type="float">0</messageTimeOut_>')
Connect-Pins $enemy get_ $play actor_
Connect-Pins $motionId out_ $play motionId_
Connect-Pins $playable true_ $play in_
# 14: the game's own enemies, read the way the game's road fights do. This changes nothing.
function New-SmallNumber($source,$pin){ # a number of the game's, less 16777216, as a float
  $whole=New-TestNode 'Black.Sequence.Operator.SequenceOperatorIntFixidToInt' ''
  Connect-Pins $source $pin $whole in_
  $small=New-TestNode "$framework.Variable.Conversion.SequenceConversionIntToFloat" ''
  Connect-Pins (New-IntSum $whole out_ -16777216) dynamicVarOutputPin1_ $small v_
  return $small
}
$surveyId=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$surveyHealth=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$surveyIndex=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$free=New-EnemyCheck
Connect-Pins $fightTests[13] true_ $free in_
$list=New-TestNode 'Black.Sequence.Action.Level.SequenceActionGetBattleAreaSpawnList' ($isolated+'<prefixType_ value="0" type="enum">TERITORY_FIXID_PREFIX_TERITORY_LAYOUT</prefixType_><teritoryFixId_ type="Fixid" /><teritoryFixId_sub_ type="Fixid" /><isUseGroupTeritoryFixid_ type="bool">False</isUseGroupTeritoryFixid_><isUpdate_ type="bool">False</isUpdate_><isCheckBattleAreaInPlayer_ type="bool">True</isCheckBattleAreaInPlayer_><bExcludeDead_ type="bool">False</bExcludeDead_>')
Connect-Pins $free false_ $list in_
$one=New-TestNode 'Black.Sequence.Variable.SequenceVariableGetInList' ($isolated+'<getIndex_ type="int">0</getIndex_>')
Connect-Pins $list spawnActorListPin_ $one list_
Connect-Pins $asked o_ $one nodeIndex_
Connect-Pins $list createdList_ $one in_
$surveyLife=New-ReadHealth $hp $one element_
$surveyWho=New-ReadHealth 'value="13" type="enum">STATUS_CHARACTER_ID' $one element_
Connect-Pins $one success_ $surveyWho.read in_
Connect-Pins $surveyWho.read out_ $surveyLife.read in_
$found=New-Assign (New-SmallNumber $surveyWho.read int_) o_ $surveyId 2 SVT_FLOAT
$foundLife=New-Assign $surveyLife.number o_ $surveyHealth 2 SVT_FLOAT
$foundIndex=New-Assign (New-Minus $order x_ $minusOne out_) out_ $surveyIndex 2 SVT_FLOAT
Connect-Pins $surveyLife.read out_ $found in_
Connect-Pins $found out_ $foundLife in_
Connect-Pins $foundLife out_ $foundIndex in_
$noneThere=New-Assign (New-Minus $minusOne out_ $order x_) out_ $surveyIndex 2 SVT_FLOAT
Connect-Pins $list failedList_ $noneThere in_
Connect-Pins $one failure_ $noneThere in_
# What the enemy is doing, for the friend's game.
$enemyTarget=New-TestNode 'Black.Sequence.Actor.SequenceVariableActorObject' '<kind_ value="1" type="enum">ACTOR_TARGET</kind_>'
Connect-Pins $enemy get_ $enemyTarget inValue_
$aimAt=New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'
$isAim=@(foreach($i in 0..3){
  $op='value="0" type="enum">BOC_OPERATOR_EQUAL_EQUAL'
  $same=New-TestNode 'Black.Sequence.Operator.Compare.SequenceOperatorCompareObject' "<operatorType_ $op</operatorType_><operatorTypeLast_ $op</operatorTypeLast_>"
  Connect-Pins $party $members[$i] $same dynamicVarInputPin2_
  Connect-Pins $enemyTarget actor_ $same dynamicVarInputPin1_
  Set-PinLabel $same dynamicVarInputPin1_ A
  Set-PinLabel $same dynamicVarInputPin2_ B
  $same
})
$enemyFacing=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
Connect-Pins $enemyTurn vector_ $enemyFacing v_
$gauge=New-TestNode 'Black.Sequence.Action.Level.BattleArea.SequenceActionSetForceEncountGage' ($isolated+'<encountGage_ type="float">100</encountGage_><second_ type="float">0</second_><resultReset_ type="bool">False</resultReset_>')
Connect-Pins $fightable true_ $gauge in_
# 10 and 11: end the battle. The game does not do this by itself after a forced one.
function New-EmptyGauge($reset){New-TestNode 'Black.Sequence.Action.Level.BattleArea.SequenceActionSetForceEncountGage' ($isolated+'<encountGage_ type="float">0</encountGage_><second_ type="float">0</second_><resultReset_ type="bool">'+$reset+'</resultReset_>')}
$calm=New-EmptyGauge 'False'
Connect-Pins $fightTests[9] true_ $calm in_
Connect-Pins $fightTests[9] true_ (New-AreaDelete) in_
$calmer=New-EmptyGauge 'True'
Connect-Pins $fightTests[10] true_ $calmer in_
$forget=New-TestNode 'Black.Sequence.Action.Level.SequenceActionSetBattleAreaInfoClearAll' ($isolated+'<prefixType_ value="0" type="enum">PREFIX_TYPE_BATTLE_AREA</prefixType_><teritoryFixId_ type="Fixid" fixid="17073029">DYNAMIC_BATTLE_TEST_AREA</teritoryFixId_>')
Connect-Pins $fightTests[10] true_ $forget in_
Connect-Pins $fightTests[10] true_ (New-AreaDelete) in_

$partyHealth=@(foreach($i in 0..3){New-TestNode "$framework.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'})
$partySum=$partyHealth[0]
$sumPin='get_'
foreach($i in 1..3){
  $add=New-TestNode "$framework.Variable.SequenceOperatorAdd" ''
  Connect-Pins $partySum $sumPin $add in1_
  Connect-Pins $partyHealth[$i] get_ $add in2_
  $partySum=$add;$sumPin='out_'
}
function New-FightPhase($phase){
  $exists=New-EnemyCheck
  $now=New-ReadHealth $hp
  $most=New-ReadHealth $hpMax
  $mine=New-ReadHealth $hp $pc actor_
  $motion=New-TestNode 'Black.Sequence.Actor.SequenceActionActorGetLastPlayMotionId' $isolated
  Connect-Pins $enemy get_ $motion inActor_
  $motionNumber=New-SmallNumber $motion lastPlayMotionId_
  $delay=New-Delay '0.1'
  $done=@()
  foreach($live in $true,$false){
    $join=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
    if($live){Connect-Pins $now.number o_ $join x_;Connect-Pins $most.number o_ $join y_}
    else{Connect-Pins $none out_ $join x_;Connect-Pins $none out_ $join y_}
    Connect-Pins $taken get_ $join z_
    Connect-Pins (New-Constant (7121521+$phase)) out_ $join w_
    $state=New-VectorWrite $join out_ $fightState
    $party4=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
    if($live){Connect-Pins $mine.number o_ $party4 x_;Connect-Pins $partySum $sumPin $party4 y_;Connect-Pins $made get_ $party4 z_}
    else{foreach($axis in 'x_','y_','z_'){Connect-Pins $none out_ $party4 $axis}}
    Connect-Pins (New-Constant (7441871+$phase)) out_ $party4 w_
    $team=New-VectorWrite $party4 out_ $fightParty
    if($live){$place=New-TaggedWrite $enemyPosition $fightPlace (7221637+$phase)}
    else{
      $nowhere=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
      Connect-Pins $areaResult get_ $nowhere x_;Connect-Pins $joinResult get_ $nowhere y_
      Connect-Pins $none out_ $nowhere z_;Connect-Pins (New-Constant (7221637+$phase)) out_ $nowhere w_
      $place=New-VectorWrite $nowhere out_ $fightPlace
    }
    Connect-Pins $state out_ $place in_
    $doing=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
    if($live){Connect-Pins $aimAt get_ $doing x_;Connect-Pins $enemyFacing y_ $doing y_;Connect-Pins $motionNumber o_ $doing z_}
    else{Connect-Pins $surveyId get_ $doing x_;Connect-Pins $surveyHealth get_ $doing y_;Connect-Pins $surveyIndex get_ $doing z_}
    Connect-Pins (New-Constant (7551233+$phase)) out_ $doing w_
    $act=New-VectorWrite $doing out_ $fightAim
    Connect-Pins $place out_ $team in_
    Connect-Pins $team out_ $act in_
    $done+=@{state=$state;act=$act}
  }
  Connect-Pins $exists true_ $now.read in_
  Connect-Pins $now.read out_ $most.read in_
  Connect-Pins $most.read out_ $mine.read in_
  $aimClear=New-Assign $none out_ $aimAt 2 SVT_FLOAT
  Connect-Pins $mine.read out_ $motion in_
  Connect-Pins $motion out_ $aimClear in_
  # Each member who is there, one after the other. The others keep their last number.
  $from=@(@{node=$aimClear;pin='out_'})
  foreach($i in 0..3){
    $here=New-Branch $inParty[$i] resultPin_
    $health=New-ReadHealth $hp $party $members[$i]
    $keep=New-Assign $health.number o_ $partyHealth[$i] 2 SVT_FLOAT
    foreach($f in $from){Connect-Pins $f.node $f.pin $here in_}
    Connect-Pins $here true_ $health.read in_
    Connect-Pins $health.read out_ $keep in_
    $aimed=New-Branch $isAim[$i] resultPin_
    $keepAim=New-Assign (New-Constant ($i+1)) out_ $aimAt 2 SVT_FLOAT
    Connect-Pins $keep out_ $aimed in_
    Connect-Pins $aimed true_ $keepAim in_
    $from=@(@{node=$keepAim;pin='out_'},@{node=$aimed;pin='false_'},@{node=$here;pin='false_'})
  }
  foreach($f in $from){Connect-Pins $f.node $f.pin $done[0].state in_}
  Connect-Pins $exists false_ $done[1].state in_
  # Take the command, then clear both inboxes before anything runs.
  # The copies carry no tag, so the DLL can only ever find the inboxes.
  $takeSpot=New-TaggedWrite $fightSpot $doSpot 0 get_
  $takeCommand=New-TaggedWrite $fightCommand $doCommand 0 get_
  $emptySpot=New-ConstVector 0 -4567123 0 (7321843+$phase)
  $emptyCommand=New-ConstVector 0 -4567123 0 (7331957+$phase)
  $clearSpot=New-VectorWrite $emptySpot out_ $fightSpot
  $clearCommand=New-VectorWrite $emptyCommand out_ $fightCommand
  foreach($path in $done){Connect-Pins $path.act out_ $takeSpot in_}
  Connect-Pins $takeSpot out_ $takeCommand in_
  Connect-Pins $takeCommand out_ $clearSpot in_
  Connect-Pins $clearSpot out_ $clearCommand in_
  Connect-Pins $clearCommand out_ $delay in_
  Connect-Pins $clearCommand out_ $fightTests[0] in_
  return @{begin=$exists;end=$delay;take=$takeCommand;clear=$clearCommand}
}
$fightA=New-FightPhase 0
$fightB=New-FightPhase 1
Connect-Pins $wait out_ $fightA.begin in_
Connect-Pins $fightA.end out_ $fightB.begin in_
Connect-Pins $fightB.end out_ $fightA.begin in_
