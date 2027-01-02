# All four party members, for both games to agree on where everyone stands. Graph.ps1
# dot-sources this file after the lanes, so it uses that file's helpers and their nodes.
#
# FFXV's AI runs the characters nobody plays, separately in each game, so they drift apart.
# The host's game keeps its AI. The friend's DLL sends orders here to make its two copies
# stand where the host's do. This is a two-phase loop of its own with its own tagged vectors.
# K is the player number: 0 Noctis, 1 Gladio, 2 Prompto, 3 Ignis.
#
#   8011101 + 10 K  position, or 0, -4567123, 0 when that member is not in the party
#   8023101 + 10 K  rotation in degrees, or the same
#   8035101 + 10 K  order, idle at 0, -4567123, 0. As for the companion in the main inbox: a step
#                   to walk, 999998 hold, 999997 turn, below 3 an air step, above 1000000 place
#
# An idle order lets the member go: they stay there and the game's AI takes over again. Orders are
# refused for the player, for the companion of the main loop, for someone absent and
# while a character change is pending. In battle the DLL only sends them to members far from the player. The commands that change a character or the companion
# let every member go first.
$memberFeature=4096
function New-MemberTest($source,$pin,$value,$operator){
  $limit=New-TestNode "$framework.Variable.SequenceConstFloat" "<value_ type=`"float`">$value</value_>"
  $test=New-TestNode "$framework.Variable.SequenceOperatorCompare" "<operator_ $operator</operator_>"
  Connect-Pins $source $pin $test in1_
  Connect-Pins $limit out_ $test in2_
  return $test
}
# The same settings as the companion's own motion, so all of them move alike.
function Copy-MemberNode($node){
  New-TestNode $node.type (($node.ChildNodes|Where-Object {!$_.SelectSingleNode('connections_')}|ForEach-Object {$_.OuterXml}) -join '')
}
$memberAbove='value="4" type="enum">GREATER_THAN'
$memberEqual='value="0" type="enum">EQUAL_EQUAL'
$memberLane=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
Connect-Pins $status get_ $memberLane v_
$memberFlat=New-TestNode "$framework.Variable.SequenceConstFloat" '<value_ type="float">0</value_>'
$memberSet=@(foreach($k in 0..3){
  $c=@{name=$members[$k];slotAt=New-VectorSlot;slotFacing=New-VectorSlot;slotOrder=New-VectorSlot;doing=New-VectorSlot;goal=New-VectorSlot}
  $c.at=New-ActorVector 'value="0" type="enum">POSITION' $party $c.name
  $c.facing=New-ActorVector 'value="9" type="enum">ROTATION_DEGREE' $party $c.name
  # Held like a companion: the game's AI waits while orders come.
  $c.hold=Copy-MemberNode $lanes[$k].ai
  $c.engage=New-ControlGate $false
  $c.release=New-ControlGate $true
  $c.reject=New-ControlGate $false
  Connect-Pins $party $c.name $c.hold actor_
  Connect-Pins $c.reject out_ $c.release activateAndClose_
  Connect-Pins $c.engage out_ $c.hold in_
  Connect-Pins $c.engage out_ $c.release open_
  Connect-Pins $c.release out_ $c.hold stop_
  Connect-Pins $c.release out_ $c.engage open_
  # This member may just have become the companion, whose lane holds the same AI. Let the lane
  # take hold again with its next command.
  Connect-Pins $c.release out_ $lanes[$k].engage open_
  $c.order=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
  Connect-Pins $c.doing get_ $c.order v_
  $c.any=New-MemberTest $c.order y_ 0 $memberAbove
  $c.wait=New-MemberTest $c.order y_ 999998 $memberEqual
  $c.turn=New-MemberTest $c.order y_ 999997 $memberEqual
  $c.high=New-MemberTest $c.order y_ 3 $memberAbove
  $c.far=New-MemberTest $c.order y_ 1000000 $memberAbove
  # Z of the status is 16 * (1 + the companion's number), plus the player's bit.
  $c.from=New-MemberTest $memberLane z_ (16*($k+1)-1) $memberAbove
  $c.past=New-MemberTest $memberLane z_ (16*($k+2)-1) $memberAbove
  $memberAcross=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
  foreach($axis in 'x_','z_'){Connect-Pins $c.order $axis $memberAcross $axis}
  foreach($axis in 'y_','w_'){Connect-Pins $memberFlat out_ $memberAcross $axis}
  $memberWhole=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
  foreach($axis in 'x_','y_','z_'){Connect-Pins $c.order $axis $memberWhole $axis}
  Connect-Pins $memberFlat out_ $memberWhole w_
  $c.step=New-SumVector $c.at vector_ $memberAcross out_
  $c.lift=New-SumVector $c.at vector_ (New-SumVector $memberWhole out_ (New-ConstVector 0 -2 0) out_) outputPin_
  $c.spot=New-SumVector $memberWhole out_ (New-ConstVector 0 -1020000 0) out_
  $c
})
function New-MemberPhase($phase){
  $alive=New-Branch $playerExists resultPin_
  $retry=New-Delay 1
  $end=New-Delay '0.1'
  Connect-Pins $alive false_ $retry in_
  Connect-Pins $retry out_ $alive in_
  $previous=@{node=$alive;pin='true_'};$parts=@()
  foreach($k in 0..3){
    $c=$memberSet[$k]
    Connect-Pins $alive false_ $c.reject in_
    # ---- report
    $here=New-Branch $inParty[$k] resultPin_
    $at=New-TaggedWrite $c.at $c.slotAt (8011101+10*$k+$phase)
    $facing=New-TaggedWrite $c.facing $c.slotFacing (8023101+10*$k+$phase)
    $noAt=New-VectorWrite (New-ConstVector 0 -4567123 0 (8011101+10*$k+$phase)) out_ $c.slotAt
    $noFacing=New-VectorWrite (New-ConstVector 0 -4567123 0 (8023101+10*$k+$phase)) out_ $c.slotFacing
    # ---- take the order. Its copy carries no tag, or the DLL would find two
    $copy=New-TaggedWrite $c.slotOrder $c.doing 0 get_
    $clear=New-VectorWrite (New-ConstVector 0 -4567123 0 (8035101+10*$k+$phase)) out_ $c.slotOrder
    Connect-Pins $previous.node $previous.pin $here in_
    Connect-Pins $here true_ $at in_
    Connect-Pins $at out_ $facing in_
    Connect-Pins $here false_ $noAt in_
    Connect-Pins $noAt out_ $noFacing in_
    Connect-Pins $facing out_ $copy in_
    Connect-Pins $noFacing out_ $copy in_
    Connect-Pins $copy out_ $clear in_
    # ---- carry it out
    $any=New-Branch $c.any out_
    $from=New-Branch $c.from out_
    $past=New-Branch $c.past out_
    $guard=New-Guard $k $c.reject -always
    Connect-Pins $clear out_ $any in_
    Connect-Pins $any false_ $c.reject in_
    Connect-Pins $any true_ $from in_
    Connect-Pins $from false_ $guard.enter in_
    Connect-Pins $from true_ $past in_
    Connect-Pins $past true_ $guard.enter in_
    Connect-Pins $past false_ $c.reject in_
    Connect-Pins $guard.go false_ $c.engage activateAndClose_
    $still=New-Branch $c.wait out_
    $turn=New-Branch $c.turn out_
    $high=New-Branch $c.high out_
    $far=New-Branch $c.far out_
    Connect-Pins $guard.go false_ $still in_
    Connect-Pins $still false_ $turn in_
    Connect-Pins $turn false_ $high in_
    Connect-Pins $high true_ $far in_
    $part=@{here=$here;wait=$still;clear=$clear;guard=$guard;any=$any;past=$past;from=$from;far=$far;high=$high;turnIf=$turn;acts=@()}
    foreach($way in @{on=$turn;pin='true_';to=$c.step;as='turn'},@{on=$high;pin='false_';to=$c.lift;as='airMove'},@{on=$far;pin='false_';to=$c.step;as='turn','move'},@{on=$far;pin='true_';to=$c.spot;as='put'}){
      $goal=New-VectorWrite $way.to outputPin_ $c.goal
      Connect-Pins $way.on $way.pin $goal in_
      foreach($kind in $way.as){
        $act=Copy-MemberNode $lanes[$k].a[$kind]
        $who,$where=@{turn='inValueOwner_','inValueTarget_';move='inValue_','vector_';airMove='inValue_','vector_';put='actor_','position_'}[$kind]
        Connect-Pins $party $c.name $act $who
        Connect-Pins $c.goal get_ $act $where
        if($kind -eq 'put'){Connect-Pins $c.facing vector_ $act rotation_}
        if($kind -like '*move'){Connect-Pins $c.release out_ $act stop_}
        Connect-Pins $goal out_ $act in_
        $part.acts+=@{kind=$kind;act=$act;who=$who;goal=$goal}
      }
    }
    $parts+=$part
    $previous=@{node=$clear;pin='out_'}
  }
  Connect-Pins $previous.node $previous.pin $end in_
  return @{begin=$alive;end=$end;parts=$parts}
}
$memberLoop=(New-MemberPhase 0),(New-MemberPhase 1)
$memberStart=New-Delay 5
Connect-Pins $once out_ $memberStart in_
Connect-Pins $memberStart out_ $memberLoop[0].begin in_
Connect-Pins $memberLoop[0].end out_ $memberLoop[1].begin in_
Connect-Pins $memberLoop[1].end out_ $memberLoop[0].begin in_
# A character or companion command lets every member go first.
foreach($lane in $lanes){foreach($phase in $lane.a,$lane.b){foreach($c in $memberSet){Connect-Pins $phase.high true_ $c.reject in_}}}
