# The time of day both players share. Graph.ps1 dot-sources this file after
# Combat.ps1, so it uses the helpers of both.
#
# This is its own two-phase loop with its own tagged vectors, like the fight. Each update it
# publishes the clock, takes one command from the DLL and runs it. The DLL decides everything.
#
#   7823117  clock: hour of the day (0 to 24, with fractions), days since the start
#   7923119  command: X value, Y number
#
#   1 set the clock to X, a fraction of a day from 0 up to 1. The day stays the same
#   2 the same, but go on to the next day when X is earlier than the clock
#   3 run the clock at X game seconds a second. The game uses 0 to stop it and 100 to rush it
#   4 run the clock at its normal speed
#
# The nodes and their pins are the ones FFXV's own scripts use. Its online mode sets the clock
# this way before camp (level/world/worldshare/worldshare_camp_multi), from a number the host sent.
# Variable names start with $clock, so that they cannot replace one of the other two files.
$clockSlot=New-VectorSlot
$clockCommand=New-VectorSlot
$clockDo=New-VectorSlot
# Both spellings of the two settings get the same value. FFXV reads passingDay_ and instantUpdate2_.
function New-ClockTimer($nextDay){
  New-TestNode 'Black.Sequence.Variable.SequenceVariableWorldTimer' ('<passingDay2_ type="bool">'+$nextDay+'</passingDay2_><instantUpdate2_ type="bool">True</instantUpdate2_><passingDay_ type="bool">'+$nextDay+'</passingDay_><instantUpdate_ type="bool">True</instantUpdate_>')
}
$clockTimer=New-ClockTimer 'False'
$clockDays=New-TestNode "$framework.Variable.Conversion.SequenceConversionIntToFloat" ''
# IntToFloat gives 0 for the kind of number that days_ holds. An int variable takes it, and FFXV's own
# scripts read the day through one too.
$clockDay=New-TestNode "$framework.Variable.SequenceVariableInt" '<value_ type="int">0</value_>'
Connect-Pins $clockDay get_ $clockDays v_
$clockOrder=New-TestNode "$framework.Variable.Conversion.SequenceConversionVectorToFloat" ''
Connect-Pins $clockDo get_ $clockOrder v_
$clockTests=@()
foreach($clockNumber in 1..4){
  $clockTest=New-FloatTest $clockOrder y_ (New-Constant $clockNumber) out_ $equal
  if($clockTests){Connect-Pins $clockTests[-1] false_ $clockTest in_}
  $clockTests+=$clockTest
}
$clockSet=New-Assign $clockOrder x_ (New-ClockTimer 'False') 2 SVT_FLOAT setting_
$clockPass=New-Assign $clockOrder x_ (New-ClockTimer 'True') 2 SVT_FLOAT setting_
Connect-Pins $clockTests[0] true_ $clockSet in_
Connect-Pins $clockTests[1] true_ $clockPass in_
$clockSpeed=New-TestNode 'Black.Sequence.Action.System.SequenceActionSetWorldTimerSpeed' ($isolated+'<speed_ type="float">32</speed_>')
# stop_ holds the clock until something starts it again. Only start_ makes it run, and 32 is the speed
# the game normally runs at (32.3 measured). In the first real test stop_ was taken for "back to normal".
$clockNormal=New-TestNode 'Black.Sequence.Action.System.SequenceActionSetWorldTimerSpeed' ($isolated+'<speed_ type="float">32</speed_>')
Connect-Pins $clockOrder x_ $clockSpeed speedPin_
Connect-Pins $clockTests[2] true_ $clockSpeed start_
Connect-Pins $clockTests[3] true_ $clockNormal start_

function New-ClockPhase($phase){
  $clockNow=New-TestNode "$framework.Variable.Conversion.SequenceConversionFloatToVector" ''
  Connect-Pins $clockTimer hourFloat_ $clockNow x_
  Connect-Pins $clockDays o_ $clockNow y_
  Connect-Pins (New-Constant 0) out_ $clockNow z_
  Connect-Pins (New-Constant (7823117+$phase)) out_ $clockNow w_
  $clockRead=New-Assign $clockTimer days_ $clockDay 1 SVT_INT
  $clockTell=New-VectorWrite $clockNow out_ $clockSlot
  Connect-Pins $clockRead out_ $clockTell in_
  # Take the command, then clear the inbox before it runs. The copy carries no tag.
  $clockTake=New-TaggedWrite $clockCommand $clockDo 0 get_
  $clockClear=New-VectorWrite (New-ConstVector 0 -4567123 0 (7923119+$phase)) out_ $clockCommand
  $clockRest=New-Delay '0.1'
  Connect-Pins $clockTell out_ $clockTake in_
  Connect-Pins $clockTake out_ $clockClear in_
  Connect-Pins $clockClear out_ $clockRest in_
  Connect-Pins $clockClear out_ $clockTests[0] in_
  return @{begin=$clockRead;end=$clockRest;clear=$clockClear}
}
$clockA=New-ClockPhase 0
$clockB=New-ClockPhase 1
Connect-Pins $wait out_ $clockA.begin in_
Connect-Pins $clockA.end out_ $clockB.begin in_
Connect-Pins $clockB.end out_ $clockA.begin in_
