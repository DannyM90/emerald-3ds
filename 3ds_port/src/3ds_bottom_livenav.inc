/* Part of 3ds_bottom_ui.c: the PokéNav browsed while walking (#299). */

/* ------------------------------------------------------------------------ */
/* LIVE POKéNAV                                                             */
/* ------------------------------------------------------------------------ */

/*
 * With LIVE POKéNAV on (OPTIONS > LIVE, off by default) the POKéNAV button
 * does not start the game's PokéNav. The bottom screen draws its screens
 * itself in the game window's place, from the save, with the game's own art,
 * and the field keeps running on the top screen: the main menu, CONDITION
 * (the party's graphs and SEARCH), MATCH CALL's list and RIBBONS.
 *
 * Nothing here writes to the save or runs a PokéNav task. Making a call is
 * the one action: CALL hands off to the real PokéNav (LiveNavHandoff in
 * 3ds_bottom_actions.inc), once the field is idle, and steers it to the
 * trainer chosen here, so the call is the game's own.
 *
 * Positions below are the GBA's 240x160 PokéNav screen; DrawLiveNav moves
 * them into the game window (CTR_BOTTOM_WIN_X/Y).
 */

/* pokenav_menu_handler.c's main menu options; HOENN MAP is left out, the
 * dock's MAP is the map. */
enum { LN_OPT_MAP, LN_OPT_CONDITION, LN_OPT_MATCH_CALL, LN_OPT_RIBBONS, LN_OPT_SWITCH_OFF };
/* The CONDITION menu's options. */
enum { LN_COND_PARTY, LN_COND_SEARCH, LN_COND_CANCEL, LN_COND_COUNT };
/* SEARCH's menu: the five categories, then CANCEL. */
#define LN_SEARCH_CANCEL CONTEST_CATEGORIES_COUNT
#define LN_NO_ENTRY 0xFF
#define LN_PARTY_BOX TOTAL_BOXES_COUNT
#define LN_RIB_NONE 0xFF
/* pokenav_ribbons_summary.c's grid: nine to a row, the gift ribbons on the
 * row after the normal ones. */
#define LN_RIBBONS_PER_ROW 9
#define LN_GIFT_ROW (1 + (FIRST_GIFT_RIBBON / LN_RIBBONS_PER_ROW))
#define LN_GIFT_START (LN_RIBBONS_PER_ROW * LN_GIFT_ROW)

/* The taps of this view. Rows use HIT_ROW + n (up to a summary's ribbons). */
enum
{
    LN_HIT_OPTION = 0xA0,  /* + menu option */
    LN_HIT_UP = 0xA8,
    LN_HIT_DOWN,
    LN_HIT_BACK,
    LN_HIT_CALL,
    LN_HIT_BOX_CANCEL,
};

/* What is being looked at; kept while the tab is closed and reopened. */
static u8 sLnView, sLnCursor, sLnCondCursor, sLnSearchCursor, sLnCondSel;
static u8 sLnMcTop, sLnMcSel = LN_NO_ENTRY;
static bool8 sLnMcBox;
static struct PokenavMatchCallEntry sLnMcEntries[MC_HEADER_COUNT + REMATCH_TABLE_ENTRIES];
static u16 sLnMcCount;
static struct { u8 box, place, value; u16 rank; } sLnList[TOTAL_BOXES_COUNT * IN_BOX_COUNT + PARTY_SIZE];
static u16 sLnListCount, sLnTop, sLnSel;
static u8 sLnSearchCat, sLnRibBig = LN_RIB_NONE;
/* A call asked for: the Match Call entry to steer the game's PokéNav to,
 * LN_NO_HANDOFF for none (3ds_bottom_actions.inc). */
#define LN_NO_HANDOFF 0xFFFF
static u16 sLnHandoffEntry = LN_NO_HANDOFF;
/* Where that hand-off is: opening, the menu, the list, the call. */
enum { LN_STEP_OPEN, LN_STEP_MENU, LN_STEP_LIST, LN_STEP_CALL };
static u8 sLnStep, sLnTries;
static u16 sLnStepFrames;

static void LiveNav_Reset(void)
{
    sLnView = LNAV_MENU;
    sLnCursor = sLnCondCursor = sLnSearchCursor = sLnCondSel = 0;
    sLnMcTop = 0;
    sLnMcSel = LN_NO_ENTRY;
    sLnMcBox = FALSE;
    sLnListCount = sLnTop = sLnSel = 0;
    sLnRibBig = LN_RIB_NONE;
    sLnHandoffEntry = LN_NO_HANDOFF;
    sLnStep = LN_STEP_OPEN;
}

/* ------------------------------------------------------------------------ */
/* The PokéNav's art, loaded the first time the view is shown               */
/* ------------------------------------------------------------------------ */

static struct
{
    bool8 tried, ok;
    /* BG layers: tiles, their count, the tilemap; palettes by tilemap slot
     * (navPal: 0 header, 1 message, 2 device outline, 3 dots). */
    u8 *headerTiles, *messageTiles, *deviceTiles, *dotsTiles;
    u32 headerCount, messageCount, deviceCount, dotsCount;
    u16 *headerMap, *messageMap, *deviceMap, *dotsMap;
    Pal navPal[6];
    u8 *optionTiles, *blueLight;
    Pal optionPal[5], leftPal[5], blueLightPal;
    u8 *leftMain, *leftMatchCall, *leftCondition, *leftParty, *leftRibbons, *leftSearch;
    u8 *leftCategory[CONTEST_CATEGORIES_COUNT];
    /* Match Call: 0 header, 1 call window, 2 UI, 3 list window, 4 frame, 5 ball. */
    Pal mcPal[6];
    u8 *mcUiTiles, *mcBall, *arrows, *mcCursor;
    u32 mcUiCount;
    u16 *mcUiMap;
    Pal arrowPal, mcCursorPal;
    /* CONDITION's graph and its sprites. */
    u8 *condTiles, *condBall, *condPlace, *condCancel, *condSparkle;
    u32 condCount;
    u16 *condMap;
    Pal condPal[6], condTextPal, condCancelPal[2], condSparklePal;
    /* SEARCH's results. */
    u8 *searchTiles;
    u32 searchCount;
    u16 *searchMap, *searchPatch;
    Pal searchPal[3];
    /* RIBBONS: the list and the summary, the icons small and big. */
    u8 *ribListTiles, *ribSumTiles, *ribIcons, *ribBigIcons;
    u32 ribListCount, ribSumCount;
    u16 *ribListMap, *ribSumMap;
    Pal ribListPal[3], ribSumPal[2], ribIconPal[5], ribInfoPal;
} sLn;

static void LoadLiveNavArt(void)
{
    u32 size = 0;

    if (sLn.tried)
        return;
    sLn.tried = TRUE;
    sLn.headerTiles = Unlz(gPokenavHeader_Gfx, &size);
    sLn.headerCount = size / 32;
    sLn.headerMap = Unlz(gPokenavHeader_Tilemap, NULL);
    sLn.messageTiles = Unlz(gPokenavMessageBox_Gfx, &size);
    sLn.messageCount = size / 32;
    sLn.messageMap = Unlz(gPokenavMessageBox_Tilemap, NULL);
    sLn.deviceTiles = UnlzFile("pokenav/device_outline.4bpp.lz", &size);
    sLn.deviceCount = size / 32;
    sLn.deviceMap = UnlzFile("pokenav/device_outline_map.bin.lz", NULL);
    sLn.dotsTiles = UnlzFile("pokenav/bg_dots.4bpp.lz", &size);
    sLn.dotsCount = size / 32;
    sLn.dotsMap = UnlzFile("pokenav/bg_dots.bin.lz", NULL);
    PalFile("pokenav/header.gbapal", &sLn.navPal[0], 1, FALSE);
    PalFile("pokenav/message.gbapal", &sLn.navPal[1], 1, FALSE);
    PalFile("pokenav/device_outline.gbapal", &sLn.navPal[2], 1, FALSE);
    PalFile("pokenav/bg_dots.gbapal", &sLn.navPal[3], 1, FALSE);
    sLn.optionTiles = Unlz(gPokenavOptions_Gfx, NULL);
    PalSymbol(gPokenavOptions_Pal, sLn.optionPal, 5);
    sLn.leftMain = UnlzFile("pokenav/left_headers/main_menu.4bpp.lz", NULL);
    sLn.leftMatchCall = UnlzFile("pokenav/left_headers/match_call.4bpp.lz", NULL);
    sLn.leftCondition = UnlzFile("pokenav/left_headers/condition.4bpp.lz", NULL);
    sLn.leftParty = UnlzFile("pokenav/left_headers/party.4bpp.lz", NULL);
    sLn.leftRibbons = UnlzFile("pokenav/left_headers/ribbons.4bpp.lz", NULL);
    sLn.leftSearch = UnlzFile("pokenav/left_headers/search.4bpp.lz", NULL);
    {
        static const char *const names[CONTEST_CATEGORIES_COUNT] = {"cool", "beauty", "cute", "smart", "tough"};

        for (int i = 0; i < CONTEST_CATEGORIES_COUNT; ++i)
        {
            char name[48];

            snprintf(name, sizeof(name), "pokenav/left_headers/%s.4bpp.lz", names[i]);
            sLn.leftCategory[i] = UnlzFile(name, NULL);
        }
    }
    PalFile("pokenav/left_headers/palette.gbapal", sLn.leftPal, 5, FALSE);
    sLn.blueLight = UnlzFile("pokenav/blue_light.4bpp.lz", NULL);
    PalFile("pokenav/blue_light.gbapal", &sLn.blueLightPal, 1, FALSE);

    sLn.mcPal[0] = sLn.navPal[0];
    PalFile("pokenav/match_call/call_window.gbapal", &sLn.mcPal[1], 1, FALSE);
    PalFile("pokenav/match_call/ui.gbapal", &sLn.mcPal[2], 1, FALSE);
    PalFile("pokenav/match_call/list_window.gbapal", &sLn.mcPal[3], 1, FALSE);
    PalFile("pokenav/match_call/window.gbapal", &sLn.mcPal[4], 1, FALSE);
    PalFile("pokenav/match_call/pokeball.gbapal", &sLn.mcPal[5], 1, FALSE);
    sLn.mcUiTiles = UnlzFile("pokenav/match_call/ui.4bpp.lz", &size);
    sLn.mcUiCount = size / 32;
    sLn.mcUiMap = UnlzFile("pokenav/match_call/ui.bin.lz", NULL);
    sLn.mcBall = UnlzFile("pokenav/match_call/pokeball.4bpp.lz", NULL);
    sLn.arrows = UnlzFile("pokenav/list_arrows.4bpp.lz", NULL);
    PalFile("pokenav/list_arrows.gbapal", &sLn.arrowPal, 1, FALSE);
    sLn.mcCursor = UnlzFile("pokenav/match_call/options_cursor.4bpp.lz", NULL);
    PalFile("pokenav/match_call/options_cursor.gbapal", &sLn.mcCursorPal, 1, FALSE);

    sLn.condTiles = Unlz(gPokenavCondition_Gfx, &size);
    sLn.condCount = size / 32;
    sLn.condMap = Unlz(gPokenavCondition_Tilemap, NULL);
    sLn.condPal[0] = sLn.navPal[0];
    PalFile("pokenav/condition/graph.gbapal", &sLn.condPal[1], 1, FALSE);
    PalFile("pokenav/condition/text.gbapal", &sLn.condTextPal, 1, FALSE);
    sLn.condBall = ReadRomfs("pokenav/condition/pokeball.4bpp", NULL);
    sLn.condPlace = ReadRomfs("pokenav/condition/pokeball_placeholder.4bpp", NULL);
    sLn.condCancel = ReadRomfs("pokenav/condition/cancel.4bpp", NULL);
    PalFile("pokenav/condition/cancel.gbapal", sLn.condCancelPal, 2, FALSE);
    sLn.condSparkle = ReadRomfs("pokenav/condition/sparkle.4bpp", NULL);
    PalFile("pokenav/condition/sparkle.gbapal", &sLn.condSparklePal, 1, FALSE);

    sLn.searchTiles = UnlzFile("pokenav/condition/search_results.4bpp.lz", &size);
    sLn.searchCount = size / 32;
    sLn.searchMap = UnlzFile("pokenav/condition/search_results.bin.lz", NULL);
    sLn.searchPal[0] = sLn.navPal[0];
    PalFile("pokenav/condition/search_results.gbapal", &sLn.searchPal[1], 1, FALSE);
    PalFile("pokenav/condition/search_results_list.gbapal", &sLn.searchPal[2], 1, FALSE);
    sLn.searchPatch = ReadRomfs("pokenav/options/options.bin", NULL);

    sLn.ribListTiles = UnlzFile("pokenav/ribbons/list_bg.4bpp.lz", &size);
    sLn.ribListCount = size / 32;
    sLn.ribListMap = UnlzFile("pokenav/ribbons/list_bg.bin.lz", NULL);
    sLn.ribListPal[0] = sLn.navPal[0];
    PalFile("pokenav/ribbons/list_bg.gbapal", &sLn.ribListPal[1], 1, FALSE);
    PalFile("pokenav/ribbons/list_ui.gbapal", &sLn.ribListPal[2], 1, FALSE);
    sLn.ribSumTiles = Unlz(gPokenavRibbonsSummaryBg_Gfx, &size);
    sLn.ribSumCount = size / 32;
    sLn.ribSumMap = Unlz(gPokenavRibbonsSummaryBg_Tilemap, NULL);
    sLn.ribSumPal[0] = sLn.navPal[0];
    PalSymbol(gPokenavRibbonsSummaryBg_Pal, &sLn.ribSumPal[1], 1);
    sLn.ribIcons = UnlzFile("pokenav/ribbons/icons.4bpp.lz", NULL);
    sLn.ribBigIcons = UnlzFile("pokenav/ribbons/icons_big.4bpp.lz", NULL);
    for (int i = 0; i < 5; ++i)
    {
        char name[40];

        snprintf(name, sizeof(name), "pokenav/ribbons/icons%d.gbapal", i + 1);
        PalFile(name, &sLn.ribIconPal[i], 1, FALSE);
    }
    PalFile("pokenav/ribbons/mon_info.gbapal", &sLn.ribInfoPal, 1, FALSE);
    /* The screens all stand on these; without them the game's PokéNav is used. */
    sLn.ok = sLn.headerTiles && sLn.headerMap && sLn.dotsTiles && sLn.dotsMap && sLn.deviceTiles && sLn.deviceMap
          && sLn.optionTiles && sLn.mcUiTiles && sLn.mcUiMap && sLn.condTiles && sLn.condMap;
}

/* The front picture of the Pokémon on show (as LoadSpecialPokePic loads it:
 * Unown's letter, Spinda's spots) and its palette; its first frame is drawn. */
static struct
{
    bool8 valid;
    u16 species;
    u32 personality;
    u8 tiles[MON_PIC_SIZE * MAX_MON_PIC_FRAMES];
    Pal pal;
} sLnPic;

static void LiveNavPic(u16 species, u32 otId, u32 personality)
{
    u16 *raw;

    if (sLnPic.valid && sLnPic.species == species && sLnPic.personality == personality)
        return;
    sLnPic.valid = FALSE;
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;
    LoadSpecialPokePic(&gMonFrontPicTable[species], sLnPic.tiles, species, personality, TRUE);
    raw = Unlz(GetMonSpritePalFromSpeciesAndPersonality(species, otId, personality), NULL);
    if (!raw)
        return;
    ToPals(&sLnPic.pal, raw, 1);
    free(raw);
    sLnPic.species = species;
    sLnPic.personality = personality;
    sLnPic.valid = TRUE;
}

/* ------------------------------------------------------------------------ */
/* What it shows, read from the save                                        */
/* ------------------------------------------------------------------------ */

/* The main menu's options, by the flags pokenav_menu_handler.c reads. */
static u8 LiveNavOptions(u8 *options)
{
    u8 n = 0;

    options[n++] = LN_OPT_CONDITION;
    if (FlagGet(FLAG_ADDED_MATCH_CALL_TO_POKENAV))
    {
        options[n++] = LN_OPT_MATCH_CALL;
        if (FlagGet(FLAG_SYS_RIBBON_GET))
            options[n++] = LN_OPT_RIBBONS;
    }
    options[n++] = LN_OPT_SWITCH_OFF;
    return n;
}

/* LoopedTask_BuildMatchCallList: the special trainers enabled, then the
 * registered rematch trainers, in the game's own order. */
static void LiveNavBuildMatchCall(void)
{
    sLnMcCount = 0;
    for (int i = 0; i < MC_HEADER_COUNT; ++i)
        if (MatchCall_GetEnabled(i))
            sLnMcEntries[sLnMcCount++] = (struct PokenavMatchCallEntry){TRUE, MatchCall_GetMapSec(i), i};
    for (int i = 0; i < REMATCH_TABLE_ENTRIES; ++i)
        if (!MatchCall_HasRematchId(i) && IsRematchEntryRegistered(i))
            sLnMcEntries[sLnMcCount++] = (struct PokenavMatchCallEntry){FALSE, GetMatchTableMapSectionId(i), i};
}

/* ShouldDrawRematchPokeballIcon. */
static bool8 LiveNavRematch(const struct PokenavMatchCallEntry *e)
{
    int index = e->isSpecialTrainer ? (int)MatchCall_GetRematchTableIdx(e->headerId) : e->headerId;

    return index != REMATCH_TABLE_ENTRIES && gSaveBlock1Ptr->trainerRematches[index] != 0;
}

/* AreAnyTrainerRematchesNearby: the main menu's blue light. */
static bool8 LiveNavRematchNearby(void)
{
    for (int i = 0; i < REMATCH_TABLE_ENTRIES; ++i)
        if (GetMatchTableMapSectionId(i) == gMapHeader.regionMapSectionId && IsRematchEntryRegistered(i)
         && gSaveBlock1Ptr->trainerRematches[i])
            return TRUE;
    return FALSE;
}

static struct BoxPokemon *LiveNavMon(u16 index)
{
    return sLnList[index].box == LN_PARTY_BOX ? &gPlayerParty[sLnList[index].place].box
                                              : GetBoxedMonPtr(sLnList[index].box, sLnList[index].place);
}

/* Into the list, after every entry with as much or more: ties keep their
 * order, as the game inserts them. */
static void LiveNavListAdd(u8 box, u8 place, u8 value)
{
    u16 i = sLnListCount;

    while (i > 0 && sLnList[i - 1].value < value)
    {
        sLnList[i] = sLnList[i - 1];
        --i;
    }
    sLnList[i].box = box;
    sLnList[i].place = place;
    sLnList[i].value = value;
    ++sLnListCount;
}

static u8 LiveNavCondition(struct BoxPokemon *mon, u8 category)
{
    static const u8 data[CONTEST_CATEGORIES_COUNT] = {MON_DATA_COOL, MON_DATA_BEAUTY, MON_DATA_CUTE, MON_DATA_SMART,
                                                      MON_DATA_TOUGH};

    return GetBoxMonData(mon, data[category]);
}

/*
 * RIBBONS (pokenav_ribbons_list.c): the party's and the boxes' Pokémon with
 * ribbons, most first. SEARCH (pokenav_conditions_search_results.c): every
 * Pokémon of the party (no eggs) and the boxes, most of the category first,
 * equal values sharing a rank. Built once, when the list opens.
 */
static void LiveNavBuildList(bool8 ribbons, u8 category)
{
    sLnListCount = 0;
    for (int i = 0; i < PARTY_SIZE; ++i)
    {
        struct Pokemon *mon = &gPlayerParty[i];

        if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES))
            break;
        if (GetMonData(mon, MON_DATA_SANITY_IS_EGG) || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
            continue;
        if (!ribbons)
            LiveNavListAdd(LN_PARTY_BOX, i, LiveNavCondition(&mon->box, category));
        else if (GetMonData(mon, MON_DATA_RIBBON_COUNT) != 0)
            LiveNavListAdd(LN_PARTY_BOX, i, GetMonData(mon, MON_DATA_RIBBON_COUNT));
    }
    for (int box = 0; box < TOTAL_BOXES_COUNT; ++box)
        for (int place = 0; place < IN_BOX_COUNT; ++place)
        {
            struct BoxPokemon *mon;

            if (!CheckBoxMonSanityAt(box, place))
                continue;
            mon = GetBoxedMonPtr(box, place);
            if (!ribbons)
                LiveNavListAdd(box, place, LiveNavCondition(mon, category));
            else if (GetBoxMonData(mon, MON_DATA_RIBBON_COUNT) != 0)
                LiveNavListAdd(box, place, GetBoxMonData(mon, MON_DATA_RIBBON_COUNT));
        }
    for (u16 i = 0; i < sLnListCount; ++i)
        sLnList[i].rank = i > 0 && sLnList[i].value == sLnList[i - 1].value ? sLnList[i - 1].rank : i + 1;
    sLnTop = sLnSel = 0;
}

/* The party's Pokémon the CONDITION screen lists (no eggs), by slot. */
static u8 LiveNavCondSlots(u8 *slots)
{
    u8 n = 0;

    for (int i = 0; i < PARTY_SIZE && i < gPlayerPartyCount; ++i)
        if (GetMonData(&gPlayerParty[i], MON_DATA_SPECIES) != SPECIES_NONE && !GetMonData(&gPlayerParty[i], MON_DATA_IS_EGG))
            slots[n++] = i;
    return n;
}

/* A Pokémon's name, gender, level, conditions and picture, for the graph or
 * the ribbons' summary. */
static void LiveNavMonInfo(LiveNavView *v, struct BoxPokemon *mon)
{
    u16 species = GetBoxMonData(mon, MON_DATA_SPECIES);

    GetBoxMonData(mon, MON_DATA_NICKNAME, v->nick);
    StringGet_Nickname(v->nick);
    v->gender = GetBoxMonGender(mon);
    /* A Nidoran named as its species shows no sign (its name has it). */
    if ((species == SPECIES_NIDORAN_M || species == SPECIES_NIDORAN_F)
     && StringCompare(v->nick, gSpeciesNames[species]) == 0)
        v->gender = MON_GENDERLESS;
    v->level = GetLevelFromBoxMonExp(mon);
    v->conditions[CONDITION_COOL] = GetBoxMonData(mon, MON_DATA_COOL);
    v->conditions[CONDITION_TOUGH] = GetBoxMonData(mon, MON_DATA_TOUGH);
    v->conditions[CONDITION_SMART] = GetBoxMonData(mon, MON_DATA_SMART);
    v->conditions[CONDITION_CUTE] = GetBoxMonData(mon, MON_DATA_CUTE);
    v->conditions[CONDITION_BEAUTY] = GetBoxMonData(mon, MON_DATA_BEAUTY);
    v->sheen = GetBoxMonData(mon, MON_DATA_SHEEN);
    LiveNavPic(species, GetBoxMonData(mon, MON_DATA_OT_ID), GetBoxMonData(mon, MON_DATA_PERSONALITY));
    v->picSpecies = sLnPic.valid ? sLnPic.species : SPECIES_NONE;
    v->picPersonality = sLnPic.valid ? sLnPic.personality : 0;
}

/* A summary's ribbons, as GetMonRibbons lists them: CHAMPION, each
 * contest's ranks, the four WINNING ones, then the gift ones. */
static void LiveNavRibbons(LiveNavView *v, struct BoxPokemon *mon)
{
    static const u8 contestBase[] = {COOL_RIBBON_NORMAL, BEAUTY_RIBBON_NORMAL, CUTE_RIBBON_NORMAL,
                                     SMART_RIBBON_NORMAL, TOUGH_RIBBON_NORMAL};
    u32 ribbons = GetBoxMonData(mon, MON_DATA_RIBBONS);

    if (ribbons & 1)
        v->ribIds[v->ribIdCount++] = CHAMPION_RIBBON;
    for (int c = 0; c < 5; ++c)
        for (int n = 0; n < (int)((ribbons >> (1 + 3 * c)) & 7) && n < 4; ++n)
            v->ribIds[v->ribIdCount++] = contestBase[c] + n;
    for (int b = 0; b < 4; ++b)
        if (ribbons & (1 << (16 + b)))
            v->ribIds[v->ribIdCount++] = WINNING_RIBBON + b;
    for (int b = 0; b < 7; ++b)
        if (ribbons & (1 << (20 + b)))
            v->ribGift[v->ribGiftCount++] = FIRST_GIFT_RIBBON + b;
}

/* Keeps a list's first row so that the one picked is on show. */
static void LiveNavShowSel(void)
{
    if (sLnSel < sLnTop)
        sLnTop = sLnSel;
    else if (sLnSel >= sLnTop + LNAV_ROWS)
        sLnTop = sLnSel - (LNAV_ROWS - 1);
}

static void SnapshotLiveNav(ViewState *s)
{
    LiveNavView *v = &s->nv;

    LoadLiveNavArt();
    v->ok = sLn.ok;
    v->view = sLnView;
    switch (sLnView)
    {
    case LNAV_MENU:
        v->optionCount = LiveNavOptions(v->options);
        if (sLnCursor >= v->optionCount)
            sLnCursor = 0;
        v->cursor = sLnCursor;
        v->light = FlagGet(FLAG_ADDED_MATCH_CALL_TO_POKENAV) && LiveNavRematchNearby();
        break;
    case LNAV_CONDITION_MENU:
        v->optionCount = LN_COND_COUNT;
        for (int i = 0; i < LN_COND_COUNT; ++i)
            v->options[i] = i;
        v->cursor = sLnCondCursor;
        break;
    case LNAV_SEARCH_MENU:
        v->optionCount = LN_SEARCH_CANCEL + 1;
        for (int i = 0; i <= LN_SEARCH_CANCEL; ++i)
            v->options[i] = i;
        v->cursor = sLnSearchCursor;
        break;
    case LNAV_CONDITION:
    {
        u8 slots[PARTY_SIZE];

        v->count = LiveNavCondSlots(slots);
        if (sLnCondSel > v->count)
            sLnCondSel = 0;
        v->sel = sLnCondSel;
        if (v->sel < v->count)
            LiveNavMonInfo(v, &gPlayerParty[slots[v->sel]].box);
        break;
    }
    case LNAV_MATCH_CALL:
        LiveNavBuildMatchCall();
        if (sLnMcSel != LN_NO_ENTRY && sLnMcSel >= sLnMcCount)
            sLnMcSel = LN_NO_ENTRY, sLnMcBox = FALSE;
        if (sLnMcTop + LNAV_ROWS > sLnMcCount)
            sLnMcTop = sLnMcCount > LNAV_ROWS ? sLnMcCount - LNAV_ROWS : 0;
        v->count = sLnMcCount;
        v->top = sLnMcTop;
        for (int i = 0; i < LNAV_ROWS && sLnMcTop + i < sLnMcCount; ++i)
        {
            const struct PokenavMatchCallEntry *e = &sLnMcEntries[sLnMcTop + i];

            v->rows[i] = e->headerId | (e->isSpecialTrainer ? 0x8000 : 0);
            if (LiveNavRematch(e))
                v->rowFlags |= 1 << i;
        }
        v->sel = sLnMcSel;
        v->box = sLnMcBox;
        v->mapsec = sLnMcSel != LN_NO_ENTRY ? sLnMcEntries[sLnMcSel].mapSec : MAPSEC_NONE;
        v->battles = GetGameStat(GAME_STAT_TRAINER_BATTLES);
        if (v->battles > 99999)
            v->battles = 99999;
        break;
    case LNAV_RIBBONS:
    case LNAV_RIBBON_SUMMARY:
    case LNAV_SEARCH_RESULTS:
    case LNAV_SEARCH_CONDITION:
        if (sLnTop + LNAV_ROWS > sLnListCount)
            sLnTop = sLnListCount > LNAV_ROWS ? sLnListCount - LNAV_ROWS : 0;
        if (sLnSel >= sLnListCount)
            sLnSel = 0;
        v->top = sLnTop;
        v->count = sLnListCount;
        v->sel = sLnSel;
        v->category = sLnSearchCat;
        for (int i = 0; i < LNAV_ROWS && sLnTop + i < sLnListCount; ++i)
        {
            v->rows[i] = sLnList[sLnTop + i].box << 8 | sLnList[sLnTop + i].place;
            v->rowValue[i] = sLnView == LNAV_RIBBONS ? sLnList[sLnTop + i].value : sLnList[sLnTop + i].rank;
        }
        if (sLnListCount == 0)
            break;
        if (sLnView == LNAV_RIBBON_SUMMARY)
        {
            struct BoxPokemon *mon = LiveNavMon(sLnSel);

            LiveNavMonInfo(v, mon);
            LiveNavRibbons(v, mon);
            v->ribBig = sLnRibBig;
        }
        else if (sLnView == LNAV_SEARCH_CONDITION)
        {
            LiveNavMonInfo(v, LiveNavMon(sLnSel));
            v->box = sLnList[sLnSel].box;
            v->rank = sLnList[sLnSel].rank;
        }
        else if (sLnView == LNAV_SEARCH_RESULTS)
            v->rank = sLnList[sLnSel].rank;
        break;
    }
}

/* ------------------------------------------------------------------------ */
/* Drawing it, as pokenav_*.c draws it on the GBA                           */
/* ------------------------------------------------------------------------ */

/* GBA screen rows to the bottom screen's: the game window's. */
#define LNY(y) ((y) + CTR_BOTTOM_WIN_Y)

/* A BG layer: its tilemap's rows from sy, entries in palette slots < 6. */
static void LnLayer(const u8 *tiles, u32 count, const u16 *map, int sy, int rows, const Pal *pals, int tileBase)
{
    if (!tiles || !map)
        return;
    for (int ty = 0; ty < rows; ++ty)
        for (int tx = 0; tx < 30; ++tx)
        {
            u16 e = map[(sy + ty) * 32 + tx];
            int tile = (e & 0x3FF) - tileBase;

            if (tile >= 0 && (u32)tile < count && (e >> 12) < 6)
                DrawTile(tiles + tile * 32, tx * 8, LNY(ty * 8), pals[e >> 12].c, (e >> 10) & 1, (e >> 11) & 1);
        }
}

/* The dots (BG3) under the whole screen; purple in the CONDITION screens
 * (ChangeBgDotsColorToPurple: colours 7 and 8 as 1 and 2). */
static void LnDots(bool8 purple)
{
    Pal dots = sLn.navPal[3];

    if (purple)
    {
        dots.c[1] = sLn.navPal[3].c[7];
        dots.c[2] = sLn.navPal[3].c[8];
    }
    for (int ty = 0; ty < 20; ++ty)
        for (int tx = 0; tx < 30; ++tx)
        {
            u16 e = sLn.dotsMap[ty * 32 + tx];

            if ((e & 0x3FF) < sLn.dotsCount)
                DrawTile(sLn.dotsTiles + (e & 0x3FF) * 32, tx * 8, LNY(ty * 8), dots.c, (e >> 10) & 1, (e >> 11) & 1);
        }
}

/* A left header: two 64x32 sprites, the second from tile 32. */
static void LnLeftHeader(const u8 *tiles, const Pal *pal, int y)
{
    if (!tiles)
        return;
    DrawSprite(tiles, 8, 4, 0, LNY(y), pal->c);
    DrawSprite(tiles + 32 * 32, 8, 4, 64, LNY(y), pal->c);
}

/* A sub-header: two 32x16 sprites under the main one. */
static void LnSubHeader(const u8 *tiles, const Pal *pal, int y)
{
    if (!tiles)
        return;
    DrawSprite(tiles, 4, 2, 0, LNY(y), pal->c);
    DrawSprite(tiles + 8 * 32, 4, 2, 32, LNY(y), pal->c);
}

/* The top header (BG0 from row 4) and the help bar's empty window. */
static void LnTopHeader(const Pal *pals)
{
    LnLayer(sLn.headerTiles, sLn.headerCount, sLn.headerMap, 4, 20, pals, 0);
    FillRect(8, LNY(144), 128, 16, sLn.navPal[0].c[4]);
    FillRect(8, LNY(144), 128, 1, sLn.navPal[0].c[5]);
}

/* A palette lighter by `level` sixteenths (BLDCNT lighten): RGB565. */
static void LnLighten(Pal *dst, const Pal *src, int level)
{
    for (int i = 0; i < 16; ++i)
    {
        u16 c = src->c[i];
        int r = c >> 11, g = (c >> 5) & 63, b = c & 31;

        r += (31 - r) * level / 16;
        g += (63 - g) * level / 16;
        b += (31 - b) * level / 16;
        dst->c[i] = (r << 11) | (g << 5) | b;
    }
}

/* Text with the list's CLEAR_TO codes (BufferMatchCallNameAndDesc). */
static void LnText(const Font *font, const u8 *str, int x, int y, u16 fg, u16 sh)
{
    int left = x;

    while (str && *str != EOS)
    {
        u16 g;

        if (*str == EXT_CTRL_CODE_BEGIN && (str[1] == EXT_CTRL_CODE_CLEAR || str[1] == EXT_CTRL_CODE_CLEAR_TO))
        {
            x = str[1] == EXT_CTRL_CODE_CLEAR ? x + str[2] : left + str[2];
            str += 3;
            continue;
        }
        g = NextGlyph(&str);
        if (g == 0xFFFF)
            break;
        if (g == 0xFFFE)
        {
            x = left;
            y += font->lineHeight;
            continue;
        }
        x += DrawGlyph(font, g, x, y, fg, sh);
    }
}

/* An option of a PokéNav menu: its label in options.4bpp, its palette row,
 * its description (pokenav_menu_handler_gfx.c). */
typedef struct
{
    u16 tile;
    u8 pal;
    const u8 *description;
} LnOption;

static const LnOption sLnMainOptions[] = {
    [LN_OPT_MAP]        = {0x000, 0, gText_CheckMapOfHoenn},
    [LN_OPT_CONDITION]  = {0x020, 1, gText_CheckPokemonInDetail},
    [LN_OPT_MATCH_CALL] = {0x040, 4, gText_CallRegisteredTrainer},
    [LN_OPT_RIBBONS]    = {0x060, 2, gText_CheckObtainedRibbons},
    [LN_OPT_SWITCH_OFF] = {0x080, 3, gText_PutAwayPokenav},
};
static const LnOption sLnSearchOptions[] = {
    [CONTEST_CATEGORY_COOL]   = {0x0E0, 4, gText_FindCoolPokemon},
    [CONTEST_CATEGORY_BEAUTY] = {0x100, 1, gText_FindBeautifulPokemon},
    [CONTEST_CATEGORY_CUTE]   = {0x120, 2, gText_FindCutePokemon},
    [CONTEST_CATEGORY_SMART]  = {0x140, 0, gText_FindSmartPokemon},
    [CONTEST_CATEGORY_TOUGH]  = {0x160, 0, gText_FindToughPokemon},
    [LN_SEARCH_CANCEL]        = {0x180, 3, gText_ReturnToConditionMenu},
};
/* The categories' headers' palette rows (left_headers/palette.gbapal). */
static const u8 sLnCategoryPal[CONTEST_CATEGORIES_COUNT] = {4, 1, 2, 0, 0};
static const LnOption sLnConditionOptions[] = {
    [LN_COND_PARTY]  = {0x0A0, 1, gText_CheckPartyPokemonInDetail},
    [LN_COND_SEARCH] = {0x0C0, 1, gText_CheckAllPokemonInDetail},
    [LN_COND_CANCEL] = {0x180, 3, gText_ReturnToPokenavMenu},
};

/*
 * A PokéNav menu: the dots, the device, the options from yStart every
 * deltaY (the one picked 10 px left and lit), the blue light, the
 * description box, the left header, the top header.
 */
static void LnMenu(const ViewState *s, const LnOption *table, int yStart, int deltaY, const u8 *leftHeader,
                   const Pal *leftPal, bool8 purple)
{
    const LiveNavView *v = &s->nv;
    const Pal *box = &sLn.navPal[1];
    const u8 *description = table[v->options[v->cursor]].description;

    LnDots(purple);
    LnLayer(sLn.deviceTiles, sLn.deviceCount, sLn.deviceMap, 0, 20, sLn.navPal, 0);
    for (int i = 0; i < v->optionCount; ++i)
    {
        const LnOption *option = &table[v->options[i]];
        bool8 picked = i == v->cursor;
        int x = picked ? 114 : 124, y = yStart - 8 + deltaY * i;
        Pal pal = sLn.optionPal[option->pal];

        if (picked)
            LnLighten(&pal, &sLn.optionPal[option->pal], 4);
        for (int j = 0; j < 4; ++j)
            DrawSprite(sLn.optionTiles + (option->tile + 8 * j) * 32, 4, 2, x + 32 * j,
                       LNY(y + (s->pressed == LN_HIT_OPTION + i)), pal.c);
        AddHit(112, LNY(y - 2), 128, deltaY, LN_HIT_OPTION + i);
    }
    if (v->light && sLn.blueLight)
        DrawSprite(sLn.blueLight, 4, 2, 0, LNY(88), sLn.blueLightPal.c);
    /* The message box (BG1) and its description, at (3, 17). */
    LnLayer(sLn.messageTiles, sLn.messageCount, sLn.messageMap, 0, 20, sLn.navPal, 0);
    FillRect(24, LNY(136), 192, 16, box->c[6]);
    DrawStr(&sNormal, description, 24 + (192 - StrWidth(&sNormal, description)) / 2, LNY(137), box->c[8], box->c[7]);
    LnLeftHeader(leftHeader, leftPal, 32);
    if (table == sLnSearchOptions && sLn.leftSearch)
        LnSubHeader(sLn.leftSearch, &sLn.leftPal[1], 58);
    LnLayer(sLn.headerTiles, sLn.headerCount, sLn.headerMap, 0, 20, sLn.navPal, 0);
}

/* A pixel under the graph's polygon: BG2's green over BG3 (BLDALPHA 11/4). */
static void LnGraphPixel(int x, int y)
{
    u16 *p, c;
    int r, g, b;

    x += sOX;
    if (x < sClipX0 || x >= sClipX1 || y < sClipY0 || y >= sClipY1)
        return;
    p = &sDst[x * H + (H - 1 - y)];
    c = *p;
    r = (4 * (c >> 11)) / 16;
    g = (11 * 63 + 4 * ((c >> 5) & 63)) / 16;
    b = (4 * (c & 31)) / 16;
    if (g > 63)
        g = 63;
    *p = (r << 11) | (g << 5) | b;
}

/* The polygon of the five conditions (ConditionGraph_CalcPositions), each
 * row on the scanline above it, as the game's windows show it. */
static void LnGraph(const u8 *conditions)
{
    static const u8 order[] = {CONDITION_COOL, CONDITION_BEAUTY, CONDITION_CUTE, CONDITION_SMART, CONDITION_TOUGH};
    struct UCoords16 v[CONDITION_COUNT];
    u8 values[CONDITION_COUNT];

    memcpy(values, conditions, sizeof(values));
    ConditionGraph_CalcPositions(values, v);
    for (int row = CONDITION_GRAPH_TOP_Y; row <= CONDITION_GRAPH_BOTTOM_Y; ++row)
    {
        int x0 = 1000, x1 = -1000;

        for (int i = 0; i < CONDITION_COUNT; ++i)
        {
            const struct UCoords16 *a = &v[order[i]], *b = &v[order[(i + 1) % CONDITION_COUNT]];
            int ay = a->y, by = b->y;

            if ((row < ay && row < by) || (row > ay && row > by))
                continue;
            if (ay == by)
            {
                x0 = min(x0, min(a->x, b->x));
                x1 = max(x1, max(a->x, b->x));
                continue;
            }
            {
                int x = a->x + ((row - ay) * ((int)b->x - a->x) + (by - ay) / 2) / (by - ay);

                x0 = min(x0, x);
                x1 = max(x1, x);
            }
        }
        for (int x = x0; x <= x1; ++x)
            LnGraphPixel(x, LNY(row - 1));
    }
}

/* ♂ or ♀ in their colours, then "/Lv" and the level; returns where it ends. */
static int LnGenderLevel(u8 gender, u8 level, int x, int y, const Pal *pal, u8 male, u8 maleSh, u8 female, u8 femaleSh)
{
    u8 line[12];

    if (gender == MON_MALE)
        x = DrawStr(&sNormal, gText_MaleSymbol, x, y, pal->c[male], pal->c[maleSh]);
    else if (gender == MON_FEMALE)
        x = DrawStr(&sNormal, gText_FemaleSymbol, x, y, pal->c[female], pal->c[femaleSh]);
    line[0] = CHAR_SLASH;
    StringCopy(StringCopy(line + 1, gText_LevelSymbol), Number(level, 3, STR_CONV_MODE_LEFT_ALIGN));
    return DrawStr(&sNormal, line, x, y, pal->c[TEXT_COLOR_DARK_GRAY], pal->c[TEXT_COLOR_LIGHT_GRAY]);
}

static int LnListGender(u8 gender, u8 level, int x, int y, const Pal *pal)
{
    return LnGenderLevel(gender, level, x, y, pal, TEXT_COLOR_LIGHT_RED, TEXT_COLOR_GREEN, TEXT_COLOR_LIGHT_GREEN,
                         TEXT_COLOR_BLUE);
}

/* The sheen's sparkles round the picture. */
static void LnSparkles(u8 sheen)
{
    static const s8 sparkles[10][2] = {
        {0, -35}, {20, -28}, {33, -10}, {33, 10}, {20, 28}, {0, 35}, {-20, 28}, {-33, 10}, {-33, -10}, {-20, -28},
    };
    int n = sheen == 255 ? 9 : sheen / 29;

    for (int k = 0; k <= n && sLn.condSparkle; ++k)
        DrawSprite(sLn.condSparkle + 8 * 32, 2, 2, 38 + sparkles[k][0] - 8, LNY(104 + sparkles[k][1] - 8), sLn.condSparklePal.c);
}

/*
 * The condition screen (pokenav_conditions_gfx.c): the graph's art with
 * the polygon in it, the Pokémon's picture and name, its sheen, the party's
 * balls and CANCEL on the right (the party's), or where it is and its rank
 * (a search's).
 */
static void LnConditionScreen(const ViewState *s)
{
    const LiveNavView *v = &s->nv;
    bool8 search = v->view == LNAV_SEARCH_CONDITION;
    bool8 cancel = search ? v->count == 0 : v->sel >= v->count;
    const Pal *text = &sLn.condTextPal;

    LnDots(TRUE);
    LnLayer(sLn.condTiles, sLn.condCount, sLn.condMap, 0, 20, sLn.condPal, 0);
    /* A search: the options patch (options.bin, 9x4) at BG3 tile (0, 5). */
    if (search && sLn.searchPatch)
        for (int ty = 0; ty < 4; ++ty)
            for (int tx = 0; tx < 9; ++tx)
            {
                u16 e = sLn.searchPatch[ty * 9 + tx];

                if ((e & 0x3FF) < sLn.condCount && (e >> 12) < 6)
                    DrawTile(sLn.condTiles + (e & 0x3FF) * 32, tx * 8, LNY(40 + ty * 8), sLn.condPal[e >> 12].c,
                             (e >> 10) & 1, (e >> 11) & 1);
            }
    if (!cancel)
        LnGraph(v->conditions);
    /* The party's balls (the picked one's top half), the empty places, CANCEL. */
    for (int i = 0; !search && i < v->count && sLn.condBall; ++i)
    {
        DrawSprite(sLn.condBall + (i == v->sel ? 0 : 4) * 32, 2, 2, 218, LNY(20 * i), sLn.condCancelPal[0].c);
        AddHit(212, LNY(20 * i - 2), 28, 20, HIT_ROW + i);
    }
    for (int i = v->count; !search && i < PARTY_SIZE && sLn.condPlace; ++i)
        DrawTile(sLn.condPlace, 222, LNY(20 * i), sLn.condCancelPal[0].c, FALSE, FALSE);
    if (!search && sLn.condCancel)
    {
        DrawSprite(sLn.condCancel, 4, 2, 214, LNY(120), sLn.condCancelPal[cancel ? 0 : 1].c);
        AddHit(212, LNY(118), 28, 20, HIT_ROW + v->count);
    }
    if (!cancel)
    {
        if (sLnPic.valid && v->picSpecies == sLnPic.species && v->picPersonality == sLnPic.personality)
            DrawSprite(sLnPic.tiles, 8, 8, 6, LNY(72), sLnPic.pal.c);
        DrawStr(&sNormal, v->nick, 104, LNY(9), text->c[8], text->c[9]);
        LnGenderLevel(v->gender, v->level, 104 + 60, LNY(9), text, 4, 5, 6, 7);
        if (search)
        {
            DrawStr(&sNormal, v->box == LN_PARTY_BOX ? gText_InParty : GetBoxNamePtr(v->box), 104, LNY(25),
                    text->c[8], text->c[9]);
            DrawStr(&sNormal, gText_Number2, 8 + 4, LNY(49), text->c[8], text->c[9]);
            DrawStrRight(&sNormal, Number(v->rank, 4, STR_CONV_MODE_RIGHT_ALIGN), 8 + 56, LNY(49), text->c[8], text->c[9]);
        }
        LnSparkles(v->sheen);
    }
    LnLeftHeader(sLn.leftCondition, &sLn.leftPal[1], 0);
    if (search)
        LnSubHeader(sLn.leftCategory[v->category], &sLn.leftPal[sLnCategoryPal[v->category]], 26);
    else
        LnSubHeader(sLn.leftParty, &sLn.leftPal[1], 26);
    LnTopHeader(sLn.condPal);
}

/* The list arrows: the cursor on the one picked, more above, more below. */
static void LnArrows(u16 top, u16 count, u16 sel, int moreX)
{
    if (!sLn.arrows)
        return;
    if (sel >= top && sel < top + LNAV_ROWS)
        DrawSprite(sLn.arrows, 1, 2, 103, LNY(8 + 16 * (sel - top)), sLn.arrowPal.c);
    if (top + LNAV_ROWS < count)
        DrawSprite(sLn.arrows + 2 * 32, 2, 1, moreX, LNY(132), sLn.arrowPal.c);
    if (top > 0)
        DrawSprite(sLn.arrows + 4 * 32, 2, 1, moreX, LNY(4), sLn.arrowPal.c);
}

/*
 * MATCH CALL (pokenav_match_call_gfx.c): the list on the right, its
 * rematch balls; on the left where the one picked is, and the number
 * registered and of battles, or the options box once picked: CALL hands off
 * to the game's PokéNav, which makes the call.
 */
static void LnMatchCall(const ViewState *s)
{
    const LiveNavView *v = &s->nv;
    const Pal *ui = &sLn.mcPal[2], *list = &sLn.mcPal[3];
    u8 text[64];

    LnDots(FALSE);
    FillRect(104, LNY(0), 136, 160, list->c[1]);
    for (int i = 0; i < LNAV_ROWS && v->top + i < v->count; ++i)
    {
        struct PokenavMatchCallEntry e = {(v->rows[i] & 0x8000) != 0, 0, v->rows[i] & 0x7FFF};
        int y = 8 + 16 * i;

        BufferMatchCallNameAndDesc(&e, text);
        LnText(&sNarrow, text, 104 + 8, LNY(y + 1), list->c[TEXT_COLOR_DARK_GRAY], list->c[TEXT_COLOR_LIGHT_GRAY]);
        if ((v->rowFlags & (1 << i)) && sLn.mcBall)
        {
            DrawTile(sLn.mcBall, 232, LNY(y), sLn.mcPal[5].c, FALSE, FALSE);
            DrawTile(sLn.mcBall + 32, 232, LNY(y + 8), sLn.mcPal[5].c, FALSE, FALSE);
        }
        AddHit(104, LNY(y), 136, 16, HIT_ROW + i);
    }
    LnLayer(sLn.mcUiTiles, sLn.mcUiCount, sLn.mcUiMap, 0, 20, sLn.mcPal, 0x80);
    if (v->sel != LN_NO_ENTRY)
    {
        const u8 *place = text;

        if (v->mapsec == MAPSEC_NONE)
            place = gText_Unknown;
        else
            GetMapName(text, v->mapsec, 0);
        DrawStr(&sNarrow, place, (88 - StrWidth(&sNarrow, place)) / 2, LNY(41), ui->c[TEXT_COLOR_DARK_GRAY],
                ui->c[TEXT_COLOR_LIGHT_GRAY]);
    }
    if (!v->box)
    {
        DrawStr(&sNarrow, gText_NumberRegistered, 2, LNY(73), ui->c[TEXT_COLOR_DARK_GRAY], ui->c[TEXT_COLOR_LIGHT_GRAY]);
        DrawStrRight(&sNarrow, Number(v->count, 3, STR_CONV_MODE_LEFT_ALIGN), 86, LNY(89), ui->c[TEXT_COLOR_DARK_GRAY],
                     ui->c[TEXT_COLOR_LIGHT_GRAY]);
        DrawStr(&sNarrow, gText_NumberOfBattles, 2, LNY(105), ui->c[TEXT_COLOR_DARK_GRAY], ui->c[TEXT_COLOR_LIGHT_GRAY]);
        DrawStrRight(&sNarrow, Number(v->battles, 5, STR_CONV_MODE_LEFT_ALIGN), 86, LNY(121),
                     ui->c[TEXT_COLOR_DARK_GRAY], ui->c[TEXT_COLOR_LIGHT_GRAY]);
    }
    else
    {
        DrawStr(&sNarrow, gText_Call, 16, LNY(73 + (s->pressed == LN_HIT_CALL)), ui->c[TEXT_COLOR_DARK_GRAY],
                ui->c[TEXT_COLOR_LIGHT_GRAY]);
        DrawStr(&sNarrow, gText_Cancel6, 16, LNY(89 + (s->pressed == LN_HIT_BOX_CANCEL)), ui->c[TEXT_COLOR_DARK_GRAY],
                ui->c[TEXT_COLOR_LIGHT_GRAY]);
        if (sLn.mcCursor)
            DrawSprite(sLn.mcCursor, 1, 2, 0, LNY(72), sLn.mcCursorPal.c);
        AddHit(0, LNY(72), 88, 16, LN_HIT_CALL);
        AddHit(0, LNY(88), 88, 16, LN_HIT_BOX_CANCEL);
    }
    LnArrows(v->top, v->count, v->sel == LN_NO_ENTRY ? 0xFFFF : v->sel, 156);
    LnLeftHeader(sLn.leftMatchCall, &sLn.leftPal[4], 0);
    LnTopHeader(sLn.mcPal);
}

/* A row of the boxes' lists: the Pokémon's name, gender and level. */
static void LnMonRow(const LiveNavView *v, int i, const Pal *pal)
{
    u8 box = v->rows[i] >> 8, place = v->rows[i] & 0xFF;
    struct BoxPokemon *mon = box == LN_PARTY_BOX ? &gPlayerParty[place].box : GetBoxedMonPtr(box, place);
    u8 nick[POKEMON_NAME_LENGTH + 2];
    int y = 9 + 16 * i;

    GetBoxMonData(mon, MON_DATA_NICKNAME, nick);
    StringGet_Nickname(nick);
    DrawStr(&sNormal, nick, 112, LNY(y), pal->c[TEXT_COLOR_DARK_GRAY], pal->c[TEXT_COLOR_LIGHT_GRAY]);
    LnListGender(GetBoxMonGender(mon), GetLevelFromBoxMonExp(mon), 112 + 60, LNY(y), pal);
    AddHit(104, LNY(y - 1), 136, 16, HIT_ROW + i);
}

/* SEARCH's results (pokenav_conditions_search_results.c). */
static void LnSearchResults(const ViewState *s)
{
    const LiveNavView *v = &s->nv;
    const Pal *list = &sLn.searchPal[2], *rank = &sLn.searchPal[1];

    LnDots(TRUE);
    FillRect(104, LNY(0), 136, 160, list->c[1]);
    for (int i = 0; i < LNAV_ROWS && v->top + i < v->count; ++i)
        LnMonRow(v, i, list);
    LnLayer(sLn.searchTiles, sLn.searchCount, sLn.searchMap, 0, 20, sLn.searchPal, 0);
    if (v->count)
    {
        DrawStr(&sNormal, gText_NumberIndex, 12, LNY(49), rank->c[TEXT_COLOR_DARK_GRAY], rank->c[TEXT_COLOR_LIGHT_GRAY]);
        DrawStr(&sNormal, Number(v->rank, 3, STR_CONV_MODE_RIGHT_ALIGN), 42, LNY(49), rank->c[TEXT_COLOR_DARK_GRAY],
                rank->c[TEXT_COLOR_LIGHT_GRAY]);
    }
    LnArrows(v->top, v->count, v->sel, 160);
    LnLeftHeader(sLn.leftCondition, &sLn.leftPal[1], 0);
    LnSubHeader(sLn.leftCategory[v->category], &sLn.leftPal[sLnCategoryPal[v->category]], 26);
    LnTopHeader(sLn.searchPal);
}

/* "%3d/%3d", centred in the 56 px of its window. */
static void LnIndex(int x, int y, u16 index, u16 count, const Pal *pal)
{
    u8 text[12];

    StringCopy(StringCopy(StringCopy(text, Number(index, 3, STR_CONV_MODE_RIGHT_ALIGN)), gText_Slash),
               Number(count, 3, STR_CONV_MODE_RIGHT_ALIGN));
    DrawStr(&sNormal, text, x + (56 - StrWidth(&sNormal, text)) / 2, LNY(y), pal->c[TEXT_COLOR_DARK_GRAY],
            pal->c[TEXT_COLOR_LIGHT_GRAY]);
}

/* RIBBONS' list (pokenav_ribbons_list.c). */
static void LnRibbonList(const ViewState *s)
{
    const LiveNavView *v = &s->nv;
    const Pal *ui = &sLn.ribListPal[2];

    LnDots(FALSE);
    FillRect(104, LNY(0), 136, 160, ui->c[1]);
    for (int i = 0; i < LNAV_ROWS && v->top + i < v->count; ++i)
    {
        LnMonRow(v, i, ui);
        DrawStr(&sNormal, Number(v->rowValue[i], 2, STR_CONV_MODE_RIGHT_ALIGN), 226, LNY(9 + 16 * i),
                ui->c[TEXT_COLOR_DARK_GRAY], ui->c[TEXT_COLOR_LIGHT_GRAY]);
    }
    LnLayer(sLn.ribListTiles, sLn.ribListCount, sLn.ribListMap, 0, 20, sLn.ribListPal, 0);
    if (v->count)
        LnIndex(8, 49, v->sel + 1, v->count, &sLn.ribListPal[1]);
    LnArrows(v->top, v->count, v->sel, 160);
    LnLeftHeader(sLn.leftRibbons, &sLn.leftPal[2], 0);
    LnTopHeader(sLn.ribListPal);
}

/* The ribbons' descriptions (src/data/text/ribbon_descriptions.h). */
extern const u8 *const gRibbonDescriptionPointers[][2];
extern const u8 *const gGiftRibbonDescriptionPointers[MAX_GIFT_RIBBON][2];

/* sRibbonGfxData: each ribbon's icon and its palette (slots 2-6). */
static const u8 sLnRibbonGfx[FIRST_GIFT_RIBBON + 7][2] = {
    [CHAMPION_RIBBON] = {0, 2},
    [COOL_RIBBON_NORMAL] = {1, 2}, {2, 2}, {3, 2}, {4, 2},
    [BEAUTY_RIBBON_NORMAL] = {1, 3}, {2, 3}, {3, 3}, {4, 3},
    [CUTE_RIBBON_NORMAL] = {1, 4}, {2, 4}, {3, 4}, {4, 4},
    [SMART_RIBBON_NORMAL] = {1, 5}, {2, 5}, {3, 5}, {4, 5},
    [TOUGH_RIBBON_NORMAL] = {1, 6}, {2, 6}, {3, 6}, {4, 6},
    [WINNING_RIBBON] = {5, 2}, {6, 2}, {7, 3}, {8, 4},
    [FIRST_GIFT_RIBBON] = {9, 3}, {9, 5}, {9, 6}, {10, 5}, {10, 6}, {11, 2}, {11, 3},
};

/* A small ribbon: its icon's 8x16 strip and the strip mirrored. */
static void LnRibbonIcon(u8 ribbon, int x, int y)
{
    const u8 *strip = sLn.ribIcons + 2 * sLnRibbonGfx[ribbon][0] * 32;
    const u16 *pal = sLn.ribIconPal[sLnRibbonGfx[ribbon][1] - 2].c;

    DrawTile(strip, x, LNY(y), pal, FALSE, FALSE);
    DrawTile(strip, x + 8, LNY(y), pal, TRUE, FALSE);
    DrawTile(strip + 32, x, LNY(y + 8), pal, FALSE, FALSE);
    DrawTile(strip + 32, x + 8, LNY(y + 8), pal, TRUE, FALSE);
}

/* A Pokémon's ribbons (pokenav_ribbons_summary.c): tap one for it big and
 * its description, again for the count. */
static void LnRibbonSummary(const ViewState *s)
{
    const LiveNavView *v = &s->nv;
    const Pal *box = &sLn.ribSumPal[1], *info = &sLn.ribInfoPal;

    LnDots(FALSE);
    LnLayer(sLn.ribSumTiles, sLn.ribSumCount, sLn.ribSumMap, 0, 20, sLn.ribSumPal, 0);
    FillRect(112, LNY(8), 104, 16, info->c[1]);
    DrawStr(&sNormal, v->nick, 112, LNY(9), info->c[TEXT_COLOR_DARK_GRAY], info->c[TEXT_COLOR_LIGHT_GRAY]);
    LnListGender(v->gender, v->level, 112 + 60, LNY(9), info);
    FillRect(8, LNY(40), 56, 16, box->c[1]);
    LnIndex(8, 41, v->sel + 1, v->count, box);
    FillRect(96, LNY(104), 128, 32, box->c[4]);
    if (v->ribBig == LN_RIB_NONE)
    {
        /* gText_RibbonsF700: its {DYNAMIC 0} the count. */
        const u8 *src = gText_RibbonsF700;
        u8 text[24], *dst = text;

        for (; *src != EOS && dst < text + sizeof(text) - 4; ++src)
        {
            if (src[0] == CHAR_DYNAMIC)
            {
                dst = StringCopy(dst, Number(v->ribIdCount + v->ribGiftCount, 2, STR_CONV_MODE_LEFT_ALIGN));
                ++src;
                continue;
            }
            *dst++ = *src;
        }
        *dst = EOS;
        DrawStr(&sNormal, text, 96, LNY(105), box->c[TEXT_COLOR_DARK_GRAY], box->c[TEXT_COLOR_LIGHT_GRAY]);
    }
    else
    {
        u8 ribbon = v->ribBig < LN_GIFT_START ? v->ribIds[v->ribBig] : v->ribGift[v->ribBig - LN_GIFT_START];
        const u8 *const *lines = NULL;

        if (ribbon < FIRST_GIFT_RIBBON)
            lines = gRibbonDescriptionPointers[ribbon];
        else
        {
            u8 gift = gSaveBlock1Ptr->giftRibbons[ribbon - FIRST_GIFT_RIBBON];

            if (gift != 0 && gift <= MAX_GIFT_RIBBON)
                lines = gGiftRibbonDescriptionPointers[gift - 1];
        }
        for (int i = 0; lines && i < 2; ++i)
            DrawStr(&sNormal, lines[i], 96, LNY(105 + 16 * i), box->c[TEXT_COLOR_DARK_GRAY], box->c[TEXT_COLOR_LIGHT_GRAY]);
    }
    for (int i = 0; i < v->ribIdCount && sLn.ribIcons; ++i)
    {
        int x = 88 + 16 * (i % LN_RIBBONS_PER_ROW), y = 32 + 16 * (i / LN_RIBBONS_PER_ROW);

        LnRibbonIcon(v->ribIds[i], x, y);
        AddHit(x, LNY(y), 16, 16, HIT_ROW + i);
    }
    for (int j = 0; j < v->ribGiftCount && sLn.ribIcons; ++j)
    {
        LnRibbonIcon(v->ribGift[j], 88 + 16 * j, 32 + 16 * LN_GIFT_ROW);
        AddHit(88 + 16 * j, LNY(32 + 16 * LN_GIFT_ROW), 16, 16, HIT_ROW + LN_GIFT_START + j);
    }
    /* The ribbon shown big, 8 px past its small icon. */
    if (v->ribBig != LN_RIB_NONE && sLn.ribBigIcons)
    {
        bool8 gift = v->ribBig >= LN_GIFT_START;
        u8 ribbon = gift ? v->ribGift[v->ribBig - LN_GIFT_START] : v->ribIds[v->ribBig];
        int pos = gift ? v->ribBig - LN_GIFT_START : v->ribBig % LN_RIBBONS_PER_ROW;
        int row = gift ? LN_GIFT_ROW : v->ribBig / LN_RIBBONS_PER_ROW;

        DrawSprite(sLn.ribBigIcons + 16 * sLnRibbonGfx[ribbon][0] * 32, 4, 4, 80 + 16 * pos, LNY(24 + 16 * row),
                   sLn.ribIconPal[sLnRibbonGfx[ribbon][1] - 2].c);
    }
    if (sLnPic.valid && v->picSpecies == sLnPic.species && v->picPersonality == sLnPic.personality)
        DrawSprite(sLnPic.tiles, 8, 8, 8, LNY(72), sLnPic.pal.c);
    LnLeftHeader(sLn.leftRibbons, &sLn.leftPal[2], 0);
    LnTopHeader(sLn.ribSumPal);
}

/* The buttons that take the keys' place, either side of the window:
 * up and down on the left, back on the right. */
static void LnButtons(const ViewState *s, bool8 up, bool8 down, bool8 sideways)
{
    static const u8 upArrow[] = {CHAR_UP_ARROW, EOS}, downArrow[] = {CHAR_DOWN_ARROW, EOS};
    static const u8 leftArrow[] = {CHAR_LEFT_ARROW, EOS}, rightArrow[] = {CHAR_RIGHT_ARROW, EOS};
    const int x0 = AREA_X, w = CTR_BOTTOM_WIN_X - AREA_X - 3, x1 = CTR_BOTTOM_WIN_X + 240 + 3;
    const int top = CTR_BOTTOM_WIN_Y, half = 78;
    int oy;

    oy = Plate(x0, top, w, half, up ? sSlate : sCancelGrey, s->pressed == LN_HIT_UP ? PLATE_STATE_PRESSED : PLATE_STATE_NORMAL);
    TextIn(sideways ? leftArrow : upArrow, x0, oy, w, half, &sNormal, 'c', STYLE_WHITE, 2);
    if (up)
        AddHit(x0, top, w, half, LN_HIT_UP);
    oy = Plate(x0, top + 160 - half, w, half, down ? sSlate : sCancelGrey,
               s->pressed == LN_HIT_DOWN ? PLATE_STATE_PRESSED : PLATE_STATE_NORMAL);
    TextIn(sideways ? rightArrow : downArrow, x0, oy, w, half, &sNormal, 'c', STYLE_WHITE, 2);
    if (down)
        AddHit(x0, top + 160 - half, w, half, LN_HIT_DOWN);
    oy = Plate(x1, top, AREA_X + AREA_W - x1, 160, sCancelGrey,
               s->pressed == LN_HIT_BACK ? PLATE_STATE_PRESSED : PLATE_STATE_NORMAL);
    TextIn(Ascii("B"), x1, oy, AREA_X + AREA_W - x1, 160, &sNormal, 'c', STYLE_WHITE, 2);
    AddHit(x1, top, AREA_X + AREA_W - x1, 160, LN_HIT_BACK);
}

static void DrawLiveNav(const ViewState *s)
{
    const LiveNavView *v = &s->nv;
    int clip[4] = {sClipX0, sClipY0, sClipX1, sClipY1};
    int ox = sOX;

    if (!v->ok)
    {
        DrawSectionWait(s);
        return;
    }
    switch (v->view)
    {
    case LNAV_MATCH_CALL:
        LnButtons(s, v->top > 0 && !v->box, v->top + LNAV_ROWS < v->count && !v->box, FALSE);
        break;
    case LNAV_CONDITION:
        LnButtons(s, TRUE, TRUE, FALSE);
        break;
    case LNAV_SEARCH_CONDITION:
    case LNAV_RIBBON_SUMMARY:
        LnButtons(s, v->count > 1, v->count > 1, FALSE);
        break;
    case LNAV_RIBBONS:
    case LNAV_SEARCH_RESULTS:
        LnButtons(s, v->top > 0, v->top + LNAV_ROWS < v->count, FALSE);
        break;
    default:
        LnButtons(s, FALSE, FALSE, FALSE);
        break;
    }
    /* The GBA's screen, in the game window: nothing past its edges. */
    sOX += CTR_BOTTOM_WIN_X;
    sClipX0 = max(sClipX0, sOX);
    sClipX1 = min(sClipX1, sOX + 240);
    sClipY0 = max(sClipY0, CTR_BOTTOM_WIN_Y);
    sClipY1 = min(sClipY1, CTR_BOTTOM_WIN_Y + 160);
    if (sClipX0 < sClipX1 && sClipY0 < sClipY1)
    {
        FillRect(0, LNY(0), 240, 160, sLn.navPal[0].c[0]);
        switch (v->view)
        {
        case LNAV_MATCH_CALL: LnMatchCall(s); break;
        case LNAV_CONDITION_MENU:
            LnMenu(s, sLnConditionOptions, 56, 20, sLn.leftCondition, &sLn.leftPal[1], TRUE);
            break;
        case LNAV_SEARCH_MENU:
            LnMenu(s, sLnSearchOptions, 40, 16, sLn.leftCondition, &sLn.leftPal[1], TRUE);
            break;
        case LNAV_CONDITION:
        case LNAV_SEARCH_CONDITION: LnConditionScreen(s); break;
        case LNAV_SEARCH_RESULTS: LnSearchResults(s); break;
        case LNAV_RIBBONS: LnRibbonList(s); break;
        case LNAV_RIBBON_SUMMARY: LnRibbonSummary(s); break;
        default:
            LnMenu(s, sLnMainOptions, 42, 20, sLn.leftMain, &sLn.leftPal[3], FALSE);
            break;
        }
    }
    sOX = ox;
    sClipX0 = clip[0];
    sClipY0 = clip[1];
    sClipX1 = clip[2];
    sClipY1 = clip[3];
}

/* ------------------------------------------------------------------------ */
/* A tap on it                                                              */
/* ------------------------------------------------------------------------ */

/* A list's row tapped, or a page up or down. */
static bool8 LnListTap(u8 id, u16 *top)
{
    if (id == LN_HIT_UP || id == LN_HIT_DOWN)
    {
        int next = *top + (id == LN_HIT_UP ? -(LNAV_ROWS - 1) : LNAV_ROWS - 1);

        *top = next < 0 ? 0 : next;
        return TRUE;
    }
    return FALSE;
}

static void LiveNavTap(u8 id)
{
    u8 options[6], count;
    u16 top;

    switch (sLnView)
    {
    case LNAV_MENU:
        if (id == LN_HIT_BACK)
        {
            sScreen = SCR_MAP;
            break;
        }
        count = LiveNavOptions(options);
        if (id < LN_HIT_OPTION || id >= LN_HIT_OPTION + count)
            return;
        /* The first tap picks it, as the cursor does; the second opens it. */
        if (id - LN_HIT_OPTION != sLnCursor)
        {
            sLnCursor = id - LN_HIT_OPTION;
            break;
        }
        switch (options[sLnCursor])
        {
        case LN_OPT_CONDITION:
            sLnView = LNAV_CONDITION_MENU;
            sLnCondCursor = LN_COND_PARTY;
            break;
        case LN_OPT_MATCH_CALL:
            sLnView = LNAV_MATCH_CALL;
            sLnMcTop = 0;
            sLnMcSel = LN_NO_ENTRY;
            sLnMcBox = FALSE;
            break;
        case LN_OPT_RIBBONS:
            LiveNavBuildList(TRUE, 0);
            sLnRibBig = LN_RIB_NONE;
            sLnView = LNAV_RIBBONS;
            break;
        default:
            sScreen = SCR_MAP;
            break;
        }
        break;
    case LNAV_CONDITION_MENU:
        if (id == LN_HIT_BACK)
        {
            sLnView = LNAV_MENU;
            break;
        }
        if (id < LN_HIT_OPTION || id >= LN_HIT_OPTION + LN_COND_COUNT)
            return;
        if (id - LN_HIT_OPTION != sLnCondCursor)
        {
            sLnCondCursor = id - LN_HIT_OPTION;
            break;
        }
        if (sLnCondCursor == LN_COND_PARTY)
        {
            sLnView = LNAV_CONDITION;
            sLnCondSel = 0;
        }
        else if (sLnCondCursor == LN_COND_SEARCH)
        {
            sLnView = LNAV_SEARCH_MENU;
            sLnSearchCursor = CONTEST_CATEGORY_COOL;
        }
        else
            sLnView = LNAV_MENU;
        break;
    case LNAV_SEARCH_MENU:
        if (id == LN_HIT_BACK)
        {
            sLnView = LNAV_CONDITION_MENU;
            break;
        }
        if (id < LN_HIT_OPTION || id > LN_HIT_OPTION + LN_SEARCH_CANCEL)
            return;
        if (id - LN_HIT_OPTION != sLnSearchCursor)
        {
            sLnSearchCursor = id - LN_HIT_OPTION;
            break;
        }
        if (sLnSearchCursor == LN_SEARCH_CANCEL)
            sLnView = LNAV_CONDITION_MENU;
        else
        {
            sLnSearchCat = sLnSearchCursor;
            LiveNavBuildList(FALSE, sLnSearchCat);
            sLnView = LNAV_SEARCH_RESULTS;
        }
        break;
    case LNAV_CONDITION:
    {
        u8 slots[PARTY_SIZE];

        count = LiveNavCondSlots(slots);
        if (id == LN_HIT_BACK || (id == HIT_ROW + count && sLnCondSel == count))
            sLnView = LNAV_CONDITION_MENU;
        else if (id == LN_HIT_UP || id == LN_HIT_DOWN)
            sLnCondSel = (sLnCondSel + (id == LN_HIT_UP ? count : 1)) % (count + 1);
        else if (id >= HIT_ROW && id <= HIT_ROW + count)
            sLnCondSel = id - HIT_ROW;
        else
            return;
        break;
    }
    case LNAV_RIBBONS:
    case LNAV_SEARCH_RESULTS:
        top = sLnTop;
        if (id == LN_HIT_BACK)
            sLnView = sLnView == LNAV_RIBBONS ? LNAV_MENU : LNAV_SEARCH_MENU;
        else if (LnListTap(id, &top))
            sLnTop = top;
        else if (id >= HIT_ROW && id < HIT_ROW + LNAV_ROWS && sLnTop + (id - HIT_ROW) < sLnListCount)
        {
            u16 row = sLnTop + (id - HIT_ROW);

            /* The first tap picks it; the second opens it, as A does. */
            if (row != sLnSel)
                sLnSel = row;
            else if (sLnView == LNAV_RIBBONS)
            {
                sLnRibBig = LN_RIB_NONE;
                sLnView = LNAV_RIBBON_SUMMARY;
            }
            else
                sLnView = LNAV_SEARCH_CONDITION;
        }
        else
            return;
        break;
    case LNAV_RIBBON_SUMMARY:
    case LNAV_SEARCH_CONDITION:
        if (id == LN_HIT_BACK)
        {
            sLnView = sLnView == LNAV_RIBBON_SUMMARY ? LNAV_RIBBONS : LNAV_SEARCH_RESULTS;
            LiveNavShowSel();
        }
        else if ((id == LN_HIT_UP || id == LN_HIT_DOWN) && sLnListCount > 1)
        {
            sLnSel = (sLnSel + (id == LN_HIT_UP ? sLnListCount - 1 : 1)) % sLnListCount;
            sLnRibBig = LN_RIB_NONE;
        }
        else if (sLnView == LNAV_RIBBON_SUMMARY && id >= HIT_ROW && id < HIT_ROW + LN_GIFT_START + 7)
            sLnRibBig = sLnRibBig == id - HIT_ROW ? LN_RIB_NONE : id - HIT_ROW;
        else
            return;
        break;
    case LNAV_MATCH_CALL:
        if (sLnMcBox)
        {
            if (id == LN_HIT_CALL && sLnMcSel != LN_NO_ENTRY)
            {
                sLnHandoffEntry = sLnMcSel;
                sLnStep = LN_STEP_OPEN;
                sLnMcBox = FALSE;
            }
            else if (id == LN_HIT_BOX_CANCEL || id == LN_HIT_BACK)
                sLnMcBox = FALSE;
            else
                return;
            break;
        }
        top = sLnMcTop;
        if (id == LN_HIT_BACK)
            sLnView = LNAV_MENU;
        else if (LnListTap(id, &top))
            sLnMcTop = top;
        else if (id >= HIT_ROW && id < HIT_ROW + LNAV_ROWS && sLnMcTop + (id - HIT_ROW) < sLnMcCount)
        {
            u8 row = sLnMcTop + (id - HIT_ROW);

            /* The first tap shows where the trainer is; the second opens the
             * options, as A does. */
            if (row != sLnMcSel)
                sLnMcSel = row;
            else
                sLnMcBox = TRUE;
        }
        else
            return;
        break;
    }
    PlaySE(SE_SELECT);
}
