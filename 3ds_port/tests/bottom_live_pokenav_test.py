#!/usr/bin/env python3
"""Checks for the live PokéNav (#299, 3ds_bottom_livenav.inc).

No Pokemon ROM or devkitARM is needed. The list ordering is compiled from the
production function with synthetic values; the rest are source checks that
keep the view read-only and its one action behind the game's own PokéNav.
"""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "3ds_port/src"
livenav = (SRC / "3ds_bottom_livenav.inc").read_text(encoding="utf-8")
actions = (SRC / "3ds_bottom_actions.inc").read_text(encoding="utf-8")
snapshot = (SRC / "3ds_bottom_snapshot.inc").read_text(encoding="utf-8")
extras = (SRC / "3ds_extras.c").read_text(encoding="utf-8")
ui = (SRC / "3ds_bottom_ui.c").read_text(encoding="utf-8")

# Off by default, and only for the field with the dock up (NativeKind).
assert re.search(r'"live_pokenav", 2, 0, gCtrExtrasOffOn', extras)
assert 'if (s->screen == SCR_POKENAV && CtrExtras_Get("live_pokenav") == 1)' in snapshot
assert "LiveNav_Reset();" in ui  # soft reset drops every selection and hand-off


def body(source, signature):
    start = source.index(signature)
    end = source.index("\n}\n", start) + 3
    return source[start:end]


# Reading and drawing never run or steer the game's PokéNav, and never write
# the save: the snapshot, the draw and the taps only read it.
for name in ("static void SnapshotLiveNav(ViewState *s)", "static void DrawLiveNav(const ViewState *s)",
             "static void LiveNavTap(u8 id)", "static void LiveNavBuildList(bool8 ribbons, u8 category)"):
    fn = body(livenav, name)
    for forbidden in ("NavStart", "NavPress", "OpenGameScreen", "StartPlan", "SetMonData", "SetBoxMonData",
                      "CtrPokenav_", "sInjected", "PressOnce"):
        assert forbidden not in fn, (name, forbidden)

# The one action (a call) is handed to the game's PokéNav, only from the field
# when it is idle, and given up rather than left waiting.
handoff = body(actions, "static void LiveNavHandoff(u8 mode)")
assert "OpenGameScreen(SCR_POKENAV)" in handoff
assert "FieldIdle()" in handoff and "ScriptContext_IsEnabled()" in handoff
assert "gMain.inBattle" in handoff and "sLnStepFrames > 600" in handoff
assert handoff.count("sLnHandoffEntry = LN_NO_HANDOFF") >= 3
assert "sLnHandoffEntry = sLnMcSel;" in body(livenav, "static void LiveNavTap(u8 id)")

# The ribbons' and SEARCH's order: most first, ties in the order met, ranks
# shared by equal values (pokenav_conditions_search_results.c).
add = body(livenav, "static void LiveNavListAdd(u8 box, u8 place, u8 value)")
rank = re.search(r"    for \(u16 i = 0; i < sLnListCount; \+\+i\)\n.*?\n", livenav).group(0)
program = r'''
#include <assert.h>
typedef unsigned char u8;
typedef unsigned short u16;
static struct { u8 box, place, value; u16 rank; } sLnList[64];
static u16 sLnListCount;
''' + add + r'''
static void Rank(void)
{
''' + rank + r'''}
int main(void)
{
    static const u8 values[] = {10, 40, 10, 255, 40, 0};
    static const u16 ranks[] = {1, 2, 2, 4, 4, 6};

    for (int i = 0; i < 6; ++i)
        LiveNavListAdd(0, i, values[i]);
    Rank();
    assert(sLnListCount == 6);
    for (int i = 0; i < 6; ++i)
    {
        assert(sLnList[i].rank == ranks[i]);
    }
    /* 255, 40 (2nd), 40 (5th), 10 (1st), 10 (3rd), 0. */
    assert(sLnList[0].place == 3 && sLnList[1].place == 1 && sLnList[2].place == 4);
    assert(sLnList[3].place == 0 && sLnList[4].place == 2 && sLnList[5].place == 5);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / "live_nav.c"
    exe = Path(tmp) / "live_nav"
    src.write_text(program, encoding="utf-8")
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("live PokéNav: ok")
