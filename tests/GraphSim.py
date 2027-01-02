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
FIGHT, PLACE, SPOT, COMMAND, TEAM, AIM = 7121521, 7221637, 7321843, 7331957, 7441871, 7551233; CLOCK, HANDS = 7823117, 7923119; BIG = 1 << 24
VARIABLES = {'SequenceVariableInt': 0, 'SequenceVariableVector': (0., 0., 0., 0.), 'SequenceVariableFloat': 0., 'SequenceVariableObject': None, 'SequenceVariableFixid': None, 'SequenceVariableString': None}

SAVES = (0, 1, 3, 2) # the save's numbers to player numbers: they swap Ignis and Prompto
NAMES = ['SAVE_PLAYER_' + x for x in ('NOCTIS', 'GLADIOLUS', 'IGNIS', 'PROMPTO')]
class Other(int): """A whole number of the kind days_ gives. Only an int variable takes it."""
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
        self.slots = {i: VARIABLES[k] for i, k in self.kind.items() if k in VARIABLES and i >= 1155}
        for i, k in self.kind.items(): # a fixid variable can start with a value of its own
            if k == 'SequenceVariableFixid' and i in self.slots and self.nodes[i].findtext('data_/prefix_'): self.slots[i] = self.nodes[i].findtext('data_/prefix_') + self.nodes[i].findtext('data_/value_')
        self.enemies = {}; self.targets = {}; self.motion = BIG + 77; self.ordinary = []; self.picked = None; self.area = None; self.joins = 0; self.used = []; self.lists = collections.defaultdict(list); self.loads = self.scenes = True; self.numbers = {}; self.rewards = []; self.health = [700., 500., 200., 400.]   # number: [health, highest, position]; False: the game cannot create one
        self.slots.update({i: int(self.text(i, 'value_')) for i, k in self.kind.items() if k == 'SequenceVariableInt' and i in self.slots})
        self.day = 3.40625; self.speed = 32.; self.dayAt = 0.  # the game's clock in days, game seconds a second, and when that was
        self.ids = {}; self.closed = {i: self.text(i, 'closed_') == 'True' for i, k in self.kind.items() if k == 'SequenceActionGate' and i >= 1155}
        self.read = {}; self.created = None
        self.party = {k: [100. + 10 * k, 73., 200. + 10 * k] for k in range(4)}; self.listed = {0, 1, 2, 3}; self.answers = self.creates = True; self.releases = None # who stands in the world, and who is on the game's party list
        self.player = 0; self.battle = False; self.pending = False; self.changing = False; self.seen = set(); self.locked = False; self.current = 0; self.request_works = request_works; self.saving = True; self.world = 'LUCHIL_'; self.scene = False; self.dark = False; self.land = 8.; self.ground = 0.; self.weight = True # land: seconds until it is there, or None. ground: from when on there is any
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
    def clock(self): # as far as the game's code shows: setting moves it within the day, or on to the next one
        self.day += (self.now - self.dayAt) * self.speed / 86400; self.dayAt = self.now; return self.day
    # ---- values
    def actor(self, i, pin):
        k = self.kind[i]
        if k == 'SequenceVariableActorObject':
            if self.text(i, 'kind_') == 'ACTOR_TARGET': return self.targets.get(self.actor(*self.one(i, 'inValue_')))
            n = {'ACTOR_PC_WITHOUT_VEHICLE': self.player, 'ACTOR_GLADIOLUS': 1, 'ACTOR_PROMPTO': 2, 'ACTOR_IGNIS': 3}[self.text(i, 'kind_')]; return n if n in self.party or n == self.player else None
        if k == 'SequenceVariableGetInList': return self.picked
        if k == 'SequenceVariableObject': return self.slots[i] if self.slots[i] in self.enemies else None
        if k in ('SequenceActionActorCreate', 'SequenceActionSCActorCreate', 'SequenceActionActorCloneCreate'): return self.created
        assert k == 'SequenceActionGetPartyMembers', k
        n = MEMBERS.index(pin); return n if n in self.party else None
    def value(self, i, pin):
        k = self.kind[i]
        if k in VARIABLES: return self.actor(i, pin) if k == 'SequenceVariableObject' else self.slots[i]
        if k in ('SequenceActionActorCreate', 'SequenceActionSCActorCreate'): return self.created
        if k in ('SequenceActionActorCloneCreate', 'SequenceVariableGetInList'): return self.actor(i, pin)
        if k == 'SequenceOperatorSwitchValueIntToString':
            v = self.value(*self.one(i, 'inputValuePin_')); return next((self.text(i, 'resultValue%d_' % n) for n in range(1, 12) if int(self.text(i, 'condition%d_' % n)) == v), '')
        if k == 'SequenceVariableWorldTimer': return {'hourFloat_': self.clock() % 1 * 24, 'days_': Other(self.clock())}[pin]
        if k == 'SequenceOperatorAdd': return self.value(*self.one(i, 'in1_')) + self.value(*self.one(i, 'in2_'))
        if k == 'SequenceActionActorGetStatusInt': return self.read[i]
        if k == 'SequenceConversionIntToFloat': v = self.value(*self.one(i, 'v_')); return 0. if isinstance(v, Other) else float(v)
        if k == 'SequenceConversionFloatToInt': return int(self.value(*self.one(i, 'v_')))
        if k == 'SequenceOperatorSubtract': return self.value(*self.one(i, 'in1_')) - self.value(*self.one(i, 'in2_'))
        if k == 'SequenceConstVector': return tuple(float(x) for x in self.text(i, 'value_').split(','))
        if k == 'SequenceConstFixid': return self.text(i, 'data_/value_')
        if k == 'SequenceConstInt': return int(self.text(i, 'value_'))
        if k == 'SequenceOperatorCalculateInt': assert self.text(i, 'operatorType_') == 'BI_OPERATOR_ADD'; return self.value(*self.one(i, 'dynamicVarInputPin2_')) + self.value(*self.one(i, 'dynamicVarInputPin3_'))
        if k in ('SequenceOperatorIntFixidToInt', 'SequenceOperatorIntFixidToFixid'): return self.value(*self.one(i, 'in_'))
        if k == 'SequenceActionActorGetLastPlayMotionId': return self.read[i]
        if k == 'SequenceConstFloat': return float(self.text(i, 'value_'))
        if k == 'SequenceConversionVectorToFloat': return self.value(*self.one(i, 'v_'))['x_ y_ z_ w_'.split().index(pin)]
        if k == 'SequenceConversionFloatToVector': return tuple(self.value(*self.one(i, a)) for a in ('x_', 'y_', 'z_', 'w_'))
        if k == 'SequenceOperatorCalculateVector':
            assert self.text(i, 'operatorType_') == 'BV_OPERATOR_ADD'
            return tuple(a + b for a, b in zip(self.value(*self.one(i, 'dynamicVarInputPin1_')), self.value(*self.one(i, 'dynamicVarInputPin2_'))))
        if k == 'SequenceVariableActorVector':
            who = self.actor(*self.one(i, 'inValue_'))
            if who is None: return (0., 0., 0., 0.)
            if who in self.enemies: return (0., 30., 0., 0.) if self.text(i, 'kind_') == 'ROTATION_DEGREE' else (*self.enemies[who][2], 0.)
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
        self.changing = True
        def done(): self.player = self.current = who; self.changing = False
        self.later(3, done)
    def enter(self, i, pin):
        self.steps += 1; assert self.steps < 2000, 'endless loop inside one update'
        k = self.kind[i]
        if k == 'SequenceActionSetVariableWithProperty':
            to, at = self.one(i, 'varSet_'); new = self.value(*self.one(i, 'varGet_'))
            if self.kind[to] == 'SequenceVariableWorldTimer':
                assert at == 'setting_' and self.text(i, 'type_') == 'SVT_FLOAT' and 0 <= new < 1; day = int(self.clock()); passing = self.text(to, 'passingDay_') == 'True'
                assert self.text(to, 'passingDay2_') == self.text(to, 'passingDay_') and self.text(to, 'instantUpdate2_') == 'True'
                self.day = day + new + (passing and self.day % 1 > new); self.log.append((self.now, 'clock', round(new, 4)))
            elif at == 'addElement_': self.lists[to].append(new)
            else: assert at == 'set_' and to in self.slots, ('write to a node that keeps no value', self.kind[to]); self.slots[to] = int(new) if self.kind[to] == 'SequenceVariableInt' else new
            self.fire(i, 'out_')
        elif k == 'SequenceVariableListDelete2': self.lists[self.one(i, 'list_')[0]].clear(); self.fire(i, 'out_')
        elif k == 'SequenceActionActorSetTransform' and (self.links.get((i, 'rotation_')) or not self.links.get((i, 'position_'))):
            assert pin == 'in_'; who = self.actor(*self.one(i, 'actor_'))
            if (i, 'position_') in self.links or who not in self.enemies:
                to = self.value(*self.one(i, 'position_')); self.value(*self.one(i, 'rotation_'))
                if who in self.enemies: self.enemies[who][2] = list(to[:3]); self.log.append((self.now, 'put', who, to[:3])); return
                assert who != self.player and who in self.party, 'placed the wrong character'
                self.party[who] = list(to[:3]); self.log.append((self.now, 'place', who, to[:3])); return
            assert who == self.actor(*self.one(i, 'targetActorPin_'))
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
        elif k == 'SequenceActionSetWorldTimerSpeed':
            assert pin in ('start_', 'stop_'); self.clock(); self.speed = 0. if pin == 'stop_' else self.value(*self.one(i, 'speedPin_')) if (i, 'speedPin_') in self.links else float(self.text(i, 'speed_')); self.log.append((self.now, 'speed', self.speed))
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
            assert who in self.party or who in self.enemies, 'moved a missing companion'
            at = self.party[who] if who in self.party else self.enemies[who][2]
            self.log.append((self.now, 'turn' if turn else 'move', who, tuple(round(b - a, 3) for a, b in zip(at, to))))
        elif k == 'SequenceActionActorSetTransform':
            assert pin == 'in_'; who = self.actor(*self.one(i, 'actor_')); to = self.value(*self.one(i, 'position_'))
            # the trip to a friend
            assert (self.dark or who != self.player or self.text(i, 'isUseRayCheck_') == 'True') and not self.saving, 'left before the screen was dark and saving was off'; kind = 'go'
            if self.links[i, 'positionOffset_']: to = tuple(a + b for a, b in zip(to, self.value(*self.one(i, 'positionOffset_'))))
            if kind == 'go' and who == self.player: assert not self.weight, 'the player would fall'
            if kind == 'go' and self.text(i, 'isUseRayCheck_') == 'True': kind = 'down'; assert self.text(i, 'isForceCreateActor_EvenRayCheckNG_') == 'False'
            if kind == 'down' and self.now < self.ground: pass # it leaves the player alone
            elif who in self.bound | self.fixed: pass
            elif who in self.party: self.party[who] = list(to[:3]); self.log.append((self.now, kind, who, to[:3]))
            self.fire(i, 'out_')
        elif k == 'SequenceActionSave': assert pin == 'in_' and self.text(i, 'save_type_') == 'SAVE_TYPE_STAY' and self.actor(*self.one(i, 'actor_')) == self.player; self.log.append((self.now, 'save'))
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
        elif k == 'SequenceActionActorDelete' and self.actor(*self.one(i, 'actor_')) not in self.enemies:
            who = self.actor(*self.one(i, 'actor_')); assert pin == 'in_' and who and who != self.player and who not in self.listed; self.log.append((self.now, 'delete', who)); del self.party[who]
        elif k == 'SequenceActionGetLevelMode':
            assert pin == 'checkMode_' and self.text(i, 'blackLevelMode_') == 'BLM_EVENT'
            if not self.scene: self.fire(i, 'falsePin_')
        elif k == 'SequenceActionSetLevelModeNew': assert pin == 'disablePin_' and self.text(i, 'blackLevelMode_') == 'BLM_EVENT'; self.scene = False; self.log.append((self.now, 'shows'))
        elif k == 'SequenceActionSetSystemToggle': assert self.text(i, 'systemToggle_') == 'SYSTEM_TOGGLE_ITEM_MENU' and self.text(i, 'flag_') == 'True'; self.log.append((self.now, 'menu'))
        elif k == 'SequenceActionGetWorldMapType': assert pin == 'in_'; self.fire(i, self.world)
        elif k == 'SequenceActionForbidAutoSave':
            assert self.text(i, 'notForbidSaveAnyWhere_') == self.text(i, 'onlyForbidReturnCamp_') == 'False'; self.saving = {'forbid_': False, 'permit_': True}[pin]; self.fire(i, 'out_')
        elif k == 'SequenceActionColorFadeOut': self.dark = True; self.fire(i, 'out_')
        elif k == 'SequenceActionColorFadeIn': self.dark = False; self.fire(i, 'out_')
        elif k in ('SequenceActionActorCreate', 'SequenceActionSCActorCreate'):
            scene = 'SC' in k; crew = self.one(i, 'spawnSets_')[0] if scene else i
            if scene: assert self.kind[crew] == 'SequenceActionSCPersonalSetting' and self.text(i, 'roleSetType_') == 'ROLE_SET_TYPE_VS0'
            where = self.value(*self.one(i, 'position_'))[:3]; file = self.value(*self.one(crew, 'inCharEntryPath_')) if (crew, 'inCharEntryPath_') in self.links else self.text(crew, 'charaEntry_' if scene else 'CharaEntry_'); self.log.append((self.now, 'create' if scene else 'plain', file))
            def born():
                if not self.loads or scene and not self.scenes: self.fire(i, 'failed_'); return
                self.created = 'enemy%d' % next(self.count); self.enemies[self.created] = [1000, 1000, list(where)]; self.ids[self.created] = self.numbers.get(file, BIG + 1); self.fire(i, 'eachSpawned_' if scene else 'finished_')
            self.later(1.2, born)
        elif k == 'SequenceActionActorGetStatusInt':
            who = self.actor(*self.one(i, 'inValue_'))
            if isinstance(who, tuple): self.read[i] = who[self.text(i, 'kind_') == 'STATUS_HP']; self.fire(i, 'out_'); return
            if self.text(i, 'kind_') == 'STATUS_CHARACTER_ID': self.read[i] = self.ids[who]; self.fire(i, 'out_'); return
            assert who in self.enemies or who in self.party and self.text(i, 'kind_') == 'STATUS_HP'
            self.read[i] = self.enemies[who][['STATUS_HP', 'STATUS_HP_MAX'].index(self.text(i, 'kind_'))] if who in self.enemies else self.health[who]; self.fire(i, 'out_')
        elif k == 'SequenceActionActorSetStatusInt':
            assert self.text(i, 'kind_') == 'STATUS_HP'; self.enemies[self.actor(*self.one(i, 'inValue_'))][0] = self.value(*self.one(i, 'int_')); self.fire(i, 'out_')
        elif k == 'SequenceActionAISetForceTarget':
            if pin == 'inReset_': self.targets.pop(self.actor(*self.one(i, 'inActor_')), None); return
            assert pin == 'inSet_'; self.targets[self.actor(*self.one(i, 'inActor_'))] = to = self.actor(*self.one(i, 'inTargets_')); self.log.append((self.now, 'target', self.actor(*self.one(i, 'inActor_')), to))
        elif k == 'SequenceActionActorGetLastPlayMotionId': assert self.actor(*self.one(i, 'inActor_')) in self.enemies; self.read[i] = self.motion; self.fire(i, 'out_')
        elif k == 'SequenceActionActorPlayMotion': self.motion = self.value(*self.one(i, 'motionId_')); self.log.append((self.now, 'play', self.actor(*self.one(i, 'actor_')), self.motion - BIG)); self.fire(i, 'out_')
        elif k == 'SequenceActionGetBattleAreaSpawnList': assert self.text(i, 'isCheckBattleAreaInPlayer_') == 'True'; self.fire(i, 'createdList_' if self.ordinary else 'failedList_')
        elif k == 'SequenceVariableGetInList':
            n = self.value(*self.one(i, 'nodeIndex_')); self.picked = self.ordinary[n] if n < len(self.ordinary) else None; self.fire(i, 'success_' if self.picked else 'failure_')
        elif k == 'SequenceActionSetForceEncountGage': self.log.append((self.now, 'gauge', float(self.text(i, 'encountGage_'))))
        elif k == 'SequenceActionSetBattleAreaInfoClearAll': self.log.append((self.now, 'forget'))
        elif k == 'SequenceActionActorTeleport':
            who = self.actor(*self.one(i, 'actor_')); to = self.value(*self.one(i, 'position_')); turn = self.value(*self.one(i, 'rotation_'))
            assert who != self.player and who in self.party and turn[1] == 45. + who, 'moved the wrong character'
            self.log.append((self.now, 'place', who, tuple(round(b - a, 3) for a, b in zip(self.party[who], to))))
        elif k == 'SequenceActionSetBattleAreaCondition':
            assert self.value(*self.one(i, 'valueBattleAreaConditionFixid_')) == 'BA_DEFAULT' and self.value(*self.one(i, 'valueBattleAreaFixid_')) == self.used[-1]; self.fire(i, 'isChanged_' if self.area else 'isFailed_')
        elif 'DynamicBattleArea' in k:
            ident = self.slots[self.one(i, 'battleAreaFixidIn_')[0]]; assert not self.text(i, 'teritoryFixId_')
            if k.endswith('Delete'): self.area = None; self.fire(i, 'out_')
            elif k == 'SequenceActionSetDynamicBattleArea':
                there = self.area is not None
                if not there: assert ident in ('DYNAMIC_BATTLE_TEST_AREA', 'DYNAMIC_BATTLE_ROAD_AREA') and self.text(i, 'overwriteTeritoryHeight_') == '100'; self.used.append(ident); self.area = [tuple(self.enemies[self.actor(*self.one(i, 'dynamicBattleAreaObject_'))][2])]; self.log.append((self.now, 'area', self.area[0]))
                self.fire(i, 'failed_' if there else 'successed_')
            else:
                assert k == 'SequenceActionSetActorsInDynamicBattleArea'
                if self.joins > 0 or not self.area: self.joins -= 1; self.log.append((self.now, 'refused')); self.fire(i, 'failed_'); return
                (who,) = self.lists[self.one(i, 'actorListIn_')[0]]; self.area.append(who); self.log.append((self.now, 'join', who)); self.fire(i, 'successed_')
        elif k == 'SequenceActionActorSetDeath':
            who = self.actor(*self.one(i, 'inActor_')); self.enemies[who][0] = 0; self.log.append((self.now, 'kill', who)); self.rewards.append(self.text(i, 'bGetExp_') == 'True'); self.fire(i, 'out_')
        elif k == 'SequenceActionActorCloneCreate':
            of = self.actor(*self.one(i, 'actorIPin_')); self.log.append((self.now, 'clone', of))
            def copied(): self.created = 'copy%d' % next(self.count); self.enemies[self.created] = [1000, 1000, list(self.enemies[of][2])]; self.ids[self.created] = self.ids[of]; self.fire(i, 'finishedOPin_')
            self.later(.6, copied)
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
        phase, (features, party, who), _ = self.tagged(STATUS); assert features == 64255 + (256 if self.world == 'LUCHIL_' else 0) + (0 if self.scene or self.now < 5.2 else 1024), features
        for tag in (POS, OWN, ROT, FACING, ECHO, INBOX): assert self.tagged(tag)[0] == phase, 'vectors out of step'
        who = int(who); played = [k for k in range(4) if who >> k & 1]
        self.list = [k for k in range(4) if int(party) >> k + 4 & 1]
        return [k for k in range(4) if int(party) >> k & 1], played[0] if played else None, (who >> 4) - 1
    def since(self, t): return [x[1:] for x in self.log if x[0] > t]

def fights(path):
    s = Sim(path); s.run(5.06); state = lambda: s.tagged(FIGHT)[1]
    for tag in (PLACE, SPOT, COMMAND, TEAM, AIM): assert s.tagged(tag)[0] == s.tagged(FIGHT)[0], 'fight vectors out of step'
    assert state() == (0, 0, 0) and not s.fight(2, 50) and not s.fight(3) and not s.fight(8, 0, (1, 2, 3)) and not s.fight(9) and not s.fight(12) and not s.fight(13, 5) and not s.fight(15) and s.tagged(TEAM)[1] == (0, 0, 0) and state() == (0, 0, 0)
    assert [x[0] for x in s.fight(1, 0, (104, 73, 200))] == ['create'] and not s.fight(1, 0, (1, 1, 1)) # still loading
    s.run(1.5); assert len(s.enemies) == 1 and state() == (1000, 1000, 0) and s.tagged(PLACE)[1] == (104, 73, 200)
    assert not s.fight(1, 0, (1, 1, 1)); assert s.tagged(TEAM)[1] == (700, 1800, 1); s.health[1] -= 50; s.run(.2); assert s.tagged(TEAM)[1] == (700, 1750, 1)
    print("PASS fight: one enemy appears where asked, once, made the game's own way, and the party's health is read")
    e = next(iter(s.enemies.values()))
    e[0] -= 100; s.fight(2, 250); assert state() == (650, 1000, 250)      # local and remote damage add up
    s.fight(2, 250); s.fight(2, 200); assert state() == (650, 1000, 250)  # repeated and late totals change nothing
    s.send(300, 2, tag=COMMAND); e[0] -= 7; s.run(.21); assert state() == (593, 1000, 300) # a hit between reading and applying is kept
    s.battle = True
    for k, name in enumerate(('Noctis', 'Gladio', 'Prompto', 'Ignis')):
        got = s.fight(4 + k, 0, [a + b for a, b in zip(s.party[k], (1, 0, .5))])
        assert got == ([] if k == s.player else [('place', k, (1, 0, .5))]), (name, got)
    foe = next(iter(s.enemies)); begin = {('gauge', 100)}; s.joins = 2 # the game refuses twice
    assert set(s.fight(9)) == {('area', (104, 23, 200))} | begin; t = s.now; s.run(3); again = ('area', (104, 23, 200))
    assert s.since(t) == [('refused',), again, ('refused',), again, ('join', foe)] and s.used == ['DYNAMIC_BATTLE_TEST_AREA', 'DYNAMIC_BATTLE_ROAD_AREA', 'DYNAMIC_BATTLE_TEST_AREA']
    assert set(s.fight(9)) == begin; s.run(1); assert s.log[-1][1] == 'join' and s.tagged(PLACE)[1] == (104, 73, 200) # asking again keeps the same area
    assert s.fight(12) == [('target', foe, s.player)] and s.tagged(AIM)[1] == (1, 30, 77)
    for k in (1, 3): assert s.fight(12, k + 1) == [('target', foe, k)] and s.tagged(AIM)[1][0] == k + 1
    assert not s.fight(12, 5) and s.fight(13, 1234567) == [('play', foe, 1234567)] and s.tagged(AIM)[1] == (4, 30, 1234567)
    print("PASS fight: the enemy's target and motion are read, and can be set")
    assert s.fight(10) == [('gauge', 0)] and s.area is None; s.fight(9); s.run(1); assert set(s.fight(11)) == {('gauge', 0), ('forget',)} and s.area is None
    assert s.fight(8, 0, (105, 73, 200)) == [('put', foe, (105, 73, 200))]; del s.party[2]; assert not s.fight(6, 0, (1, 1, 1)) and not s.fight(12, 3)
    print('PASS fight: totals apply once, local hits are kept, companions move in battle and the player never does')
    assert [x[0] for x in s.fight(2, 893)] == ['kill'] and state() == (0, 1000, 893)
    s.enemies.clear(); s.run(.2); assert state()[:2] == (0, 0) and s.tagged(PLACE)[1] == (1, 1, 0) # the area was made and joined
    s.fight(1, 0, (1, 2, 3)); assert s.area is None; s.run(1.5); assert state() == (1000, 1000, 0); assert ('area', (1, -48, 3)) in s.fight(9); assert s.fight(3)[0][0] == 'delete' and s.area is None; s.run(.7); assert state() == (0, 0, 0)
    s.loads = False; s.fight(1, 0, (1, 2, 3)); s.run(2); assert state() == (0, 0, 0); s.loads = True; s.fight(1, 0, (1, 2, 3)); s.run(1.5); assert state()[0] == 1000
    s.fight(3); s.run(.7); s.scenes = False; t = s.now; s.fight(1, 0, (1, 2, 3)); s.run(3); assert [x[0] for x in s.since(t) if x[0] in ('create', 'plain')] == ['create', 'plain'] and s.tagged(TEAM)[1][2] == 2 and len(s.enemies) == 1
    a = s.tagged(POS)[0]; s.run(.1); assert s.tagged(POS)[0] != a; print('PASS fight: kill, next enemy, removal and a failed load all recover')

    s = Sim(path); s.run(5.05); aim = lambda: s.tagged(AIM)[1]
    assert not s.fight(14, 0) and aim() == (0, 0, -1); s.ordinary = [(BIG + 5001, 340), (BIG + 5002, 90)]
    assert not s.fight(14, 1) and aim() == (5002, 90, 2) and not s.fight(14, 0) and aim() == (5001, 340, 1) and not s.fight(14, 2) and aim() == (5001, 340, -3); print("PASS survey: the game's own enemies are listed, and nothing is changed")

W_ORDER, W_SPOT, W_ANSWER = 7661001, 7671001, 7681001
def world(path):
    s = Sim(path); s.run(5.06); at = lambda n, k: s.tagged((7611001, 7621001, 7631001)[n] + 20 * k)[1]
    def order(x, n, z=0, spot=None):
        t = s.now
        if spot: s.send(*spot, tag=W_SPOT)
        s.send(x, n, z, tag=W_ORDER); s.run(.21); return [a for a in s.since(t) if a[0] != 'free']
    phases = {s.tagged(t + 20 * k)[0] for k in range(8) for t in (7611001, 7621001, 7631001, 7641001, 7651001)} | {s.tagged(t)[0] for t in (W_ORDER, W_SPOT, W_ANSWER)}; assert len(phases) == 1, 'places out of step'
    assert all(at(n, k) == (0, 0, 0) for n in range(3) for k in range(8)) and not order(0, 1) and s.tagged(W_ANSWER)[1] == (-1, 0, 0)
    for k in range(9): s.enemies['wild%d' % k] = [500 + k, 800, [100. + k, 70., 200.]]; s.ids['wild%d' % k] = BIG + 50925 + k
    s.ordinary = ['wild%d' % k for k in range(9)]
    assert not order(2, 1) and s.tagged(W_ANSWER)[1] == (3, 1, 0) and at(0, 0) == (502, 800, 0) and at(1, 0) == (102, 70, 200) and at(2, 0) == (50927, 30, 1)
    assert not order(0, 1) and s.tagged(W_ANSWER)[1] == (1, 2, 0) and not order(2, 1) and s.tagged(W_ANSWER)[1] == (3, 1, 0) # the same enemy keeps its place
    for k, n in enumerate((1, 3, 4, 5, 6, 7)): assert not order(n, 1) and s.tagged(W_ANSWER)[1] == (n + 1, k + 3, 0)
    assert not order(8, 1) and s.tagged(W_ANSWER)[1] == (9, 0, 0) and not order(9, 1) and s.tagged(W_ANSWER)[1] == (-10, 0, 0)
    print('PASS world: the game\'s own enemies each get a place and keep it')
    t = s.now
    for k in range(8): s.send(10. + k, 70, 5, tag=7641001 + 20 * k); s.send(100 + k, 1, tag=7651001 + 20 * k) # all in one update
    s.run(.21); names = ['wild%d' % n for n in (2, 0, 1, 3, 4, 5, 6, 7)]; assert sorted(a for a in s.since(t) if a[0] != 'free') == sorted(('put', n, (10. + k, 70., 5.)) for k, n in enumerate(names))
    assert [at(0, k) for k in range(8)] == [(500 + int(n[-1]) - 100 - k, 800, 100 + k) for k, n in enumerate(names)] and [at(1, k)[0] for k in range(8)] == [10 + k for k in range(8)]
    s.send(100, 1, tag=7651001); s.run(.21); assert at(0, 0)[0] == 402 # repeated: no change
    t = s.now; s.send(900, 1, tag=7651001); s.send(0, 2, tag=7651021); s.run(.21); assert [a for a in s.since(t) if a[0] != 'free'] == [('kill', 'wild2'), ('delete', 'wild0')] and at(0, 0) == (0, 800, 900)
    s.enemies.pop('wild2'); s.run(.5); assert at(0, 0) == at(0, 1) == (0, 0, 0) and at(0, 2)[1] == 800
    print('PASS world: all places take a move and damage in one update, and removal and death empty a place')
    s.enemies['wild3'][0] = 500; s.send(0, 3, tag=7651061); t = s.now; s.run(.21); assert ('kill', 'wild3') in s.since(t) and s.rewards[-1:] == [False]
    import csv, os
    files = {int(r['number']): r['file'] for r in csv.DictReader(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../src/enemies.csv')))}
    s.ordinary = []
    for n, f in files.items():     # every number finds its own file
        s.scenes = False; got = order(n, 2, 1, (7, 70, 9)); assert got == [('create', f)], (n, f, got); s.run(1.3); assert s.tagged(W_ANSWER)[1][2] == 3
    assert order(4711, 2, 1, (7, 70, 9)) == [('create', '')]; s.run(1.3); assert not order(900000, 2, 1, (7, 70, 9)) and s.tagged(W_ANSWER)[1][2] == 3
    print('PASS world: each of the %d known numbers finds its file' % len(files)); s.scenes = True; s.numbers = {f: BIG + n for n, f in files.items()}
    assert order(50925, 2, 1, (7, 70, 9)) == [('create', files[50925])] and s.tagged(W_ANSWER)[1][2] == 1; s.run(1.3); assert s.tagged(W_ANSWER)[1][2] == 2 and at(0, 1) == (1000, 1000, 0) and at(1, 1) == (7, 70, 9) and at(2, 1) == (50925, 30, 2)
    assert order(5, 3, 0) == [('clone', 'wild5')]; s.run(.8); assert at(2, 0) == (50930, 30, 3)
    assert not order(1, 4) and s.tagged(PLACE)[1] == (7, 70, 9) and ('join', next(e for e in s.enemies if e.startswith('enemy'))) in s.fight(9) + (s.run(1), [x[1:] for x in s.log])[1]
    s.scenes = False; order(50925, 2, 5, (7, 70, 9)); s.run(1.3); assert s.tagged(W_ANSWER)[1][2] == 3
    print('PASS world: a character is created by its number, copied, and can be given a battle area')
def clocks(path):
    s = Sim(path); s.run(5.06); hour = lambda: s.tagged(CLOCK)[1][0]
    def order(number, x=0.): t = s.now; s.send(x, number, tag=HANDS); s.run(.21); return [a for a in s.since(t) if a[0] != 'free']
    assert s.tagged(CLOCK)[0] == s.tagged(HANDS)[0] and abs(hour() - 9.75) < .06 and s.tagged(CLOCK)[1][1] == 3; a = hour(); s.run(2); assert .015 < hour() - a < .02
    assert not order(0) and not order(5, .5) and not [x for x in s.log if x[1] != 'free'], 'the clock was changed without being asked'
    assert order(1, .875) == [('clock', .875)] and 21 <= hour() < 21.01 and s.tagged(CLOCK)[1][1] == 3
    assert order(1, .25) == [('clock', .25)] and 6 <= hour() < 6.01 and s.tagged(CLOCK)[1][1] == 3   # back, in the same day
    assert order(2, .5) and s.tagged(CLOCK)[1][1] == 3 and order(2, .125) and 3 <= hour() < 3.01 and s.tagged(CLOCK)[1][1] == 4 # on to the next day
    assert order(3, 0) == [('speed', 0)]; a = hour(); s.run(5); assert hour() == a; assert order(3, 128) == [('speed', 128)]; s.run(1); assert hour() > a + .03
    assert order(4) == [('speed', 32)]; a = hour(); s.run(2); assert .015 < hour() - a < .02; p = s.tagged(CLOCK)[0]; s.run(.1); assert s.tagged(CLOCK)[0] != p
    print('PASS clock: read, set forward, back and past midnight, stopped, rushed and let go, and left alone otherwise')

def members(path):
    AT, TURN, ORDER = 8011101, 8023101, 8035101; gone = (0, IDLE, 0)
    def reads(s): # every value changes phase in the same update
        assert len({s.tagged(tag + 10 * k)[0] for tag in (AT, TURN, ORDER) for k in range(4)}) == 1, 'members out of step'
        return [s.tagged(AT + 10 * k)[1] for k in range(4)], [s.tagged(TURN + 10 * k)[1] for k in range(4)]
    def order(s, *orders): # one update of orders, then the update that carries them out
        t = s.now
        for k, x, y, z in orders: s.send(x, y, z, ORDER + 10 * k)
        s.step(); return [a for a in s.since(t) if a[0] != 'free']
    s = Sim(path); s.run(5.05); a = s.tagged(AT)[0]; s.run(.1); assert s.tagged(AT)[0] != a
    assert reads(s) == ([tuple(s.party[k]) for k in range(4)], [(0, 45 + k, 0) for k in range(4)])
    gladio = s.party.pop(1); s.step(); assert reads(s)[0][1] == reads(s)[1][1] == gone and reads(s)[0][2] == tuple(s.party[2]); s.party[1] = gladio; s.step(); assert reads(s)[0][1] == tuple(gladio)
    print('PASS members: all four places and directions are reported together, and who is missing')
    for player in range(4):
        for lane in range(4):
            s = Sim(path); s.run(5.05)
            if player: s.send(0, 999905 + player); s.run(1)
            if lane != 1: s.send(0, 999910 + lane); s.run(.3)
            assert s.status() == ([0, 1, 2, 3], player, lane); free = [k for k in range(4) if k not in (player, lane)]
            got = order(s, *[(k, .3, 5000, .2) for k in range(4)])
            assert sorted(got) == sorted([x for k in free for x in (('hold', k), ('turn', k, (.3, 0, .2)), ('move', k, (.3, 0, .2)))]), got
            assert not order(s, *[(k, 0, 999998, 0) for k in range(4)]) and s.held == set(free)
            assert order(s, *[(k, .1, 999997, .9) for k in range(4)]) == [('turn', k, (.1, 0, .9)) for k in free]
            assert order(s, *[(k, .1, 2.25, 0) for k in range(4)]) == [('move', k, (.1, .25, 0)) for k in free]
            s.send(.3, 7, .2); got = order(s, *[(k, 10 * k, 1020000 + 73.0625, -5) for k in range(4)]) # with the companion at the same time
            assert [x for x in got if x[0] == 'place'] == [('place', k, (10 * k, 73.0625, -5)) for k in free] and (lane == player or ('move', lane, (.3, 0, .2)) in got)
            there = {k: list(s.party[k]) for k in free}; s.run(.3); assert not s.held and all(s.party[k] == there[k] for k in free), 'kept after the orders stopped'
    print('PASS members: every pair nobody plays can walk, hold, turn, jump and be placed beside the companion, and is then left where it stands')
    # The companion and the player change while members are held.
    s = Sim(path); s.run(5.05); both = [(2, 0, 999998, 0), (3, 0, 999998, 0)]; order(s, *both); assert s.held == {2, 3}
    s.send(0, 999998); order(s, *both); assert s.held == {1, 2, 3}; t = s.now; s.send(0, 999997); order(s, *both); assert not [x for x in s.since(t) if x[0] == 'free'], 'the companion let members go'
    s.send(0, 999912); order(s, *both); s.step()
    for _ in range(4): s.send(0, 999998); order(s, *both, (1, 0, 999998, 0))
    assert s.status()[2] == 2 and s.held == {1, 2, 3}, 'the new companion is not held'
    s.send(0, 999933); s.step(); assert not s.held; s.run(1); assert s.status()[:2] == ([0, 1, 2, 3], 3); order(s, (0, .3, 7, 0), (3, .3, 7, 0)); assert s.held == {0}
    s.send(0, 999905 + 0); order(s); s.run(1); assert s.status()[1] == 0 and not s.held
    print('PASS members: a new companion stays held, and everyone is let go before a character change')
    s = Sim(path); s.run(5.05); order(s, *both); s.battle = True; t = s.now
    for _ in range(3): order(s, *both)
    assert s.held == {2, 3} and not [x for x in s.since(t) if x[0] == 'free'], 'a battle let the members go'
    s.step(); assert not s.held, 'kept in battle without orders'; s.battle = False
    s.pending = True; assert not order(s, *both); s.pending = False; order(s, *both); assert s.held == {2, 3}; del s.party[2]; s.held.discard(2); order(s, *both); assert s.held == {3}; s.party[2] = [1., 2., 3.]
    order(s, *both); assert s.held == {2, 3}; s.step(); assert not s.held; order(s, *both); assert s.held == {2, 3} # one idle update, then held again
    player, s.player = s.player, None; s.run(3); assert not s.held; s.player = player; s.run(2.2); assert reads(s)[0][3] == tuple(s.party[3]) and order(s, *both) and s.held == {2, 3}
    print('PASS members: held through a battle while orders come, no orders during a change or for someone missing, and all of it recovers')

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
        s.battle = True; t = s.now; s.send(1, 1020073); s.step(); assert s.party[lane][0] == 1 and s.held == {lane} and not [x for x in s.since(t) if x[0] == 'free'], 'a battle let him go'
        s.step(); assert not s.held, 'kept in battle without orders'; s.battle = False
    print('PASS the place command moves only the chosen companion, to the exact spot, also in battle, and keeps him held there')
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
    for k in (2, 0, 1): t = s.now; s.send(0, 999920 + k); s.step(); assert [x for x in s.since(t) if x[0] != 'free'] == [('direct', k), ('event', k)]; s.run(4); assert s.status()[1] == k
    s.send(0, 999915); s.run(4); s.battle = True; t = s.now; s.send(0, 999916); s.step(); s.battle = False; del s.party[1]; s.send(0, 999916); s.step(); s.send(0, 999915); s.step(); s.send(0, 999921); s.step(); s.send(0, 999920); s.step()
    assert not [x for x in s.since(t) if x[0] != 'free']; print("PASS the event starts the game's own switch once, never in battle, during a switch or for someone missing")
    # The party change: all four stay, and the new character leads.
    s = Sim(path); s.run(5.05)
    for k in (1, 3, 2, 0):
        t = s.now; s.send(0, 999930 + k); s.step(); s.send(0, 999930 + (k + 1) % 4); s.step(); assert [x for x in s.since(t) if x[0] != 'free'] == [('group', k), ('lead', k)], s.since(t)
        s.run(2); assert s.status()[:2] == ([0, 1, 2, 3], k)
    t = s.now; s.battle = True; s.send(0, 999931); s.step(); s.battle = False; del s.party[2]; s.send(0, 999931); s.step(); s.send(0, 999932); s.step()
    assert not [x for x in s.since(t) if x[0] != 'free']; print('PASS the party change keeps all four, and never runs in battle or without a full party')
    # Refusals.
    s = Sim(path); s.run(5.05); s.battle = True; s.run(.2); assert s.tagged(OWN)[2]
    for y in (999901, 999906): s.send(.1, y); s.step()
    assert not [x for x in s.log if x[1] != 'free']; s.battle = False; s.run(.2)
    s.send(0, 999901); s.step(); s.send(0, 999902); s.step(); s.send(0, 999907); s.step(); assert len([x for x in s.log if x[1] != 'free']) == 1; s.run(2)
    s.send(0, 999901); s.step(); assert len([x for x in s.log if x[1] != 'free']) == 1
    print('PASS no change of character in battle, during another change, or to the same character')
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
    s.send(0, 999928); s.step(); s.run(3); assert [x[1] for x in s.log].count('save') == 1
    print('PASS saving is blocked, allowed and done on request')
    s = Sim(path); s.run(5.05); s.status(); s.run(1); s.status(); s.scene = True; s.run(.31); s.status(); s.run(2); s.status(); s.send(0, 999929); s.step(); assert not s.scene and [x[1] for x in s.log if x[1] in ('shows', 'menu')] == ['shows', 'menu']; s.run(.31); s.status()
    print("PASS the status follows FFXV's event mode, and the script ends it on request")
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
    members(path)
    fights(path); world(path); clocks(path)
if __name__ == '__main__': main(sys.argv[1])
