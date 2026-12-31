#!/usr/bin/env python3
"""Runs the nodes src/Graph.ps1 added, read back from the built script.
Usage: GraphSim.py graph.xml   (XmlBinary2Document.ToXml of the built .ebex)
It follows triggers and pulls values as the visual script does. The game's own
actions (moving, holding AI, changing the player) are recorded, not performed,
so this proves the wiring and not how FFXV reacts."""
import collections, heapq, itertools, sys
import xml.etree.ElementTree as ET

MEMBERS = ['actorNoctisPin_', 'actorGladiolusPin_', 'actorPromptoPin_', 'actorIgnisPin_']
IDLE = -4567123
POS, OWN, STATUS, ECHO, INBOX, ROT, FACING = 6317421, 6517421, 6817421, 7423721, 7543381, 8439513, 6917421
MOVES = ('SequenceActionActorMove', 'SequenceActionActorRotationTarget')
AI = 'SequenceActionExecAIModeWait'
FIGHT, PLACE, SPOT, COMMAND = 7121521, 7221637, 7321843, 7331957
VARIABLES = {'SequenceVariableVector': (0., 0., 0., 0.), 'SequenceVariableFloat': 0., 'SequenceVariableObject': None, 'SequenceVariableFixid': None}

class Sim:
    def __init__(self, path, request_works=True):
        self.nodes = {}
        for e in ET.parse(path).getroot().find('objects'):
            self.nodes[int(e.get('objectIndex'))] = e
        self.kind = {i: e.get('type').split('.')[-1] for i, e in self.nodes.items()}
        self.links = collections.defaultdict(list)
        for i, e in self.nodes.items():
            if i < 1155: continue
            for pin in e:
                for part in [pin] + (list(pin) if pin.tag == 'refOutPorts_' else []):
                  for r in part.findall('./connections_/reference'):
                    self.links[i, pin.tag if part is pin else pin.tag + '.' + part.tag].append((int(r.get('objectIndex')), r.get('relativePath')))
        self.slots = {i: VARIABLES[k] for i, k in self.kind.items() if k in VARIABLES and i >= 1155}
        self.enemies = {}; self.area = None; self.joins = 0; self.used = []; self.lists = collections.defaultdict(list); self.loads = True   # number: [health, highest, position]; False: the game cannot create one
        self.closed = {i: self.text(i, 'closed_') == 'True' for i, k in self.kind.items() if k == 'SequenceActionGate' and i >= 1155}
        self.read = {}; self.created = None
        self.party = {k: [100. + 10 * k, 73., 200. + 10 * k] for k in range(4)}
        self.player = 0; self.battle = False; self.pending = False; self.request_works = request_works
        self.now = 0.; self.queue = []; self.count = itertools.count(); self.log = []; self.held = set(); self.steps = 0
        begin = [i for i, k in self.kind.items() if k == 'SequenceEventPlayerStarted' and i >= 1155]
        assert len(begin) == 1
        self.fire(begin[0], 'out_')
    def text(self, i, tag): return self.nodes[i].findtext(tag)
    def one(self, i, pin):
        a = self.links[i, pin]; assert len(a) == 1, (i, self.kind[i], pin, a); return a[0]
    def later(self, seconds, what): heapq.heappush(self.queue, (round(self.now + seconds, 4), next(self.count), what))
    def run(self, seconds):
        end = self.now + seconds
        while self.queue and self.queue[0][0] <= end:
            self.now, _, what = heapq.heappop(self.queue); self.steps = 0; what()
        self.now = end
    def step(self): # to just after the next script update
        phase = self.tagged(POS)[0]
        for _ in range(200):
            self.run(.01)
            if self.tagged(POS)[0] != phase: return
        raise AssertionError('script stopped')
    # ---- values
    def actor(self, i, pin):
        k = self.kind[i]
        if k == 'SequenceVariableActorObject': return self.player
        if k == 'SequenceVariableObject': return self.slots[i] if self.slots[i] in self.enemies else None
        if k == 'SequenceActionActorCreate': return self.created
        assert k == 'SequenceActionGetPartyMembers', k
        n = MEMBERS.index(pin); return n if n in self.party else None
    def value(self, i, pin):
        k = self.kind[i]
        if k in VARIABLES: return self.actor(i, pin) if k == 'SequenceVariableObject' else self.slots[i]
        if k == 'SequenceActionActorCreate': return self.created
        if k == 'SequenceActionActorGetStatusInt': return self.read[i]
        if k == 'SequenceConversionIntToFloat': return float(self.value(*self.one(i, 'v_')))
        if k == 'SequenceConversionFloatToInt': return int(self.value(*self.one(i, 'v_')))
        if k == 'SequenceOperatorSubtract': return self.value(*self.one(i, 'in1_')) - self.value(*self.one(i, 'in2_'))
        if k == 'SequenceConstVector': return tuple(float(x) for x in self.text(i, 'value_').split(','))
        if k == 'SequenceConstFixid': return self.text(i, 'data_/value_')
        if k == 'SequenceVariableParamTable':
            assert pin == 'refOutPorts_.parameter0_' and self.text(i, 'tagId_') == 'TERITORY_LAYOUT' and self.value(*self.one(i, 'variableElementId_')) == 'DYNAMIC_BATTLE_TEST'; return 'table'
        if k == 'SequenceConstFloat': return float(self.text(i, 'value_'))
        if k == 'SequenceVariableInt': return int(self.text(i, 'value_'))
        if k == 'SequenceConversionVectorToFloat': return self.value(*self.one(i, 'v_'))['x_ y_ z_ w_'.split().index(pin)]
        if k == 'SequenceConversionFloatToVector': return tuple(self.value(*self.one(i, a)) for a in ('x_', 'y_', 'z_', 'w_'))
        if k == 'SequenceOperatorCalculateVector':
            assert self.text(i, 'operatorType_') == 'BV_OPERATOR_ADD'
            return tuple(a + b for a, b in zip(self.value(*self.one(i, 'dynamicVarInputPin1_')), self.value(*self.one(i, 'dynamicVarInputPin2_'))))
        if k == 'SequenceVariableActorVector':
            who = self.actor(*self.one(i, 'inValue_'))
            if who is None: return (0., 0., 0., 0.)
            if who in self.enemies: return (*self.enemies[who][2], 0.)
            return (0., 45. + who, 0., 0.) if self.text(i, 'kind_') == 'ROTATION_DEGREE' else (*self.party[who], 0.)
        if k == 'SequenceOperatorCompare':
            a, b, op = self.value(*self.one(i, 'in1_')), self.value(*self.one(i, 'in2_')), self.text(i, 'operator_')
            return a == b if op == 'EQUAL_EQUAL' else a > b if op == 'GREATER_THAN' else 1 / 0
        if k == 'SequenceOperatorCompareObject':
            b = self.actor(*self.one(i, 'dynamicVarInputPin2_'))
            if self.text(i, 'operatorType_') == 'BOC_OPERATOR_NOT_NULL': return b is not None
            assert self.text(i, 'operatorType_') == 'BOC_OPERATOR_EQUAL_EQUAL'
            return b is not None and self.actor(*self.one(i, 'dynamicVarInputPin1_')) == b
        if k == 'SequenceActionGetBattleMode': return self.battle
        if k == 'SequenceActionRequestForcePlayerChange': return self.pending
        raise AssertionError(k)
    # ---- triggers
    def fire(self, i, pin):
        for j, to in self.links[i, pin]: self.enter(j, to)
    def change(self, k, how, seconds):
        self.log.append((self.now, how, k)); self.pending = True
        def done(): self.player = k; self.pending = False
        self.later(seconds, done)
    def enter(self, i, pin):
        self.steps += 1; assert self.steps < 2000, 'endless loop inside one update'
        k = self.kind[i]
        if k == 'SequenceActionSetVariableWithProperty':
            to, at = self.one(i, 'varSet_'); new = self.value(*self.one(i, 'varGet_'))
            if at == 'addElement_': self.lists[to].append(new)
            else: assert at == 'set_'; self.slots[to] = new
            self.fire(i, 'out_')
        elif k == 'SequenceVariableListDelete2': self.lists[self.one(i, 'list_')[0]].clear(); self.fire(i, 'out_')
        elif k == 'SequenceActionActorSetTransform':
            who = self.actor(*self.one(i, 'actor_')); assert who in self.enemies and who == self.actor(*self.one(i, 'targetActorPin_'))
            for a, d in enumerate(self.value(*self.one(i, 'positionOffset_'))[:3]): self.enemies[who][2][a] += d
            self.fire(i, 'out_')
        elif k == 'SequenceActionControlIf': self.fire(i, 'true_' if self.value(*self.one(i, 'condition_')) else 'false_')
        elif k == 'SequenceActionGetBattleMode': self.fire(i, 'out_')
        elif k == 'SequenceActionWaitTime': self.later(float(self.text(i, 'time_')), lambda: self.fire(i, 'out_'))
        elif k == 'SequenceActionGate':
            if pin == 'open_': self.closed[i] = False
            elif pin == 'activateAndClose_':
                if not self.closed[i]: self.closed[i] = True; self.fire(i, 'out_')
            elif pin == 'in_':
                if not self.closed[i]: self.fire(i, 'out_')
            else: raise AssertionError(pin)
        elif k == 'SequenceActionInfoWindow': pass
        elif k == 'SequenceActionRequestForcePlayerChange':
            assert pin == 'inPin_' and self.value(*self.one(i, 'eventTypeNoPin_')) == 2
            who = self.value(*self.one(i, 'characterNoPin_'))
            if self.request_works: self.change(who, 'request', 1.5)
            else: self.log.append((self.now, 'request', who))
        elif k == 'SequenceActionChangePlayer': self.change(self.actor(*self.one(i, 'newPlayer_')), 'direct', .5)
        elif k == AI:
            who = self.actor(*self.one(i, 'actor_'))
            if pin == 'in_': self.held.add(who); self.log.append((self.now, 'hold', who))
            else: self.held.discard(who); self.log.append((self.now, 'free', who))
        elif k in MOVES:
            if pin == 'stop_': return
            turn = k == MOVES[1]
            who = self.actor(*self.one(i, 'inValueOwner_' if turn else 'inValue_')); to = self.value(*self.one(i, 'inValueTarget_' if turn else 'vector_'))
            assert who != self.player, 'moved the character the player controls'
            assert who in self.party or who in self.enemies, 'moved a missing companion'
            at = self.party[who] if who in self.party else self.enemies[who][2]
            self.log.append((self.now, 'turn' if turn else 'move', who, tuple(round(b - a, 3) for a, b in zip(at, to))))
        elif k == 'SequenceActionActorCreate':
            where = self.value(*self.one(i, 'position_'))[:3]; self.log.append((self.now, 'create', self.text(i, 'CharaEntry_')))
            def born():
                if not self.loads: self.fire(i, 'failed_'); return
                self.created = 'enemy%d' % next(self.count); self.enemies[self.created] = [1000, 1000, list(where)]; self.fire(i, 'finished_')
            self.later(1.2, born)
        elif k == 'SequenceActionActorGetStatusInt':
            who = self.actor(*self.one(i, 'inValue_')); self.read[i] = self.enemies[who][['STATUS_HP', 'STATUS_HP_MAX'].index(self.text(i, 'kind_'))]; self.fire(i, 'out_')
        elif k == 'SequenceActionActorSetStatusInt':
            assert self.text(i, 'kind_') == 'STATUS_HP'; self.enemies[self.actor(*self.one(i, 'inValue_'))][0] = self.value(*self.one(i, 'int_')); self.fire(i, 'out_')
        elif k == 'SequenceActionAISetForceTarget':
            assert pin == 'inSet_'; self.log.append((self.now, 'target', self.actor(*self.one(i, 'inActor_')), self.actor(*self.one(i, 'inTargets_'))))
        elif k == 'SequenceActionSetForceEncountGage': self.log.append((self.now, 'gauge', float(self.text(i, 'encountGage_'))))
        elif k == 'SequenceActionSetBattleAreaInfoClearAll': self.log.append((self.now, 'forget'))
        elif k == 'SequenceActionActorTeleport':
            who = self.actor(*self.one(i, 'actor_')); to = self.value(*self.one(i, 'position_')); turn = self.value(*self.one(i, 'rotation_'))
            assert who != self.player and who in self.party and turn[1] == 45. + who, 'moved the wrong character'
            self.log.append((self.now, 'place', who, tuple(round(b - a, 3) for a, b in zip(self.party[who], to))))
        elif 'DynamicBattleArea' in k:
            ident = self.slots[self.one(i, 'battleAreaFixidIn_')[0]]; assert not self.text(i, 'teritoryFixId_')
            if k.endswith('Delete'): self.area = None; self.fire(i, 'out_')
            elif k == 'SequenceActionSetDynamicBattleArea':
                there = self.area is not None
                if not there: assert ident in ('table', 'REINFORCEMENT_DYNAMIC_BA_00') and self.text(i, 'overwriteTeritoryHeight_') == '100'; self.used.append(ident); self.area = [tuple(self.enemies[self.actor(*self.one(i, 'dynamicBattleAreaObject_'))][2])]; self.log.append((self.now, 'area', self.area[0]))
                self.fire(i, 'failed_' if there else 'successed_')
            else:
                assert k == 'SequenceActionSetActorsInDynamicBattleArea'
                if self.joins > 0 or not self.area: self.joins -= 1; self.log.append((self.now, 'refused')); self.fire(i, 'failed_'); return
                (who,) = self.lists[self.one(i, 'actorListIn_')[0]]; self.area.append(who); self.log.append((self.now, 'join', who)); self.fire(i, 'successed_')
        elif k == 'SequenceActionActorSetDeath':
            who = self.actor(*self.one(i, 'inActor_')); self.enemies[who][0] = 0; self.log.append((self.now, 'kill', who)); self.fire(i, 'out_')
        elif k == 'SequenceActionActorDelete':
            who = self.actor(*self.one(i, 'actor_')); self.log.append((self.now, 'delete', who)); self.later(.5, lambda: self.enemies.pop(who, None))
        else: raise AssertionError('unexpected action ' + k)
    # ---- the DLL's view
    def tagged(self, tag):
        found = [(int(v[3] - tag) % 10000, v[:3], v[3] - tag >= 10000) for v in self.slots.values() if isinstance(v, tuple) and v[3] - tag in ((0, 1, 10000, 10001) if tag == OWN else (0, 1))]
        assert len(found) == 1, (tag, found); return found[0]
    def send(self, x, y, z=0., tag=INBOX):
        phase = self.tagged(tag)[0]; at = [i for i, v in self.slots.items() if isinstance(v, tuple) and v[3] == tag + phase]; assert len(at) == 1 and self.slots[at[0]][:3] == (0, IDLE, 0)
        self.slots[at[0]] = (float(x), float(y), float(z), float(tag + phase))
    def fight(self, number, x=0., spot=None): # one fight command, then two updates so its effect is visible
        t = self.now
        if spot: self.send(*spot, tag=SPOT)
        self.send(x, number, tag=COMMAND); self.run(.21); return [a for a in self.since(t) if a[0] != 'free']
    def status(self):
        phase, (features, party, who), _ = self.tagged(STATUS); assert features == 14
        for tag in (POS, OWN, ROT, FACING, ECHO, INBOX): assert self.tagged(tag)[0] == phase, 'vectors out of step'
        who = int(who); played = [k for k in range(4) if who >> k & 1]
        return [k for k in range(4) if int(party) >> k & 1], played[0] if played else None, (who >> 4) - 1
    def since(self, t): return [x[1:] for x in self.log if x[0] > t]

def fights(path):
    s = Sim(path); s.run(5.06); state = lambda: s.tagged(FIGHT)[1]
    for tag in (PLACE, SPOT, COMMAND): assert s.tagged(tag)[0] == s.tagged(FIGHT)[0], 'fight vectors out of step'
    assert state() == (0, 0, 0) and not s.fight(2, 50) and not s.fight(3) and not s.fight(8, 0, (1, 2, 3)) and not s.fight(9) and not s.fight(12) and state() == (0, 0, 0)
    assert [x[0] for x in s.fight(1, 0, (104, 73, 200))] == ['create'] and not s.fight(1, 0, (1, 1, 1)) # still loading
    s.run(1.5); assert len(s.enemies) == 1 and state() == (1000, 1000, 0) and s.tagged(PLACE)[1] == (104, 73, 200)
    assert not s.fight(1, 0, (1, 1, 1)); print('PASS fight: one enemy appears where asked, once')
    e = next(iter(s.enemies.values()))
    e[0] -= 100; s.fight(2, 250); assert state() == (650, 1000, 250)      # local and remote damage add up
    s.fight(2, 250); s.fight(2, 200); assert state() == (650, 1000, 250)  # repeated and late totals change nothing
    s.send(300, 2, tag=COMMAND); e[0] -= 7; s.run(.21); assert state() == (593, 1000, 300) # a hit between reading and applying is kept
    s.battle = True
    for k, name in enumerate(('Noctis', 'Gladio', 'Prompto', 'Ignis')):
        got = s.fight(4 + k, 0, [a + b for a, b in zip(s.party[k], (1, 0, .5))])
        assert got == ([] if k == s.player else [('place', k, (1, 0, .5))]), (name, got)
    foe = next(iter(s.enemies)); begin = {('target', foe, s.player), ('gauge', 100)}; s.joins = 2 # the game refuses twice
    assert set(s.fight(9)) == {('area', (104, 23, 200))} | begin; t = s.now; s.run(3); again = ('area', (104, 23, 200))
    assert s.since(t) == [('refused',), again, ('refused',), again, ('join', foe)] and s.used == ['table', 'REINFORCEMENT_DYNAMIC_BA_00', 'table']
    assert set(s.fight(9)) == begin; s.run(1); assert s.log[-1][1] == 'join' and s.tagged(PLACE)[1] == (104, 73, 200) # asking again keeps the same area
    assert s.fight(10) == [('gauge', 0)] and s.area is None; s.fight(9); s.run(1); assert set(s.fight(11)) == {('gauge', 0), ('forget',)} and s.area is None
    assert s.fight(8, 0, (105, 73, 200))[0][::2] == ('move', (1, 0, 0)); del s.party[2]; assert not s.fight(6, 0, (1, 1, 1))
    print('PASS fight: totals apply once, local hits are kept, companions move in battle and the player never does')
    assert [x[0] for x in s.fight(2, 893)] == ['kill'] and state() == (0, 1000, 893)
    s.enemies.clear(); s.run(.2); assert state()[:2] == (0, 0) and s.tagged(PLACE)[1] == (1, 1, 0) # the area was made and joined
    s.fight(1, 0, (1, 2, 3)); assert s.area is None; s.run(1.5); assert state() == (1000, 1000, 0); assert ('area', (1, -48, 3)) in s.fight(9); assert s.fight(3)[0][0] == 'delete' and s.area is None; s.run(.7); assert state() == (0, 0, 0)
    s.loads = False; s.fight(1, 0, (1, 2, 3)); s.run(2); assert state() == (0, 0, 0); s.loads = True; s.fight(1, 0, (1, 2, 3)); s.run(1.5); assert state()[0] == 1000
    a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a; print('PASS fight: kill, next enemy, removal and a failed load all recover')

def main(path):
    s = Sim(path); s.run(5.05)
    assert s.status() == ([0, 1, 2, 3], 0, 1); assert s.tagged(POS)[1] == tuple(s.party[1]) and s.tagged(OWN)[1] == tuple(s.party[0])
    phases = []
    for _ in range(20): phases.append(s.tagged(POS)[0]); s.run(.1)
    assert phases == [i % 2 for i in range(20)] or phases == [1 - i % 2 for i in range(20)]
    assert not [x for x in s.log if x[1] != 'free'], s.log
    print('PASS start: Noctis plays, Gladio is the companion, phases alternate every 0.1 s, nothing moves')
    pairs = 0
    for player in range(4):
        if s.player != player:
            t = s.now; s.send(0, 999900 + player); s.step(); assert s.tagged(ECHO)[1][1] == 999900 + player
            ticks = [s.tagged(POS)[0]]
            for _ in range(20): s.run(.1); ticks.append(s.tagged(POS)[0])
            assert all(a != b for a, b in zip(ticks, ticks[1:])), 'telemetry paused during a change'
            assert ('request', player) in s.since(t) and s.status()[1] == player and s.tagged(OWN)[1] == tuple(s.party[player])
        for lane in range(4):
            if s.status()[2] != lane:
                s.send(0, 999910 + lane); s.step(); before = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != before
            assert s.status() == ([0, 1, 2, 3], player, lane), s.status()
            assert s.tagged(ROT)[1][1] == 45 + player and s.tagged(FACING)[1][1] == 45 + lane, 'wrong rotation'
            t = s.now
            s.send(.3, 5000, .2); s.step(); s.send(0, 999998); s.step(); s.send(.1, 999997, .9); s.step(); s.send(.1, 2.25, 0); s.step()
            got = s.since(t)
            if lane == player: assert all(x[0] == 'free' for x in got), got; continue
            moves = [x for x in got if x[0] in ('move', 'turn')]
            assert [x[:2] for x in got if x[0] == 'hold'] == [('hold', lane)] and s.held == {lane}
            assert sorted(moves) == sorted([('turn', lane, (.3, 0, .2)), ('move', lane, (.3, 0, .2)), ('turn', lane, (.1, 0, .9)), ('move', lane, (.1, .25, 0))]), moves
            s.run(.2); assert not s.held, 'companion kept after commands stopped'; pairs += 1
    assert pairs == 12; print('PASS all 12 player and companion pairs: walk, hold, turn and jump reach the right character')
    # Changing lane or player while the companion is held.
    s = Sim(path); s.run(5.05); s.send(.3, 7); s.step(); assert s.held == {1}
    s.send(0, 999912); s.step(); assert not s.held; s.step(); assert s.status()[2] == 2
    s.send(.3, 7); s.step(); s.send(0, 999902); s.step(); assert not s.held, 'the new player was still held'
    s.run(2); assert s.status()[1] == 2; print('PASS a held companion is let go before a lane or player change')
    # The game ignores the request: the direct change still works.
    s = Sim(path, request_works=False); s.run(5.05); s.send(0, 999903); s.run(3); assert s.status()[1] == 0
    s.send(0, 999908); s.run(1); assert s.status()[1] == 3 and ('direct', 3) in s.since(0); print('PASS direct change when the request is ignored')
    # Refusals.
    s = Sim(path); s.run(5.05); s.battle = True; s.run(.2); assert s.tagged(OWN)[2]
    for y in (999901, 999906, 7): s.send(.1, y); s.step()
    assert not [x for x in s.log if x[1] != 'free']; s.battle = False; s.run(.2)
    s.send(0, 999901); s.step(); s.send(0, 999902); s.step(); s.send(0, 999907); s.step(); assert len([x for x in s.log if x[1] != 'free']) == 1; s.run(2)
    s.send(0, 999901); s.step(); assert len([x for x in s.log if x[1] != 'free']) == 1
    print('PASS no change or movement in battle, during another change, or to the same character')
    # Missing people.
    s = Sim(path); s.run(5.05); s.send(.3, 7); s.step(); del s.party[1]; s.run(.2); assert s.status() == ([0, 2, 3], 0, 1)
    s.send(.3, 7); s.step(); s.send(0, 999901); s.step(); s.send(0, 999906); s.step(); assert not [x for x in s.log if x[0] > 5.3 and x[1] != 'free']
    s.party[1] = [1., 2., 3.]; s.run(.2); s.send(.3, 7); s.step(); assert s.held == {1}
    player, s.player = s.player, None; s.run(3); assert not s.held; s.player = player; s.run(1.2); a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a and s.status()[1] == 0
    print('PASS a missing companion or player pauses commands, and both recover')
    s = Sim(path); s.run(5.05); s.send(0, 1000001); s.step(); s.send(0, 999919); s.step(); a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a and s.status() == ([0, 1, 2, 3], 0, 1)
    print('PASS unknown commands do not stop the loop')
    fights(path)
if __name__ == '__main__': main(sys.argv[1])
