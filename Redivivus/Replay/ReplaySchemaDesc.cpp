// Redivivus' own code, not recovered from any Blizzard binary.
//
// A schema as data (ReplaySchemaDesc.h).
#include "Redivivus/Replay/ReplaySchemaDesc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Redivivus/Replay/ReplayLog.h"

namespace Replay {

namespace {

const char * const kLabelNames[] = {"none", "own", "ownarray", "link", "backref", "unit", "txt", "func", "ref", "data", "asset",
                                    "infra", "client", "undefined", "unread"};
const char kKindLetters[] = {'S', 'P', 'F', 'T', 'U', 'K'};

// Records and fields the tree has renamed. A log describes its schema by the names of its day, and Migrate matches
// them by name: a description is read with the current names. A field stands under its record's current name.
const struct {
    const char * szOld;
    const char * szNew;
} kRenamedRecords[] = {
    {"D2RoomStrc", "ROOM"},
    {"D2UnitStrc", "UNIT"},
    {"D2DrlgActStrc", "ACT"},
    {"D2DrlgStrc", "DRLG"},
    {"D2RoomExStrc", "DRLG_ROOM"},
    {"D2DrlgLevelStrc", "DRLG_LEVEL"},
    {"D2ClientStrc", "SCLIENT"},
};

const struct {
    const char * szRecord;
    const char * szOld;
    const char * szNew;
} kRenamedFields[] = {
    {"D2MapAIStrc", "nSize", "nNodes"},
    {"D2DynamicPathStrc", "nSaveCoordsSize", "nSteps"},
    {"UNIT", "pGfxInfo", "uGfx.hGFX"},
    {"D2InventoryGridInfoStrc", "bWidth", "bCols"},
    {"D2InventoryGridInfoStrc", "bHeight", "bRows"},
    {"D2DrlgEnvironmentStrc", "nTimeRate", "nCycleTime"},
    {"D2DynamicPathStrc", "Coords", "tGameCoord"},
    {"D2StatListExStrc", "pStateFlags", "pdwState"},
    {"D2StatListStrc", "nFlags", "dwFlags"},
    {"DRLG_ROOM", "eRoomExFlags", "dwFlags"},
    {"DRLG_ROOM", "nPresetType", "eRoomType"},
    {"D2ObjectRngShrines", "nShrinesCount", "NumShrineSubTypes"},
    {"D2QuestDataStrc", "bIsNotIntroduction", "bInThisGame"},
    {"SGAMEDATA", "pQuestControl", "hsQuestList"},
    {"D2DrlgRoomExRoomTileNodeStrc", "pLvlWarpTxt", "ptDef"},
    {"D2DrlgCoordListStrc", "pCoord", "ptLogicalSubsets"},
    {"D2AiGeneralStrc", "pMinionList", "ptParty"},
    {"D2InventoryStrc", "nSignatureMagic", "dwDebugMagicTag"},
    {"D2ItemInventoryNodeStrc", "pInventory", "hContainer"},
    {"D2DynamicPathStrc", "dwPathPoints", "nPathLength"},
    {"D2RoomCollisionGridStrc", "pMapStart", "pwMap"},
    {"UNIT", "pAnimSeq", "hAnimSequence"},
    {"D2UnitDataUnion", "pUnitDataMonster", "ptMonsterInfo"},
    {"D2UnitDataUnion", "pUnitDataMissile", "hMissileData"},
    {"SCLIENT", "pGame", "ptGame"},
    {"SCLIENT", "nCharacterStatus", "wPlayerFlags"},
    {"SGAMEDATA", "nDifficulty", "bDifficultyLevel"},
    {"SGAMEDATA", "bExpansion", "fExpansion"},
    {"SGAMEDATA", "pTimerQueue", "hEvents"},
    {"D2QuestDataStrc", "nQuestIdReal", "eFilter"},
    {"D2UnitNodeStrc", "pUnit", "hUnit"},
    {"D2DrlgTileDataStrc", "nTileType", "eTileType"},
    {"D2UnitDataPlayerStrc", "pTradeCopyInventory", "hTrade"},
    {"SGAMEDATA", "lpCriticalSection", "_ptLock"},
    {"D2QuestDataCallbacksStrc", "fpQuestStateHandler", "pCallback"},
    {"D2AiGeneralStrc", "fpFunction", "pfnAi"},
    {"DRLG_ROOM", "pRoomTiles", "ptDrlgTiles"},
    {"D2DynamicPathStrc", "pTargetUnit", "hTarget"},
    {"D2UnitDataPlayerStrc", "bCutscenePending", "bBusy"},
    {"D2PetListStrc", "nPets2", "nCurrent"},
    {"D2DrlgRoomCoordsStrc", "dwXStart", "nBackCornerGameX"},
    {"D2DrlgRoomCoordsStrc", "dwYStart", "nBackCornerGameY"},
    {"D2DrlgRoomCoordsStrc", "dwXSize", "nSizeGameX"},
    {"D2DrlgRoomCoordsStrc", "dwYSize", "nSizeGameY"},
    {"D2RoomCollisionGridStrc", "sCoords", "tCoords"},
    {"ROOM", "sCoords", "tCoords"},
    {"UNIT", "pUnitData", "uTypeData"},
    {"D2UnitDataUnion", "pUnitDataPlayer", "ptPlrInfo"},
    {"UNIT", "eUnitType", "eType"},
    {"D2QuestDataStrc", "fpSequenceFilter", "pSequence"},
    {"UNIT", "nUnitGUID", "dwId"},
    {"UNIT", "nNodeTableIndex", "nListNo"},
    {"UNIT", "pRoomNext", "ptRoomNext"},
    {"SCLIENT", "nAct", "bAct"},
    {"D2DynamicPathStrc", "pOwner", "hUnit"},
    {"ROOM", "nAllies", "nPlayerUnits"},
    {"ROOM", "pClients", "phClients"},
    {"DRLG_ROOM", "pLevel", "ptDrlgLevel"},
    {"DRLG_ROOM", "ppDrlgRoomsExNear", "pptVisibleRooms"},
    {"D2DrlgActWarpsInfoStrc", "nLevelId", "eLevelId"},
    {"DRLG_LEVEL", "eD2LevelId", "eLevelId"},
    {"DRLG_LEVEL", "pAutomapEx", "pnJungleDefs"},
    {"ROOM", "nClientsCount", "nNumClients"},
    {"ROOM", "nClientsMax", "nMaxClients"},
    {"ACT", "bClientSide", "fClient"},
    {"DRLG_LEVEL", "pRoomExFirst", "ptRoomFirst"},
    {"DRLG_LEVEL", "pDrlg", "ptDrlg"},
    {"SCLIENT", "pRoom", "hRoom"},
    {"SCLIENT", "nSaveOpenSize", "nOpenSize"},
    {"SCLIENT", "pServerNext", "ptSrvNext"},
    {"SCLIENT", "pNextInListByName", "ptSrvByNameNext"},
    {"D2BitBufferStrc", "nBitsInBuffer", "nBitLength"},
    {"D2BitBufferStrc", "nCurrentPos", "nCurByte"},
    {"D2BitBufferStrc", "nBitsAtPos", "nCurBit"},
    {"D2QuestDataStrc", "fpStatusFilter", "pStatusFilter"},
    {"D2QuestDataStrc", "fpActiveFilter", "pActiveFilter"},
    {"UNIT", "pChangeNextUnit", "ptChangedNext"},
    {"D2DynamicPathStrc", "nDistMax", "bDistMax"},
    {"D2DynamicPathStrc", "dwPrevPathType", "ePrevType"},
    {"D2DynamicPathStrc", "ePathType", "eType"},
    {"D2DynamicPathStrc", "nFlags", "dwFlags"},
    {"D2PathTypeArg", "pRoom", "hRoomStart"},
    {"D2DrlgMapStrc", "pDrlgFile", "ptFile"},
    {"D2DrlgFileStrc", "nWidth", "nSizeX"},
    {"D2DrlgFileStrc", "nHeight", "nSizeY"},
    {"D2LvlSubTxt", "pDrlgFile", "ptFile"},
    {"D2TradeRecordStrc", "nSaveSize", "nSaveLen"},
    {"SGAMEDATA", "pPartyControl", "hParty"},
};

std::string CurrentRecordName(const std::string & sName) {
    for (const auto & r : kRenamedRecords) {
        if (sName == r.szOld) {
            return r.szNew;
        }
    }
    return sName;
}

std::string CurrentFieldName(const std::string & sRecord, const std::string & sName) {
    for (const auto & f : kRenamedFields) {
        if (sRecord == f.szRecord && sName == f.szOld) {
            return f.szNew;
        }
    }
    return sName;
}

// An embedded record the tree has replaced by its own fields. A writing holds the same bytes either way, so an old
// description is read with the fields in its place.
const struct {
    const char * szRecord;
    const char * szOld;
    std::vector<const char *> aNew;
} kSplitFields[] = {
    {"D2DrlgCoordsStrc", "WorldSize", {"nSizeTileX", "nSizeTileY"}},
};

void SplitFields(SchemaDesc * pDesc) {
    for (const auto & s : kSplitFields) {
        const int nRecord = pDesc->FindRecord(s.szRecord);
        if (nRecord < 0) {
            continue;
        }
        std::vector<DescField> & a = pDesc->aRecords[nRecord].aFields;
        for (size_t i = 0; i < a.size(); i++) {
            const DescField f = a[i];
            if (f.sName != s.szOld || f.eKind != FieldKind::Struct || f.nCount != 1) {
                continue;
            }
            std::vector<DescField> aParts = pDesc->aRecords[f.nTarget].aFields;
            if (aParts.size() != s.aNew.size()) {
                continue;
            }
            for (size_t k = 0; k < aParts.size(); k++) {
                aParts[k].sName = s.aNew[k];
                aParts[k].nOffset += f.nOffset;
            }
            a.erase(a.begin() + i);
            a.insert(a.begin() + i, aParts.begin(), aParts.end());
            break;
        }
    }
}

std::vector<std::string> Split(const std::string & s) {
    std::vector<std::string> a;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) {
            j = s.size();
        }
        if (j > i) {
            a.push_back(s.substr(i, j - i));
        }
        i = j + 1;
    }
    return a;
}

long long Num(const std::string & s) { return strtoll(s.c_str(), nullptr, 10); }

}  // namespace

int SchemaDesc::FindRecord(const std::string & sName) const {
    for (size_t i = 0; i < aRecords.size(); i++) {
        if (aRecords[i].sName == sName) {
            return (int)i;
        }
    }
    return -1;
}

SchemaDesc Describe(const Schema & S, bool bI686) {
    SchemaDesc d;
    d.nHash = S.nHash;
    d.nBits = bI686 ? 32 : (uint32_t)(sizeof(void *) * 8);
    d.aRecords.resize(S.nRecords);
    for (uint32_t r = 0; r < S.nRecords; r++) {
        const RecordDesc & R = S.pRecords[r];
        DescRecord & o = d.aRecords[r];
        o.sName = R.szName;
        o.nSize = bI686 ? R.nSize32 : R.nSize;
        o.nFlags = R.nFlags;
        o.aFields.resize(R.nFields);
        for (uint32_t i = 0; i < R.nFields; i++) {
            const FieldDesc & f = R.pFields[i];
            DescField & g = o.aFields[i];
            g.sName = f.szName;
            g.eKind = f.eKind;
            g.eLabel = f.eLabel;
            g.nCount = f.nCount;
            g.nOffset = bI686 ? R.pFields32[i].nOffset : f.nOffset;
            g.nElemSize = bI686 ? R.pFields32[i].nElemSize : f.nElemSize;
            g.nTarget = f.nTarget;
            g.nTargetElemSize = bI686 ? R.pFields32[i].nTargetElemSize : f.nTargetElemSize;
            g.nRule = f.nRule;
            g.bSigned = R.pFields32[i].bSigned != 0;
            g.bRows = f.tRowLen.nTerms != 0;
            g.nFirst = f.nFirst;
        }
    }
    d.aRules.resize(S.nRules);
    for (uint32_t u = 0; u < S.nRules; u++) {
        d.aRules[u].sOn = S.pRules[u].szOn;
        d.aRules[u].bRawOtherwise = S.pRules[u].bRawOtherwise != 0;
        for (uint32_t c = 0; c < S.pRules[u].nCases; c++) {
            const UnionCase & k = S.pRules[u].pCases[c];
            d.aRules[u].aCases.push_back(DescCase{k.nValue, k.nFirst, k.nLast});
        }
    }
    for (uint32_t t = 0; t < S.nTxt; t++) {
        d.aTxt.emplace_back(S.pTxt[t].szName, bI686 ? S.pTxt[t].nRowSize32 : S.pTxt[t].nRowSize);
    }
    for (uint32_t k = 0; k < S.nAssetKinds; k++) {
        d.aAssetKinds.push_back(S.pAssetKinds[k]);
    }
    return d;
}

std::string FormatDesc(const SchemaDesc & d) {
    std::string s;
    char sz[96];
    snprintf(sz, sizeof(sz), "d %016llx %u %u\n", (unsigned long long)d.nHash, d.nBits, (unsigned)d.aRecords.size());
    s += sz;
    for (const DescRecord & r : d.aRecords) {
        s += "r " + r.sName;
        snprintf(sz, sizeof(sz), " %u %u %u\n", r.nSize, r.nFlags, (unsigned)r.aFields.size());
        s += sz;
        for (const DescField & f : r.aFields) {
            s += "f " + f.sName + " ";
            s += kKindLetters[(int)f.eKind];
            s += " ";
            s += kLabelNames[(int)f.eLabel];
            snprintf(sz, sizeof(sz), " %u %u %u %d %u %d %d %d %u\n", f.nCount, f.nOffset, f.nElemSize, f.nTarget, f.nTargetElemSize,
                f.nRule, f.bSigned ? 1 : 0, f.bRows ? 1 : 0, f.nFirst);
            s += sz;
        }
    }
    for (const DescRule & u : d.aRules) {
        s += "u " + u.sOn + (u.bRawOtherwise ? " 1 " : " 0 ") + std::to_string(u.aCases.size());
        for (const DescCase & c : u.aCases) {
            s += " " + std::to_string((long long)c.nValue) + ":" + std::to_string(c.nFirst) + ":" + std::to_string(c.nLast);
        }
        s += "\n";
    }
    for (const auto & t : d.aTxt) {
        s += "t " + t.first + " " + std::to_string(t.second) + "\n";
    }
    s += "a " + std::to_string(d.aAssetKinds.size());
    for (const std::string & k : d.aAssetKinds) {
        s += " " + k;
    }
    s += "\n";
    return s;
}

bool ParseDesc(const std::string & sText, SchemaDesc * pDesc, std::string * psError) {
    SchemaDesc d;
    size_t at = 0, nLine = 0;
    DescRecord * pRec = nullptr;
    auto Fail = [&](const std::string & s) {
        *psError = "schema description line " + std::to_string(nLine) + ": " + s;
        return false;
    };
    bool bHead = false;
    while (at < sText.size()) {
        size_t e = sText.find('\n', at);
        if (e == std::string::npos) {
            e = sText.size();
        }
        const std::vector<std::string> t = Split(sText.substr(at, e - at));
        at = e + 1;
        nLine++;
        if (t.empty()) {
            continue;
        }
        const std::string & k = t[0];
        if (k == "d" && t.size() >= 3) {
            d.nHash = strtoull(t[1].c_str(), nullptr, 16);
            d.nBits = (uint32_t)Num(t[2]);
            bHead = true;
        } else if (k == "r" && t.size() >= 4) {
            d.aRecords.emplace_back();
            pRec = &d.aRecords.back();
            pRec->sName = CurrentRecordName(t[1]);
            pRec->nSize = (uint32_t)Num(t[2]);
            pRec->nFlags = (uint8_t)Num(t[3]);
        } else if (k == "f" && t.size() >= 13) {
            if (!pRec) {
                return Fail("a field before any record");
            }
            DescField f;
            f.sName = CurrentFieldName(pRec->sName, t[1]);
            const char * p = strchr(kKindLetters, t[2][0]);
            if (!p || t[2].size() != 1) {
                return Fail("unknown kind " + t[2]);
            }
            f.eKind = (FieldKind)(p - kKindLetters);
            int nLabel = -1;
            for (size_t i = 0; i < sizeof(kLabelNames) / sizeof(kLabelNames[0]); i++) {
                if (t[3] == kLabelNames[i]) {
                    nLabel = (int)i;
                }
            }
            if (nLabel < 0) {
                return Fail("unknown label " + t[3]);
            }
            f.eLabel = (Label)nLabel;
            f.nCount = (uint32_t)Num(t[4]);
            f.nOffset = (uint32_t)Num(t[5]);
            f.nElemSize = (uint32_t)Num(t[6]);
            f.nTarget = (int32_t)Num(t[7]);
            f.nTargetElemSize = (uint32_t)Num(t[8]);
            f.nRule = (int32_t)Num(t[9]);
            f.bSigned = Num(t[10]) != 0;
            f.bRows = Num(t[11]) != 0;
            f.nFirst = (uint32_t)Num(t[12]);
            pRec->aFields.push_back(f);
        } else if (k == "u" && t.size() >= 4) {
            DescRule u;
            u.sOn = t[1];
            u.bRawOtherwise = Num(t[2]) != 0;
            for (size_t i = 4; i < t.size(); i++) {
                DescCase c;
                if (sscanf(t[i].c_str(), "%lld:%u:%u", (long long *)&c.nValue, &c.nFirst, &c.nLast) != 3) {
                    return Fail("bad case " + t[i]);
                }
                u.aCases.push_back(c);
            }
            d.aRules.push_back(u);
        } else if (k == "t" && t.size() >= 3) {
            d.aTxt.emplace_back(t[1], (uint32_t)Num(t[2]));
        } else if (k == "a") {
            for (size_t i = 2; i < t.size(); i++) {
                d.aAssetKinds.push_back(t[i]);
            }
        } else {
            return Fail("cannot read '" + k + "'");
        }
    }
    if (!bHead) {
        *psError = "schema description: no header line";
        return false;
    }
    // Every index must name something.
    for (const DescRecord & r : d.aRecords) {
        for (const DescField & f : r.aFields) {
            if (f.nTarget >= (int32_t)d.aRecords.size() || f.nRule >= (int32_t)d.aRules.size() ||
                ((f.eKind == FieldKind::Struct || f.eKind == FieldKind::Union) && f.nTarget < 0)) {
                *psError = "schema description: " + r.sName + "." + f.sName + " names a record or rule it does not have";
                return false;
            }
        }
    }
    SplitFields(&d);
    *pDesc = std::move(d);
    return true;
}

bool LogSchemaDesc(const LogHeader & tHeader, SchemaDesc * pDesc, std::string * psError) {
    if (!tHeader.sSchemaDesc.empty()) {
        return ParseDesc(tHeader.sSchemaDesc, pDesc, psError);
    }
    uint32_t n = 0;
    const HistoricalSchema * p = HistoricalSchemas(&n);
    for (uint32_t i = 0; i < n; i++) {
        if (p[i].nHash != tHeader.nSchemaHash) {
            continue;
        }
        std::string s;
        for (uint32_t k = 0; k < p[i].nLines; k++) {
            s += p[i].ppLines[k];
            s += '\n';
        }
        return ParseDesc(s, pDesc, psError);
    }
    char sz[96];
    snprintf(sz, sizeof(sz), "schema %016llx is described neither in the log nor in this tree", (unsigned long long)tHeader.nSchemaHash);
    *psError = sz;
    return false;
}

}  // namespace Replay
