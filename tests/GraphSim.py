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

SAVES = (0, 1, 3, 2) # the save's numbers to player numbers: they swap Ignis and Prompto
NAMES = ['SAVE_PLAYER_' + x for x in ('NOCTIS', 'GLADIOLUS', 'IGNIS', 'PROMPTO')]
class Sim:
    def __init__(self, path, request_works=True):
        self.stay, self.bound, self.fixed = set(), set(), set() # may not catch up, bound, attached to a spot
        self.nodes = {}
        for e in ET.parse(path).getroot().find('objects'):
            self.nodes[int(e.get('objectIndex'))] = e
        self.kind = {i: e.get('type').split('.')[-1] for i, e in self.nodes.items()}
        self.links = collections.defaultdict(list)
        for i, e in self.nodes.items():
            if i < 1155: continue
            ports = e.find('refInPorts_')
            for pin in ports if ports is not None else ():
                for r in pin.findall('./connections_/reference'):
                    self.links[i, 'refInPorts_.' + pin.tag].append((int(r.get('objectIndex')), r.get('relativePath')))
            for pin in e:
                for r in pin.findall('./connections_/reference'):
                    self.links[i, pin.tag].append((int(r.get('objectIndex')), r.get('relativePath')))
        self.slots = {i: (0., 0., 0., 0.) for i, k in self.kind.items() if k == 'SequenceVariableVector' and i >= 1155}
        self.closed = {i: self.text(i, 'closed_') == 'True' for i, k in self.kind.items() if k == 'SequenceActionGate' and i >= 1155}
        self.party = {k: [100. + 10 * k, 73., 200. + 10 * k] for k in range(4)}; self.listed = {0, 1, 2, 3}; self.answers = self.creates = True; self.releases = None # who stands in the world, and who is on the game's party list
        self.player = 0; self.battle = False; self.pending = False; self.changing = False; self.seen = set(); self.locked = False; self.current = 0; self.request_works = request_works; self.saving = True; self.world = 'LUCHIL_'; self.dark = False; self.land = 8.; self.ground = 0.; self.weight = True # land: seconds until it is there, or None. ground: from when on there is any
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
        if k == 'SequenceVariableActorObject':
            n = {'ACTOR_PC_WITHOUT_VEHICLE': self.player, 'ACTOR_GLADIOLUS': 1, 'ACTOR_PROMPTO': 2, 'ACTOR_IGNIS': 3}[self.text(i, 'kind_')]; return n if n in self.party or n == self.player else None
        assert k == 'SequenceActionGetPartyMembers', k
        n = MEMBERS.index(pin); return n if n in self.party else None
    def value(self, i, pin):
        k = self.kind[i]
        if k == 'SequenceVariableVector': return self.slots[i]
        if k == 'SequenceConstVector': return tuple(float(x) for x in self.text(i, 'value_').split(','))
        if k == 'SequenceConstFloat': return float(self.text(i, 'value_'))
        if k == 'SequenceVariableInt': return int(self.text(i, 'value_'))
        if k == 'SequenceVariableFixid': return self.nodes[i].findtext('data_/prefix_') + self.nodes[i].findtext('data_/value_')
        if k == 'SequenceConversionVectorToFloat': return self.value(*self.one(i, 'v_'))['x_ y_ z_ w_'.split().index(pin)]
        if k == 'SequenceConversionFloatToVector': return tuple(self.value(*self.one(i, a)) for a in ('x_', 'y_', 'z_', 'w_'))
        if k == 'SequenceOperatorCalculateVector':
            assert self.text(i, 'operatorType_') == 'BV_OPERATOR_ADD'
            return tuple(a + b for a, b in zip(self.value(*self.one(i, 'dynamicVarInputPin1_')), self.value(*self.one(i, 'dynamicVarInputPin2_'))))
        if k == 'SequenceVariableActorVector':
            who = self.actor(*self.one(i, 'inValue_'))
            if who is None: return (0., 0., 0., 0.)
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
    # The game's own switch, as read from entities_.player_change in its script.
    def event(self, i):
        heard = self.nodes[519]; own = self.nodes[i]
        assert own.find('eventId_').get('fixid') == heard.find('eventId_').get('fixid') == '17144314'
        for n in range(3): # same names and types on both sides, and each argument tied to its own pin
            a, b = own.find('arguments_/Arg%d' % n), heard.find('arguments_/Arg%d' % n); assert a.get('type') == b.get('type')
            assert a.find('pDependencyPin_').get('objectIndex') == str(i) and a.find('pDependencyPin_').get('relativePath') == 'refInPorts_.arg%d_' % n
        who, how, camera = [self.value(*self.one(i, 'refInPorts_.arg%d_' % n)) for n in range(3)]
        assert how == 2 and camera == 'CONTROL_SEQUENCE_PLAYER_CHANGE_NORMAL' and int(own.findtext('arguments_/Arg0/value_')) == who
        self.log.append((self.now, 'event', who))
        if who in (1, 3): assert 'PLAYER_CHANGE_TUTORIAL_' + 'GPI'[who - 1] in self.seen, 'the tips would pause the game'
        if who == self.current: return
        assert self.locked == (who != 0), 'the game would put Noctis back'
        self.changing = True
        def done(): self.player = self.current = who; self.changing = False
        self.later(3, done)
    def enter(self, i, pin):
        self.steps += 1; assert self.steps < 2000, 'endless loop inside one update'
        k = self.kind[i]
        if k == 'SequenceActionSetVariableWithProperty':
            to, at = self.one(i, 'varSet_'); assert at == 'set_'; self.slots[to] = self.value(*self.one(i, 'varGet_')); self.fire(i, 'out_')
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
        elif k == 'SequenceActionControlIfGameFlagFixId':
            assert self.text(i, 'label_') == 'PLAYER_CHANGE_CHANGING' and self.text(i, 'operater_') == 'EQUAL' and self.text(i, 'value_') == '0'
            self.fire(i, 'false_' if self.changing else 'true_')
        elif k == 'SequenceRemoteEventRequest' and self.nodes[i].find('eventId_').text.startswith('SQ_G_UELT_BIND'): self.log.append((self.now, 'park', self.text(i, 'eventId_')))
        elif k == 'SequenceRemoteEventRequest': self.event(i)
        elif k == 'SequenceActionAIBuddyStatusChange':
            who = self.actor(*self.one(i, 'actorPin_')); assert pin == 'inPin_' and self.text(i, 'targetBuddy_')[11:12] == 'NGPI'[who] and who != self.player; (self.stay.add if self.text(i, 'boolValue_') == 'True' else self.stay.discard)(who); self.fire(i, 'outPin_')
        elif k == 'SequenceActionActorBind':
            who = self.actor(*self.one(i, 'actor_')); assert who != self.player; {'bind_': self.bound.add, 'unBind_': self.bound.discard}[pin](who); self.fire(i, 'out_')
        elif k == 'SequenceActionActorAttach':
            who = self.actor(*self.one(i, 'self_')); assert pin == 'in_' and who not in self.bound and who != self.player and not self.links[i, 'base_']; self.fixed.discard(who); self.fire(i, 'out_')
        elif k == 'SequenceActionSetPlayerChange':
            assert pin == 'inPin_' and self.text(i, 'layer_') == 'PLAYER_CHANGE_LAYER_LEVEL'; self.locked = self.text(i, 'isEnable_') != 'True'; self.fire(i, 'outPin_')
        elif k == 'SequenceActionControlSetGameFlagFixId':
            assert self.text(i, 'value_') == '1'; label = self.nodes[i].find('label_'); self.seen.add(label.text)
            assert any(e.findtext('label_') == label.text and e.find('label_').get('fixid') == label.get('fixid') for n, e in self.nodes.items() if n < 1155 and e.find('label_') is not None), 'unknown flag'
            self.fire(i, 'out_')
        elif k == 'SequenceActionChangePlayer':
            if (i, 'newPlayer_') in self.links and self.links[i, 'newPlayer_']: self.change(self.actor(*self.one(i, 'newPlayer_')), 'direct', .5)
            else: assert [self.nodes[i].find('playerBankNumber_').get('value')] == self.first; self.change(SAVES[int(self.first[0])], 'lead', .5)
            self.fire(i, 'out_')
        elif k == 'SequenceActionChangeParty' and self.links[i, 'started_']: # to play someone else
            four = [self.nodes[i].find('partySaveBankNumber%d_' % n) for n in range(1, 5)]
            assert all(NAMES[int(x.get('value'))] == x.text for x in four) and sorted(x.get('value') for x in four) == list('0123'), 'someone would leave the party'
            assert set(self.party) == {0, 1, 2, 3} and not self.battle and not self.changing
            self.first = [four[0].get('value')]; self.log.append((self.now, 'group', SAVES[int(self.first[0])])); self.listed = {0, 1, 2, 3}; self.fire(i, 'started_')
        elif k == AI:
            who = self.actor(*self.one(i, 'actor_'))
            if pin == 'in_': self.held.add(who); self.log.append((self.now, 'hold', who))
            else: self.held.discard(who); self.log.append((self.now, 'free', who))
        elif k in MOVES:
            if pin == 'stop_': return
            turn = k == MOVES[1]
            who = self.actor(*self.one(i, 'inValueOwner_' if turn else 'inValue_')); to = self.value(*self.one(i, 'inValueTarget_' if turn else 'vector_'))
            assert who != self.player, 'moved the character the player controls'
            assert who in self.party, 'moved a missing companion'
            self.log.append((self.now, 'turn' if turn else 'move', who, tuple(round(b - a, 3) for a, b in zip(self.party[who], to))))
        elif k == 'SequenceActionActorSetTransform':
            assert pin == 'in_'; who = self.actor(*self.one(i, 'actor_')); to = self.value(*self.one(i, 'position_'))
            if self.links[i, 'rotation_']: # a companion, by itself
                self.value(*self.one(i, 'rotation_')); assert who != self.player and who in self.party, 'placed the wrong character'; kind = 'place'
            else: # the trip to a friend
                assert (self.dark or who != self.player or self.text(i, 'isUseRayCheck_') == 'True') and not self.saving, 'left before the screen was dark and saving was off'; kind = 'go'
                if self.links[i, 'positionOffset_']: to = tuple(a + b for a, b in zip(to, self.value(*self.one(i, 'positionOffset_'))))
            if kind == 'go' and who == self.player: assert not self.weight, 'the player would fall'
            if kind == 'go' and self.text(i, 'isUseRayCheck_') == 'True': kind = 'down'; assert self.text(i, 'isForceCreateActor_EvenRayCheckNG_') == 'False'
            if kind == 'down' and self.now < self.ground: pass # it leaves the player alone
            elif who in self.bound | self.fixed: pass
            elif who in self.party: self.party[who] = list(to[:3]); self.log.append((self.now, kind, who, to[:3]))
            self.fire(i, 'out_')
        elif k == 'SequenceActionSetAreaReStart':
            assert self.dark and not self.saving and self.text(i, 'isSetNewGame_') == self.text(i, 'isSetNewGamePlus_') == 'False'
            self.value(*self.one(i, 'valueRestartRotation_')); self.log.append((self.now, 'load', self.value(*self.one(i, 'valueRestartPosition_'))[:3]))
        elif k == 'SequenceActionActorSetGravity': self.weight = self.text(i, 'gravityEnabled_') == 'True'; assert self.actor(*self.one(i, 'actor_')) == self.player; self.fire(i, 'out_')
        elif k == 'SequenceActionWaitTerrainLoading':
            assert pin == 'in_' and self.text(i, 'waitPackages_') == 'True'
            if self.land is not None: self.later(self.land, lambda: self.fire(i, 'finished_'))
        elif k == 'SequenceActionChangeParty':
            assert pin == 'in_' and not self.battle and not self.changing and self.text(i, 'isSpecifyParty_') == 'True' and self.text(i, 'isSpecifyGuestParty_') == 'False'
            # The game's save slots, as its own scripts write them: Ignis is 2 and Prompto 3, unlike the player numbers.
            slots = {('0', 'SAVE_PLAYER_NOCTIS'): 0, ('1', 'SAVE_PLAYER_GLADIOLUS'): 1, ('2', 'SAVE_PLAYER_IGNIS'): 3, ('3', 'SAVE_PLAYER_PROMPTO'): 2, ('-1', 'SAVE_PLAYER_NONE'): None}
            who = [slots[e.get('value'), e.text] for e in (self.nodes[i].find('partySaveBankNumber%d_' % n) for n in range(1, 5))]; who = [w for w in who if w is not None]
            assert who[0] == 0 and self.player in who, 'nobody left to play'
            self.log.append((self.now, 'party', tuple(sorted(who)))); self.releases = self.text(i, 'toReleasePartyOverride_') == 'True'; self.listed = set(who)
            if self.creates: self.party = {**{w: [250. + w, 80., 190.] for w in who}, **self.party} # the bodies of the others stay, as in FFXV
        elif k == 'SequenceActionCheckParty':
            assert pin == 'inPin_'
            if not self.answers: return
            here = [self.listed & {w} != set() for w in (0, 1, 3, 2)] + [False] * 5; ok = True # by save slot
            for n, there in enumerate(here):
                want = self.text(i, 'member%dCheckType_' % n); ok &= want == 'CHECK_TYPE_ANY' or there == (want == 'CHECK_TYPE_EXIST')
                if there: self.fire(i, 'member%dExistPin_' % n)
            self.fire(i, 'conditionTruePin_' if ok else 'conditionFalsePin_')
        elif k == 'SequenceActionActorDelete':
            who = self.actor(*self.one(i, 'actor_')); assert pin == 'in_' and who and who != self.player and who not in self.listed; self.log.append((self.now, 'delete', who)); del self.party[who]
        elif k == 'SequenceActionGetWorldMapType': assert pin == 'in_'; self.fire(i, self.world)
        elif k == 'SequenceActionForbidAutoSave':
            assert self.text(i, 'notForbidSaveAnyWhere_') == self.text(i, 'onlyForbidReturnCamp_') == 'False'; self.saving = {'forbid_': False, 'permit_': True}[pin]; self.fire(i, 'out_')
        elif k == 'SequenceActionColorFadeOut': self.dark = True; self.fire(i, 'out_')
        elif k == 'SequenceActionColorFadeIn': self.dark = False; self.fire(i, 'out_')
        else: raise AssertionError('unexpected action ' + k)
    # ---- the DLL's view
    def tagged(self, tag):
        found = [(int(v[3] - tag) % 10000, v[:3], v[3] - tag >= 10000) for v in self.slots.values() if v[3] - tag in ((0, 1, 10000, 10001) if tag == OWN else (0, 1))]
        assert len(found) == 1, (tag, found); return found[0]
    def send(self, x, y, z=0.):
        phase = self.tagged(INBOX)[0]; at = [i for i, v in self.slots.items() if v[3] == INBOX + phase]; assert len(at) == 1 and self.slots[at[0]][:3] == (0, IDLE, 0)
        self.slots[at[0]] = (float(x), float(y), float(z), float(INBOX + phase))
    def status(self):
        phase, (features, party, who), _ = self.tagged(STATUS); assert features == 2811 + (256 if self.world == 'LUCHIL_' else 0), features
        for tag in (POS, OWN, ROT, FACING, ECHO, INBOX): assert self.tagged(tag)[0] == phase, 'vectors out of step'
        who = int(who); played = [k for k in range(4) if who >> k & 1]
        self.list = [k for k in range(4) if int(party) >> k + 4 & 1]
        return [k for k in range(4) if int(party) >> k & 1], played[0] if played else None, (who >> 4) - 1
    def since(self, t): return [x[1:] for x in self.log if x[0] > t]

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
    # Placing a companion at a spot far away.
    for lane in range(1, 4):
        s = Sim(path); s.run(5.05); s.send(0, 999910 + lane); s.step(); t = s.now
        s.send(21930.5, 1020000 + 73.0625, -13750.25); s.step()
        assert [x for x in s.since(t) if x[0] not in ('free', 'hold')] == [('place', lane, (21930.5, 73.0625, -13750.25))] and s.held == {lane}
        s.battle = True; s.send(1, 1020073); s.step(); assert s.party[lane][0] == 21930.5; s.battle = False
    print('PASS the place command moves only the chosen companion, to the exact spot, and never in battle')
    # Changing lane or player while the companion is held.
    s = Sim(path); s.run(5.05); s.send(.3, 7); s.step(); assert s.held == {1}
    s.send(0, 999912); s.step(); assert not s.held; s.step(); assert s.status()[2] == 2
    s.send(.3, 7); s.step(); s.send(0, 999902); s.step(); assert not s.held, 'the new player was still held'
    s.run(2); assert s.status()[1] == 2; print('PASS a held companion is let go before a lane or player change')
    # The game ignores the request: the direct change still works.
    s = Sim(path, request_works=False); s.run(5.05); s.send(0, 999903); s.run(3); assert s.status()[1] == 0
    s.send(0, 999908); s.run(1); assert s.status()[1] == 3 and ('direct', 3) in s.since(0); print('PASS direct change when the request is ignored')
    # The game's own switch, through its script event.
    s = Sim(path, request_works=False); s.run(5.05)
    for k in (1, 3, 2, 0):
        t = s.now; s.send(0, 999915 + k); s.step(); s.send(0, 999915 + (k + 1) % 4); s.step(); assert s.since(t) and [x for x in s.since(t) if x[0] != 'free'] == [('event', k)]
        s.run(3); assert s.status()[1] == k
    for k in (2, 0, 1): t = s.now; s.send(0, 999920 + k); s.step(); assert [x for x in s.since(t) if x[0] != 'free'] == [('direct', k), ('event', k)]; s.run(4); assert s.status()[1] == k and s.locked == (k != 0)
    s.send(0, 999915); s.run(4); s.battle = True; t = s.now; s.send(0, 999916); s.step(); s.battle = False; del s.party[1]; s.send(0, 999916); s.step(); s.send(0, 999915); s.step(); s.send(0, 999921); s.step(); s.send(0, 999920); s.step()
    assert not [x for x in s.since(t) if x[0] != 'free']; print("PASS the event starts the game's own switch once, never in battle, during a switch or for someone missing")
    # The party change: all four stay, and the new character leads.
    s = Sim(path); s.run(5.05)
    for k in (1, 3, 2, 0):
        t = s.now; s.send(0, 999930 + k); s.step(); s.send(0, 999930 + (k + 1) % 4); s.step(); assert [x for x in s.since(t) if x[0] != 'free'] == [('group', k), ('lead', k)], s.since(t)
        s.run(2); assert s.status()[:2] == ([0, 1, 2, 3], k) and s.locked == (k != 0)
    t = s.now; s.battle = True; s.send(0, 999931); s.step(); s.battle = False; del s.party[2]; s.send(0, 999931); s.step(); s.send(0, 999932); s.step()
    assert not [x for x in s.since(t) if x[0] != 'free']; print('PASS the party change keeps all four, and never runs in battle or without a full party')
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
    # Going to a friend: the whole party is put there, once, in the dark and with saving off.
    base = 1060000; act = lambda s, t=0: [x[1:] for x in s.log if x[0] >= t and x[1] != 'free']
    for height in (-1000., 73.25, 1200.):
        s = Sim(path); s.ground = 25.; s.run(5.05); spot = (21930.5, height, 13750.25); s.send(spot[0], base + height, spot[2]); s.step(); assert s.dark and not s.saving
        s.send(5, base + 9, 5); s.step(); s.run(2); assert act(s) == [('go', 0, spot)] and not s.weight; a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a and s.dark
        s.run(25); got = act(s); assert got[1:] and set(got[1:]) == {('down', 0, spot)} and not s.weight and s.dark # on the ground, and waiting for the DLL
        t = s.now; s.send(0, 999927); s.step(); around = [('go', k, (spot[0] + x, height, spot[2] + z)) for k, x, z in ((3, 0, -1), (2, 0, 1), (1, -1, 0))]
        assert [x for x in act(s, t) if x[0] == 'go'] == around and s.weight and not s.dark and not s.saving; s.run(4); n = len(act(s)); s.run(10); assert len(act(s)) == n
        s.send(1, base + 10, 1); s.step(); s.run(20); assert len(act(s)) == n; s.run(45); s.send(1, base + 10, 1); s.step(); s.run(3); assert len(act(s)) == n + 1 and s.dark
    for land in (8., None): # no ground at all
        s = Sim(path); s.land = land; s.ground = 1e9; s.run(5.05); s.send(1, base + 10, 1); s.step(); s.run(85); assert s.dark and not s.weight; s.run(6); assert not s.dark and s.weight and not s.saving, 'without land the screen stays dark'
    s = Sim(path); s.run(5.05); s.send(21930.5, 1100073.25, 13750.25); s.step(); s.run(2); assert act(s) == [('load', (21930.5, 73.25, 13750.25))] and s.dark; s.run(20); s.send(0, 999927); s.step(); assert not s.dark and not s.saving and len(act(s)) == 1; s.run(90); assert len(act(s)) == 1
    s = Sim(path); s.run(5.05); s.send(21930.5, 1100073.25, 13750.25); s.step(); s.run(95); assert not s.dark and not s.saving and len(act(s)) == 1
    s = Sim(path); s.run(5.05); s.send(0, 999927); s.step(); assert act(s) == [] and not s.dark # after the script itself was loaded anew
    for state in ('battle', 'changing'): s = Sim(path); s.run(5.05); setattr(s, state, True); s.send(1, base + 10, 1); s.step(); s.run(2); assert s.saving and not s.dark and not [x for x in s.log if x[1] == 'go']
    print('PASS going to a friend: exact spot, held up until there is ground, the party around the player, once, saving off, never in battle or during a switch, and the screen returns if no land comes')
    s = Sim(path); s.run(5.05); s.send(0, 999925); s.step(); assert not s.saving; s.send(0, 999926); s.step(); assert s.saving
    print('PASS saving is blocked and allowed on request')
    class Away(Sim):
        def __init__(self, path): super().__init__(path); self.world = 'ALTISSIA_'
    s = Away(path); s.run(5.05); assert s.status() == ([0, 1, 2, 3], 0, 1); s.run(1); s.status()
    print('PASS the status says whether this player is on the main map')
    # Setting the party: every set, by the right names, and back again.
    s = Sim(path); s.run(5.35); stay = [0, 1, 2, 3]; assert s.status()[0] == s.list == stay
    for mask in (13, 15, 1, 3, 5, 7, 9, 11, 15):
        for other in (0, 1):
            t = s.now; s.send(0, 999940 + mask - other); s.step(); s.run(.3); want = [k for k in range(4) if mask >> k & 1]
            assert [x for x in s.since(t) if x[0] == 'party'] == [('party', tuple(want))], mask; assert s.releases == bool(other); assert s.status() == (stay, 0, 1) and s.list == want, (s.status(), s.list)
    for who in (1, 2, 3): s.send(0, 999956 + who); s.step()
    assert s.status()[0] == stay, 'took away somebody who is in the party'
    s.send(0, 999941); s.step()
    for who in (1, 2, 3): s.send(0, 999956 + who); s.step(); s.run(.3); assert s.status()[0] == [0, *range(who + 1, 4)] and s.list == [0]
    s.send(0, 999955); s.step(); s.run(.3); assert s.status()[0] == s.list == stay
    s.run(3.5); near = lambda w: abs(s.party[w][0] - s.party[0][0]) < 2 and abs(s.party[w][2] - s.party[0][2]) < 2 and s.party[w][1] == s.party[0][1]
    placed = [x[1] for x in s.since(t) if x[0] == 'place']; assert sorted(placed) == [1, 2, 3] and all(near(w) for w in (1, 2, 3)), 'whoever comes back is not beside the player'
    s.party[2] = [300., 73., 200.]; s.send(0, 999953); s.step(); s.send(0, 999955); s.step(); s.run(4); assert s.party[2][0] == 300., 'moved somebody who was already standing there'
    s.answers = False; s.run(.3); s.status(); assert s.list == []; a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a, 'no answer about the party stops the loop'; s.answers = True; s.run(.3)
    s.send(.3, 7); s.step(); assert s.held == {1}, 'the companion does not follow after he came back'
    s.send(0, 999906); s.step(); s.run(2); assert s.status()[1] == 1; t = s.now
    for mask in (1, 13, 5, 9): s.send(0, 999940 + mask); s.step()
    s.battle = True; s.send(0, 999943); s.step(); s.battle = False; s.changing = True; s.send(0, 999943); s.step(); s.changing = False
    assert not [x for x in s.since(t) if x[0] == 'party']; s.send(0, 999943); s.step(); s.run(.3); s.status(); assert s.list == [0, 1]
    t = s.now; s.battle = True; s.send(0, 999958); s.step(); s.battle = False; s.run(.2); assert not [x for x in s.since(t) if x[0] == 'delete']
    print('PASS the party list can be emptied and filled, bodies leave only after that, whoever comes back stands beside the player, never in battle, during a switch or without the character being played')
    # Chapter 13 ties the companions to a spot. Untied, he stands beside the player. Never the character being played, and nobody who is not in the party.
    for who in (1, 2, 3):
        s = Sim(path); s.run(5.35); s.party[who] = [900., 5., 900.]; s.stay, s.bound, s.fixed = {1, 2, 3}, {1, 2, 3}, {1, 2, 3}
        s.send(0, 999941); s.step(); s.send(0, 999933 + who); s.step(); s.run(3.5); assert who in s.bound, 'untied somebody outside the party'
        s.send(0, 999941 + (1 << who)); s.step(); s.run(4); assert s.party[who][0] == 900.; s.battle = True; s.send(0, 999933 + who); s.step(); s.battle = False; assert who in s.bound
        s.send(0, 999933 + who); s.step(); s.run(4); assert s.stay == s.bound == s.fixed == {1, 2, 3} - {who} and abs(s.party[who][0] - s.party[0][0]) < 2 and abs(s.party[who][2] - s.party[0][2]) < 2, (who, s.party)
        t = s.now; s.send(0, 999937); s.step(); s.send(0, 999938); s.step(); assert [x for x in s.since(t) if x[0] == 'park'] == [('park', 'SQ_G_UELT_BINDPALS'), ('park', 'SQ_G_UELT_BINDPROMPTO')]
    s = Sim(path); s.run(5.35); s.send(0, 999939); s.step(); assert s.stay == s.bound == {1}; s.send(0, 999934); s.step(); assert not s.stay | s.bound
    print('PASS whoever a chapter has tied to a spot is untied and placed beside the player')
    s = Sim(path); s.run(5.05); s.send(0, 999950); s.step(); s.send(0, 999919); s.step(); s.send(0, 999924); s.step(); a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a and s.status() == ([0, 1, 2, 3], 0, 1)
    print('PASS unknown commands do not stop the loop')
if __name__ == '__main__': main(sys.argv[1])
