// Unit checks, plus a movement trace that is compared with src/PartyLink.cs.
#include "link.h"
#include "memory.h"
#include "roster.h"
#include "party.h"
#include "story.h"
#include "ui_pad.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
inline void lt::log(const char*, ...) {}
using namespace lt;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static int trace(bool place) { // stdin: now got ms seq battle peer[6] own[3] ownYaw ownBattle replica[3]; prior is the last output
    Motion m; m.canPlace = place; float prior[3]; bool have = false; double r[19];
    int n = 0;
    for (;;) {
        for (double& v : r) if (scanf("%lf", &v) != 1) return 0;
        const int64_t now = int64_t(r[0]);
        Pose p{int64_t(r[2]), int(r[3]), r[4] != 0, {}}, own{}, rep{};
        for (int i = 0; i < 6; i++) p.a[i] = float(r[5 + i]);
        for (int i = 0; i < 3; i++) { own.a[i] = float(r[11 + i]); rep.a[i] = float(r[16 + i]); }
        own.a[4] = float(r[14]); own.battle = r[15] != 0;
        if (r[1] == 2) m.drop(); else if (r[1] == 1) m.receive(p, now, n == 0);
        float d[3];
        const bool go = m.move(own, rep, ++n, have ? prior : nullptr, now, d);
        if (go) printf("%.5f %.5f %.5f %s\n", d[0], d[1], d[2], m.gait); else printf("none %s\n", m.away);
        have = go; if (go) memcpy(prior, d, 12);
    }
}
// Two players on a delayed, lossy link, picking at random. Each side's script takes
// a while to change character and sometimes ignores the first way of asking.
struct Copy { Roster r; int me = 0, lane = 1, to = -1, at = 0; bool deaf{}, events{}; };
static bool swaps(unsigned seed) {
    srand(seed);
    static Copy side[2]; int64_t now = 1000;
    int sent[2][64][2]; const int delay = rand() % 8, busy = 3 + rand() % 30;
    for (int i = 0; i < 2; i++) { side[i].me = i && rand() % 2 ? rand() % 4 : 0; side[i].lane = rand() % 4; side[i].to = -1; side[i].deaf = rand() % 3 == 0; side[i].events = rand() % 2; side[i].r.begin(i == 0, rand() % 4 ? -1 : rand() % 4); }
    memset(sent, -1, sizeof sent);
    int plays[2]{-1, -1}, wants[2]{-1, -1};
    for (int n = 0; n < 1500; n++, now += 100) {
        const bool quiet = n > 900;                        // nobody picks any more: it must settle
        for (int i = 0; i < 2; i++) {
            Copy& s = side[i]; Roster& r = s.r;
            if (s.to >= 0 && n >= s.at) { s.me = s.to; s.to = -1; }
            r.events(s.events); r.script(s.me, s.lane, 15, false, now); r.check(now);
            sent[i][n % 64][0] = r.me(); sent[i][n % 64][1] = r.want();
            const int from = n - delay - 1;
            if (from >= 0 && (quiet || rand() % 5)) { plays[i] = sent[1 - i][from % 64][0]; wants[i] = sent[1 - i][from % 64][1]; }
            r.peer(from >= 0, plays[i] >= 0, plays[i], wants[i], now);
            if (!quiet && rand() % 40 == 0) r.pick(rand() % 4, now);
            if (!quiet && rand() % 400 == 0 && s.to < 0) s.me = rand() % 4; // changed in the game's own menu
            const float y = r.command(now);
            if (y != 0) {
                r.sent(y, now); const int code = int(y - Roster::Ask);
                if (code >= 10 && code < 15) s.lane = code - 10;
                else if (s.to < 0 && code % 5 != s.me && (code >= 5 ? s.events || code < 15 : !s.deaf)) { s.to = code % 5; s.at = n + busy; }
            }
        }
    }
    const Copy &a = side[0], &b = side[1];
    if (a.me == b.me || a.lane != b.me || b.lane != a.me || !a.r.steady() || !b.r.steady()) { printf("seed %u: host %d companion %d, joiner %d companion %d\n", seed, a.me, a.lane, b.me, b.lane); return false; }
    return true;
}
static int rosterRules() {
    char why[96]; static Roster r; int64_t t = 1000;
    r.begin(true); CHECK(!r.can(1, why, 96, t) && strstr(why, "Waiting") == nullptr && strstr(why, "2.0 mod"));
    r.fixed(Roster::Noctis); CHECK(!r.can(1, why, 96, t) && strstr(why, "2.0 mod") && r.steady() && r.command(t) == 0); // 1.9.1 mod
    r.script(0, 1, 7, false, t); CHECK(r.want() == 0 && r.command(t) == 0 && r.steady());
    CHECK(!r.can(0, why, 96, t) && !strcmp(why, "You are playing Noctis")); CHECK(!r.can(3, why, 96, t) && !strcmp(why, "Ignis is not in your party"));
    CHECK(r.can(2, why, 96, t) && !why[0]);
    r.peer(true, true, 2, 2, t); CHECK(!r.can(2, why, 96, t) && !strcmp(why, "Your friend is playing Prompto")); CHECK(!r.steady() && r.command(t) == Roster::Lane + 2);
    r.script(0, 2, 7, true, t); CHECK(!r.can(1, why, 96, t) && !strcmp(why, "Finish the battle first"));
    r.script(0, 2, 7, false, t); r.pick(1, t); CHECK(r.want() == 1 && r.command(t) == Roster::Force + 1 && !r.steady()); r.sent(Roster::Force + 1, t);
    CHECK(r.command(t + 100) == 0); r.check(t + 1500); CHECK(r.command(t + 1500) == Roster::Ask + 1); r.sent(Roster::Ask + 1, t + 1500); r.script(1, 2, 7, false, t + 3000);
    CHECK(r.steady() && !strcmp(r.way(), "game request")); r.pick(0, t + 6000); CHECK(r.command(t + 6000) == Roster::Ask); // the way that worked comes first
    for (int n = 60; n < 180; n++) { r.check(t + n * 100); const float y = r.command(t + n * 100); if (y != 0) r.sent(y, t + n * 100); }
    CHECK(r.want() == 1 && r.explain(why, 96, t + 18000) && strstr(why, "did not switch"));
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(3, t); CHECK(r.command(t) == Roster::Force + 3); r.sent(Roster::Force + 3, t); // direct first, then the game's own switch
    r.check(t + 1400); CHECK(r.command(t + 1400) == 0); r.check(t + 1500); CHECK(r.command(t + 1500) == Roster::Event + 3); r.sent(Roster::Event + 3, t + 1500);
    r.check(t + 5500); CHECK(r.command(t + 5500) == Roster::Both + 3); r.sent(Roster::Both + 3, t + 5500); r.check(t + 9500); CHECK(r.command(t + 9500) == Roster::Force + 3); r.sent(Roster::Force + 3, t + 9500);
    r.script(3, 1, 15, false, t + 10000); CHECK(r.me() == 3 && r.steady() && !strcmp(r.way(), "direct change"));
    r.only(2); r.pick(1, t + 26000); CHECK(r.command(t + 26000) == Roster::Force + 1); r.sent(Roster::Force + 1, t + 26000); r.check(t + 27500); CHECK(r.command(t + 27500) == Roster::Force + 1);
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(1, t);                                          // the game undoes the change, after a long pause
    for (int go = 0; go < 3; go++) {
        const float way[] = {Roster::Force, Roster::Event, Roster::Both};
        t += 3000; r.script(0, 1, 15, false, t); CHECK(r.command(t) == way[go] + 1); r.sent(way[go] + 1, t);
        r.script(1, 1, 15, false, t + 400); CHECK(r.want() == 1); t += 90000; r.script(1, 1, 15, false, t); r.script(0, 1, 15, false, t + 100); CHECK(r.want() == (go < 2 ? 1 : 0));
    }
    CHECK(r.explain(why, 96, t + 200) && strstr(why, "put you back")); t = 1000;
    // As recorded: the direct change is ignored, the switch is undone after 1.4 s and the full change does nothing. It must give up.
    { int me = 0, back = -1, changes = 0; r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(3, t);
      for (int n = 1; n < 900; n++) { const int64_t w = t + n * 100; if (n == back) me = 0; r.script(me, 1, 15, false, w); r.check(w); const float y = r.command(w); if (y != 0) { r.sent(y, w); if (y == Roster::Event + 3) { me = 3; back = n + 14; changes++; } } }
      CHECK(changes >= 1 && changes <= 4 && r.want() == 0 && me == 0); }
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); r.pick(1, t); r.sent(Roster::Force + 1, t); r.script(1, 1, 15, false, t + 400);
    for (int n = 0; n < 60; n++) r.script(1, 1, 15, false, t + 500 + n * 100);
    r.script(0, 1, 15, false, t + 7000); CHECK(r.want() == 0);                                                          // F5 later on is the player's own choice
    r.begin(true); r.events(true); r.only(Roster::Direct); r.script(0, 1, 15, false, t); r.peer(true, true, 3, 3, t); r.pick(1, t); r.script(0, 3, 15, false, t); // the same character again
    CHECK(!r.refresh(t) && r.command(t) == Roster::Force + 1); r.sent(Roster::Force + 1, t); r.script(1, 3, 15, false, t + 300); CHECK(r.steady() && r.refresh(t + 400) && r.refreshing() && !r.steady());
    CHECK(r.command(t + 400) == Roster::Force); r.sent(Roster::Force, t + 400); r.script(0, 3, 15, false, t + 700); CHECK(r.want() == 1 && r.refreshing() && r.command(t + 700) == Roster::Force + 1);
    r.sent(Roster::Force + 1, t + 700); r.script(1, 3, 15, false, t + 1000); CHECK(!r.refreshing() && r.steady() && r.want() == 1 && r.command(t + 1100) == 0 && !r.refresh(t + 2000));
    r.begin(true); r.events(true); r.script(0, 1, 15, false, t); CHECK(!r.refresh(t));                                 // Noctis in front of a wall, never changed by the mod
    r.begin(false); r.script(0, 1, 15, false, t); r.peer(true, false, -1, -1, t); CHECK(r.want() == 1);                 // joiner starts as Gladio
    r.script(1, 1, 15, false, t); CHECK(r.command(t) == Roster::Lane); r.script(1, 0, 15, false, t);
    r.peer(true, false, -1, -1, t + 4000); CHECK(!r.can(0, why, 96, t + 4000) && r.theirs(t + 4000) == 0);               // an older host is Noctis
    CHECK(character(2) == Roster::Ignis && character(3) == Roster::Prompto && character(-1) == -1);
    for (unsigned seed = 1; seed <= 3000; seed++) if (!swaps(seed)) return 1;
    return 0;
}
// Names, distances and angles for the lobby.
static int words() {
    char s[128]; View v;
    // Live pictures: Noctis at yaw -72.6 with Gladio at +0.45,+1.94 on his left.
    CHECK(bearingTo(.45f, 1.94f, -72.6f) < -60 && bearingTo(.45f, 1.94f, -72.6f) > -120);
    CHECK(std::fabs(bearingTo(0, 5, 0)) < .01f && std::fabs(bearingTo(-5, 0, 0) - 90) < .01f && std::fabs(std::fabs(bearingTo(0, -5, 0)) - 180) < .01f);
    v.live = true; v.metres = 34.4f; distanceText(v, s, sizeof s); CHECK(!strcmp(s, "34 m"));
    v.climb = -6; distanceText(v, s, sizeof s); CHECK(!strcmp(s, "34 m, 6 m below you"));
    v.metres = 1500; v.climb = 0; distanceText(v, s, sizeof s); CHECK(!strcmp(s, "1.5 km"));
    for (int i = 0; i < int(State::Count); i++) for (int join = 0; join < 2; join++) for (int waited : {0, 90}) {
        v.state = State(i); v.join = join != 0; strcpy(v.friendName, "WWWWWWWWWWWWWWWW"); headline(v, s, sizeof s);
        CHECK(s[0] && strlen(s) < 48 && advice(v, waited)[0] && strlen(advice(v, waited)) < 100);
    }
    char n[48];
    cleanName("  Nyx\n\x01 Ulric  ", 48, n); CHECK(!strcmp(n, "Nyx Ulric"));
    cleanName("\xe2\x80\xae" "abc", 48, n); CHECK(!strcmp(n, "abc"));                    // right-to-left override
    cleanName("\xff\xfe", 48, n); CHECK(!n[0]);                                        // not UTF-8
    cleanName("\xe3\x83\x8e\xe3\x82\xaf\xe3\x83\x88", 48, n); CHECK(strlen(n) == 9);   // Japanese survives
    cleanName("abcdefghijklmnopqrstuvwxyz", 48, n); CHECK(strlen(n) == 16);
    Pad pad; XINPUT_GAMEPAD g{}; g.wButtons = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    CHECK(!pad.decode(g, 1000) && !pad.decode(g, 1400) && pad.decode(g, 1500) == PadToggle && !pad.decode(g, 9000)); // once per hold
    g.wButtons = XINPUT_GAMEPAD_LEFT_THUMB; CHECK(!pad.decode(g, 9100));                                          // sprint alone does nothing
    g.wButtons = XINPUT_GAMEPAD_DPAD_DOWN; CHECK(pad.decode(g, 9200) == PadDown && !pad.decode(g, 9500) && pad.decode(g, 9601) == PadDown);
    g.wButtons = XINPUT_GAMEPAD_A; CHECK(pad.decode(g, 9700) == PadGo && !pad.decode(g, 9999));
    return 0;
}
// When a joining player is taken to the friend, and when not.
static int trips() {
    float me[3] = {21930, 73, 13750}, peer[3] = {12210, 289.77f, 14667}, d[3]; int64_t t = 1000; Travel v;
    Travel::Seen s{me, peer, true, true, false, false, Where::Map, Where::Map};
    const auto wait = [&](int n) { for (int i = 0; i < n; i++) { t += 100; if (v.tick(s, t, d)) return true; } return false; };
    CHECK(!wait(100) && v.offered(s) && !v.pending());        // never by itself
    v.ask(); s.friendBusy = true; CHECK(!wait(300) && v.note(t)); s.friendBusy = false; s.live = false; CHECK(!wait(300)); s.live = true; CHECK(wait(200));
    CHECK(d[0] == peer[0] && d[2] == peer[2] && std::fabs(d[1] - 1100000 - 290) < .2f && Travel::onMap(d[0], d[2]));
    v.sent(d[1], t); CHECK(v.going() && v.moved() && !wait(20)); std::memcpy(me, peer, 12); me[1] = 290; CHECK(!wait(300) && v.going()); // hangs in the air: no ground yet
    me[1] = 289.77f; CHECK(wait(30) && d[1] == Travel::Shown && !v.pending() && v.trips() == 1 && v.landed()); v.sent(d[1], t); CHECK(wait(1) && d[1] == Travel::Guard);
    while (v.guarding()) v.sent(Travel::Guard, t);
    CHECK(!wait(100) && !v.offered(s));                       // already there
    peer[0] = 23293;
    v.ask(); s.theirs = Where::Elsewhere; CHECK(!v.offered(s) && !wait(50) && v.note(t) && !v.holding() && v.pending()); CHECK(!wait(700) && !v.pending()); // gives up after a minute
    s.theirs = Where::Unknown; peer[0] = 0; CHECK(!v.offered(s)); peer[0] = 23293; CHECK(v.offered(s)); s.mine = Where::Elsewhere; CHECK(!v.offered(s)); s.mine = Where::Map;
    v.ask(); int n = 0; for (int i = 0; i < 40; i++) { peer[1] += 1; if (wait(1)) n++; } CHECK(!n); CHECK(wait(120)); // waits for a jumping friend, but not for ever
    v = Travel{}; me[0] = 21930; v.ask(); CHECK(wait(200)); const float x = d[0]; v.sent(d[1], t); CHECK(!wait(2390) && wait(60) && d[0] == x && std::fabs(d[1] - 1060000 - peer[1] - .25f) < .2f); v.sent(d[1], t); // not moved: the other way
    CHECK(!wait(990) && wait(20) && d[1] == Travel::Shown && !v.moved() && !v.pending()); v.sent(d[1], t); CHECK(wait(1) && d[1] == Travel::Allow); // never left: saving is allowed again
    v = Travel{}; me[0] = 21930; v.ask(); CHECK(wait(200)); v.sent(d[1], t); std::memcpy(me, peer, 12); me[1] = -500; for (int i = 0; i < 300; i++) { me[1] -= 3; CHECK(!wait(1)); } CHECK(!wait(2000) && wait(150) && d[1] < 1080000); // fell: the other way
    s.able = false; v = Travel{}; v.ask(); CHECK(!wait(40) && !v.pending());
    return 0;
}
// Who is brought back into the party, when, and what is left behind.
static int parties() {
    static Roster cast; for (unsigned list : {15u, 1u}) { // everyone stands here. Only the first time are they all in the party too
        cast.begin(false); cast.events(true); cast.parties(true); cast.script(0, 1, 15, false, 1000, list); cast.pick(1, 1000); cast.script(0, 1, 15, false, 1100, list);
        const float y = cast.command(1100); CHECK(y == (list == 15 ? Roster::Group : Roster::Force) + 1);
    }
    unsigned have = 1, here = 15; bool bodies = true; int leaves = 0, other = 0, frees = 0, parks = 0, me = 0; bool battle = false, together = true; int64_t t = 1000; Party p; int asks = 0; bool obeys = true; unsigned last = 0;
    const auto run = [&](int n) { asks = 0; for (int i = 0; i < n; i++) { t += 100; const float y = p.tick({have, here, me, battle, true, together}, t); if (y != 0) { if (!Party::command(y)) return false; p.sent(y, t); if (y < Party::Set) { if (y < Party::Park) frees++; else parks++; continue; } if (y > Party::Leave) { here &= ~(1u << int(y - Party::Leave)); leaves++; continue; } asks++; last = unsigned(y - Party::Set) | 1; if (y == Party::Set + float(last - 1)) other++; if (obeys) have = last; if (bodies) here |= have; } } return true; };
    CHECK(run(40) && !asks); battle = true; CHECK(run(100) && !asks); battle = false; together = false; CHECK(run(100) && !asks && !p.finish()); together = true; // too soon, in battle, alone
    p = Party{}; CHECK(run(60) && asks == 1 && have == 3 && p.returned(t) == -1); CHECK(run(30) && last == 3 && p.returned(t) == 1 && p.returned(t) == -1 && p.note(t)); CHECK(run(500) && !asks);
    p.players(3, 2); CHECK(run(60) && asks == 1 && last == 15); p.players(2, 2); CHECK(run(60) && !asks);                // the players took other characters
    p.players(0, 1); have = 3; p.found(); CHECK(run(1) && !p.finish()); p = Party{}; have = 1; CHECK(run(60) && have == 3);
    p.found(); CHECK(p.pending()); CHECK(p.finish() && run(10) && last == 1 && have == 1 && !p.finish());               // only a menu: the story's party is put back at the end
    p = Party{}; have = 5; CHECK(run(60) && have == 7); have = 13; CHECK(run(60) && have == 15); CHECK(p.finish() && run(5) && have == 13); // the story changed it meanwhile
    p = Party{}; have = 1; CHECK(run(60) && have == 3); have = 15; CHECK(run(60) && !asks && !p.finish() && run(10) && have == 15); // it brought everyone back itself: they stay
    p = Party{}; have = 1; CHECK(run(60) && have == 3); obeys = false; p.players(0, 3); CHECK(run(200) && asks >= 1 && have == 3); obeys = true; CHECK(p.finish() && run(60) && have == 1); // a later change fails
    p = Party{}; have = 1; for (int i = 0; i < 6; i++) { CHECK(run(100)); have = 1; } CHECK(run(100) && !asks && have == 1); // the story insists
    p.found(); CHECK(run(60) && asks == 1 && have == 3); me = 1; CHECK(p.finish() && run(5) && !asks && have == 3 && !p.finish()); // never without the character being played
    me = 0; obeys = false; p = Party{}; have = 1; CHECK(run(2000) && asks == 3); CHECK(Party::command(Party::Set) && Party::command(Party::Leave + 3) && !Party::command(Party::Leave) && !Party::command(Travel::Guard) && other > 0);
    // The party and the bodies are two things. A list with him in it is not enough, and a body without him in it is not either.
    obeys = true; p = Party{}; have = 1; here = 1; leaves = 0; CHECK(run(90) && asks == 1 && have == 3 && here == 3 && p.returned(t) == 1); CHECK(p.finish() && run(10) && have == 1 && here == 1 && leaves == 1 && !p.finish()); // he came, and goes with the session
    p = Party{}; have = 3; here = 1; CHECK(run(60) && asks == 1 && here == 3);                                           // in the party, but nowhere to be seen
    p = Party{}; have = 1; here = 1; bodies = false; other = 0; CHECK(run(60) && asks == 1 && have == 3 && p.returned(t) == -1); CHECK(run(120) && other == 1); bodies = true; CHECK(run(200) && here == 3 && p.returned(t) == 1); // the other way next
    p = Party{}; have = 0; CHECK(run(200) && !asks); have = 1; CHECK(run(60) && asks == 1);                             // no answer yet
    // Chapter 13 leaves them standing, tied. He is untied once he is in the party, and only then given to a player. At the end the chapter ties them again.
    p = Party{}; have = 1; here = 15; frees = parks = leaves = 0; CHECK(run(60) && have == 3 && frees == 1 && p.returned(t) == -1 && !parks); CHECK(run(30) && p.returned(t) == 1 && run(300) && frees == 1); CHECK(p.finish() && run(10) && have == 1 && parks == 1 && !leaves && !p.finish());
    p = Party{}; p.players(0, 2); have = 11; here = 15; CHECK(run(60) && have == 15 && frees == 2 && p.finish() && run(10) && have == 11 && parks == 2);
    p = Party{}; have = 1; here = 1; frees = parks = 0; CHECK(run(90) && have == 3 && !frees && p.finish() && run(10) && !parks && here == 1);
    p = Party{}; have = 1; here = 1; leaves = 0; CHECK(run(60) && here == 3); me = 1; CHECK(p.finish() && run(10) && here == 3 && !leaves); me = 0; // never the character being played
    return 0;
}
// Two real links on this PC: names arrive, forged and replayed messages do not.
static int names() {
    uint8_t key[16] = {1, 2, 3}, wrong[16] = {9}; static Link host, guest, thief; const uint32_t here = htonl(0x7F000001); Pose p{}; p.ms = 1;
    CHECK(host.open(false, here, key) && guest.open(true, here, key) && thief.open(true, here, wrong));
    strcpy(host.me.name, "Nyx"); strcpy(guest.me.name, "Crowe\n"); host.me.character = 0; host.me.wants = 2; guest.me.character = 1; guest.me.wants = 9; host.where = Where::Map; guest.where = Where::Title;
    for (int i = 0; i < 40; i++) { p.ms += 100; guest.exchange(p); thief.exchange(p); Sleep(5); host.exchange(p); Sleep(5); }
    CHECK(host.connected() && host.friendKnown && guest.friendKnown && !thief.friendKnown && !strcmp(guest.other.name, "Nyx") && !strcmp(host.other.name, "Crowe"));
    CHECK(guest.other.character == 0 && guest.other.wants == 2 && host.other.character == 1 && host.other.wants == 255);
    CHECK(host.friendWhere == Where::Title && guest.friendWhere == Where::Map);
    host.close(); guest.close(); thief.close(); return 0;
}
// A save crosses the link: only when the host agrees, whole, in spite of loss, and refused if it was changed.
static int stories() {
    CHECK(Story::slotOf(L"C:\\x\\gameplay\\slot12\\gameplay0.save") == 12 && Story::slotOf(L"C:\\slot2\\gameplay0.save") == 2 && Story::slotOf(L"C:\\slot\\gameplay0.save") < 0 && Story::slotOf(L"C:\\x2\\gameplay0.save") < 0 && Story::slotOf(L"C:\\slot1\\universal_data.save") < 0);
    static Share host, guest; Note n; std::vector<uint8_t> save(3215797); unsigned seed = 7; for (auto& b : save) b = uint8_t((seed = seed * 1664525 + 1013904223) >> 24);
    static uint8_t piece[Share::Piece];
    const auto run = [&](int updates, int loss, bool harm) {
        for (int64_t t = 1000; updates--; t += 100) {
            if (guest.next(true, t, n) && int((seed = seed * 1664525 + 1013904223) >> 25) >= loss) {
                host.heard(false, n); const Note want = n;
                if (n.kind == Note::Need) for (uint32_t i = 0; i < uint32_t(Share::Span); i++) if (want.bits[i / 8] >> i % 8 & 1 && host.piece(want.id, want.base + i, piece)) {
                    if (harm) piece[5] ^= 1;
                    if (int((seed = seed * 1664525 + 1013904223) >> 25) >= loss) guest.arrived(want.id, want.base + i, piece);
                }
            }
            if (host.next(false, t, n)) guest.heard(true, n);
        }
    };
    run(20, 0, false); CHECK(guest.guest() == Share::Guest::Off && host.host() == Share::Host::Quiet);
    guest.ask(5); run(20, 0, false); CHECK(host.host() == Share::Host::Asked && guest.guest() == Share::Guest::Asking && !host.piece(5, 0, piece)); // nothing leaves before the answer
    host.refuse(); run(5, 0, false); CHECK(guest.guest() == Share::Guest::Refused && guest.take().empty());
    host.give(save, 7); CHECK(host.host() == Share::Host::Refused);          // no is no, until a new question
    guest.ask(6); run(5, 0, false); host.give({}, 0); run(5, 0, false); CHECK(guest.guest() == Share::Guest::NoSave);
    guest.ask(7); run(5, 0, false); host.give(save, 7); run(60, 0, false); CHECK(guest.guest() == Share::Guest::Ready && guest.take() == save && guest.slot() == 7 && host.host() == Share::Host::Sent);
    guest.ask(8); run(5, 0, false); host.give(save, 7); run(600, 25, false); CHECK(guest.guest() == Share::Guest::Ready && guest.take() == save); // a fifth of everything lost
    guest.ask(9); run(5, 0, false); host.give(save, 7); run(60, 0, true); CHECK(guest.guest() == Share::Guest::Damaged && guest.take().empty());
    return 0;
}
int main(int c, char** v) {
    if (c > 1) return trace(!strcmp(v[1], "place"));
    AddVectoredExceptionHandler(1, onFault);
    alignas(16) Vec slot{0, 5, 0, 9}, want{0, 5, 0, 9}, next{1, 2, 3, 9}, got{};
    CHECK(lt_swap(&slot, &want, &next) == 1 && !memcmp(&slot, &next, 16));
    CHECK(lt_swap(&slot, &want, &next) == 0);                 // someone else got there first
    CHECK(lt_copy(&got, &slot, 16) && !memcmp(&got, &slot, 16));
    auto* p = static_cast<char*>(VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD old; VirtualProtect(p + 4096, 4096, PAGE_NOACCESS, &old);
    CHECK(lt_copy(&got, p + 4080, 16) == 1);
    CHECK(lt_copy(&got, p + 4090, 16) == 0);                  // faults half way through
    CHECK(lt_swap(p + 4096, &want, &next) == 0);
    CHECK(lt_store12(p + 4096, &next) == 0);
    VirtualFree(p, 0, MEM_RELEASE);
    CHECK(lt_copy(&got, p, 16) == 0 && lt_swap(p, &want, &next) == 0);
    uint32_t ip; uint8_t key[16], back[16]; char text[64] = "LT9-192.168.1.20-";
    for (int i = 0; i < 16; i++) key[i] = uint8_t(i * 37 + 200);
    encodeKey(key, text + strlen(text));
    CHECK(decodeInvite(text, ip, back) && !memcmp(key, back, 16));
    CHECK(!decodeInvite("LT9-1.2.3.4-AAAAAAAAAAAAAAAAAAAAAA==", ip, back)); // public address
    CHECK(!decodeInvite("LT8-10.0.0.1-AAAAAAAAAAAAAAAAAAAAAA==", ip, back));
    CHECK(!decodeInvite("LT9-10.0.0.1-AAAA", ip, back));
    CHECK(wrap(181) == -179 && wrap(-181) == 179);
    if (rosterRules() || trips() || parties() || words() || stories() || names()) return 1;
    puts("PASS character rules, the story's party, trips to a friend, 3000 random sessions settle, atomic inbox write, fault recovery, invites, wording, names, controller, a shared save");
    return 0;
}
