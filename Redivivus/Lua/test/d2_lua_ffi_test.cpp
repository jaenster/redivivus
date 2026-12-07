// The host test's checks of the raw tier's record layouts (generated/ffi/, tools/src/ffi.ts): every
// record declared on this target has the compiler's layout, the records arrive in an override as
// cdata of their type whose fields read and write the memory at the compiler's offsets, and the
// typed tier sees none of it.
//
// The compiler's side is the layout dump (generated/ffi/d2_lua_ffi_dump.gen.cpp), compiled into
// this program with the game's flags where the game is built (i686 Windows, arm64 macOS;
// D2_LUA_FFI_DUMP_LINKED). The LuaJIT side is the probe below, which tools/src/ffi-verify.ts also
// runs (d2_lua_host_test --ffi-layout <declarations> <dump>) to make the verified lists.
#if D2_FEATURE_MODS && D2_LUA_HOST_TEST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "Redivivus/Lua/d2_lua_override.h"
#include "Redivivus/Lua/d2_lua_runtime.h"
#include "Redivivus/Lua/test/d2_lua_test_util.h"
#include "Redivivus/Lua/test/override/d2_lua_override_fixture.h"
#include "lua.hpp"

#if D2_LUA_FFI_DUMP_LINKED
void D2LuaFfiDump(void (*pfnEmit)(const char* pszLine, void* pUser), void* pUser);
#endif

namespace {

// The probe: (ffi, declarations, dump) -> one line per declaration block that failed ("E name why")
// and per record of the dump ("V name ok|why"). The declarations are blocks headed "--- name", each
// declared by one ffi.cdef; with none it checks what the state already declares. A record is ok
// when LuaJIT's size and alignment are the compiler's, every member's offset and size, and every
// bitfield's bits (both sides set it to all ones in a zeroed record and look which bits changed).
const char kProbe[] = R"LUA(
local ffi, cdef, dump = ...
local out = {}
local function emit(s) out[#out + 1] = s end
local function msg(e) return (tostring(e):gsub("[\t\r\n]", " ")) end
if cdef ~= "" then
    local name, buf = nil, {}
    local function flush()
        if name then
            local ok, e = pcall(ffi.cdef, table.concat(buf, "\n"))
            if not ok then emit("E\t" .. name .. "\t" .. msg(e)) end
        end
    end
    for line in (cdef .. "\n"):gmatch("([^\n]*)\n") do
        local n = line:match("^%-%-%- (.+)$")
        if n then
            flush()
            name, buf = n, {}
        else
            buf[#buf + 1] = line
        end
    end
    flush()
end
local recs, order = {}, {}
for line in dump:gmatch("[^\r\n]+") do
    local f = {}
    for x in (line .. "\t"):gmatch("([^\t]*)\t") do f[#f + 1] = x end
    if f[1] == "R" or f[1] == "F" or f[1] == "B" then
        local r = recs[f[2]]
        if not r then
            r = {}
            recs[f[2]] = r
            order[#order + 1] = f[2]
        end
        r[#r + 1] = f
    end
end
local u8p = ffi.typeof("uint8_t *")
local uptr = ffi.typeof("uintptr_t")
local function addr(x) return tonumber(ffi.cast(uptr, ffi.cast(u8p, x))) end
local function allOnes(parent, leaf)
    if not pcall(function() parent[leaf] = -1 end) then parent[leaf] = true end
end
local function check(name, rows)
    local R
    for _, f in ipairs(rows) do
        if f[1] == "R" then
            if R then return "the target compiles two definitions of it" end
            R = f
        end
    end
    if not R then return "no size row" end
    local ok, ct = pcall(ffi.typeof, R[4] .. " " .. name)
    if not ok then return "luajit: " .. msg(ct) end
    local size = ffi.sizeof(ct)
    if not size then return "not declared in luajit" end
    -- the members first (the first that differs says the most), then the size and the alignment
    local obj = ffi.new(ct)
    local base = addr(obj)
    local bytes = ffi.cast(u8p, obj)
    for _, f in ipairs(rows) do
        if f[1] ~= "R" then
            local path = f[4]
            local parent, leaf = obj, nil
            local okw, ew = pcall(function()
                for part in path:gmatch("[^.]+") do
                    if leaf then parent = parent[leaf] end
                    leaf = part
                end
            end)
            if not okw then return ("member %s: luajit: %s"):format(path, msg(ew)) end
            local pofs = addr(parent) - base
            local fo, bitpos = ffi.offsetof(ffi.typeof(parent), leaf)
            if not fo then return ("member %s: luajit has no such member"):format(path) end
            if f[1] == "F" then
                if bitpos then return ("member %s: a bitfield in luajit"):format(path) end
                local ofs = pofs + fo
                if ofs ~= tonumber(f[5]) then return ("member %s: offset compiler %s, luajit %d"):format(path, f[5], ofs) end
                local v = parent[leaf]
                local fsize
                if type(v) == "cdata" then
                    fsize = ffi.sizeof(v)
                else
                    -- a number or a boolean: set it to -1 (true) and see how far the bytes changed
                    allOnes(parent, leaf)
                    local last = ofs - 1
                    for i = ofs, math.min(size - 1, ofs + 15) do
                        if bytes[i] ~= 0 then last = i end
                    end
                    ffi.fill(bytes, size, 0)
                    fsize = last - ofs + 1
                end
                if fsize ~= tonumber(f[6]) then return ("member %s: size compiler %s, luajit %d"):format(path, f[6], fsize) end
            else
                allOnes(parent, leaf)
                local first, last = -1, -1
                for i = 0, size * 8 - 1 do
                    if bit.band(bytes[bit.rshift(i, 3)], bit.lshift(1, bit.band(i, 7))) ~= 0 then
                        if first < 0 then first = i end
                        last = i
                    end
                end
                ffi.fill(bytes, size, 0)
                local width = first < 0 and 0 or last - first + 1
                if first ~= tonumber(f[5]) or width ~= tonumber(f[6]) then
                    return ("bitfield %s: bit %s width %s in the compiler, bit %d width %d in luajit"):format(path, f[5], f[6], first, width)
                end
            end
        end
    end
    if size ~= tonumber(R[5]) then return ("size: compiler %s, luajit %d"):format(R[5], size) end
    local align = ffi.alignof(ct)
    if align ~= tonumber(R[6]) then return ("alignment: compiler %s, luajit %d"):format(R[6], align) end
    return "ok"
end
for _, name in ipairs(order) do
    local ok, why = pcall(check, name, recs[name])
    emit("V\t" .. name .. "\t" .. (ok and why or ("luajit: " .. msg(why))))
end
return table.concat(out, "\n") .. "\n"
)LUA";

bool ReadFile(const char* pszPath, std::string& sOut) {
    FILE* f = fopen(pszPath, "rb");
    if (!f) {
        return false;
    }
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        sOut.append(buf, n);
    }
    fclose(f);
    return true;
}

// Run the probe with the ffi module at nFfi. False, with the error in sOut, when the probe itself fails.
bool Probe(lua_State* L, int nFfi, const std::string& sCdef, const std::string& sDump, std::string& sOut) {
    if (luaL_loadbuffer(L, kProbe, sizeof(kProbe) - 1, "=ffi-probe") != 0) {
        sOut = lua_tostring(L, -1);
        lua_pop(L, 1);
        return false;
    }
    lua_pushvalue(L, nFfi);
    lua_pushlstring(L, sCdef.data(), sCdef.size());
    lua_pushlstring(L, sDump.data(), sDump.size());
    if (lua_pcall(L, 3, 1, 0) != 0) {
        sOut = lua_tostring(L, -1);
        lua_pop(L, 1);
        return false;
    }
    sOut = lua_tostring(L, -1);
    lua_pop(L, 1);
    return true;
}

// A plain state with ffi, the module on the top of the stack.
lua_State* FfiState() {
    lua_State* L = luaL_newstate();
    luaL_openlibs(L);
    lua_getglobal(L, "require");
    lua_pushstring(L, "ffi");
    lua_call(L, 1, 1);
    return L;
}

}  // namespace

int RunFfiLayout(const char* pszCdef, const char* pszDump) {
    std::string sCdef, sDump, sOut;
    if (!ReadFile(pszCdef, sCdef) || !ReadFile(pszDump, sDump)) {
        fprintf(stderr, "ffi-layout: cannot read %s or %s\n", pszCdef, pszDump);
        return 2;
    }
    lua_State* L = FfiState();
    bool bOk = Probe(L, lua_gettop(L), sCdef, sDump, sOut);
    lua_close(L);
    if (!bOk) {
        fprintf(stderr, "ffi-layout: the probe failed: %s\n", sOut.c_str());
        return 1;
    }
    fputs(sOut.c_str(), stdout);
    return 0;
}

#if D2_LUA_FFI_DUMP_LINKED
namespace {

struct Field {
    size_t nOffset;
    size_t nSize;
};
struct Layout {
    size_t nSize = 0;
    std::map<std::string, Field> aFields;
};

void Collect(const char* pszLine, void* pUser) {
    std::string& s = *(std::string*)pUser;
    s += pszLine;
    s += '\n';
}

std::vector<std::string> Split(const std::string& s, char c) {
    std::vector<std::string> out;
    size_t i = 0;
    for (;;) {
        size_t j = s.find(c, i);
        out.push_back(s.substr(i, j == std::string::npos ? std::string::npos : j - i));
        if (j == std::string::npos) {
            return out;
        }
        i = j + 1;
    }
}

std::map<std::string, Layout> Layouts(const std::string& sDump) {
    std::map<std::string, Layout> out;
    for (const std::string& line : Split(sDump, '\n')) {
        std::vector<std::string> f = Split(line, '\t');
        if (f[0] == "R" && f.size() >= 6) {
            out[f[1]].nSize = (size_t)strtoul(f[4].c_str(), nullptr, 10);
        } else if (f[0] == "F" && f.size() >= 6) {
            out[f[1]].aFields[f[3]] = { (size_t)strtoul(f[4].c_str(), nullptr, 10), (size_t)strtoul(f[5].c_str(), nullptr, 10) };
        }
    }
    return out;
}

// A record of the compiler's size, zeroed, written and read at the compiler's offsets.
struct Mem {
    const Layout* pLayout = nullptr;
    std::vector<uint8_t> aBytes;
    bool Has(const char* pszField) const {
        return pLayout && pLayout->aFields.count(pszField);
    }
    void Put(const char* pszField, uint64_t v) {
        const Field& f = pLayout->aFields.at(pszField);
        memcpy(aBytes.data() + f.nOffset, &v, f.nSize <= sizeof(v) ? f.nSize : sizeof(v));  // little-endian on both targets
    }
    uint64_t Get(const char* pszField) const {
        const Field& f = pLayout->aFields.at(pszField);
        uint64_t v = 0;
        memcpy(&v, aBytes.data() + f.nOffset, f.nSize <= sizeof(v) ? f.nSize : sizeof(v));
        return v;
    }
    void* Ptr() {
        return aBytes.data();
    }
};

Mem Make(const std::map<std::string, Layout>& aLayouts, const char* pszRecord) {
    Mem m;
    auto it = aLayouts.find(pszRecord);
    if (it != aLayouts.end()) {
        m.pLayout = &it->second;
        m.aBytes.assign(it->second.nSize, 0);
    }
    return m;
}

template <class P>
P Via(P pDirect, const char* pszPath) {
    if (D2LuaOv_CanPatch()) {
        return pDirect;
    }
    const D2LuaOvEntry* e = D2LuaOv_Find(pszPath);
    return e && e->pThunk ? (P)e->pThunk : pDirect;
}

std::string Num(uint64_t v) {
    return std::to_string((unsigned long long)v);
}

}  // namespace

void RunFfiTests(const char* pszRoot) {
    printf("--- the raw tier's record layouts\n");
    int nRecords = 0;
    D2LuaFfi_Cdefs(&nRecords);
    std::string sDump;
    D2LuaFfiDump(Collect, &sDump);
    std::map<std::string, Layout> aLayouts = Layouts(sDump);
    printf("  %d records declared on this target, %d in the compiler's dump\n", nRecords, (int)aLayouts.size());

    // Every declared record is the compiler's, member by member.
    lua_State* L = FfiState();
    int nDeclared = D2LuaFfi_Declare(L, lua_gettop(L));
    Check(nDeclared == nRecords && nRecords > 0, "the verified layouts declare in a fresh state");
    std::string sOut;
    bool bRan = Probe(L, lua_gettop(L), "", sDump, sOut);
    lua_close(L);
    int nOk = 0, nBad = 0;
    std::map<std::string, std::string> aVerdict;
    for (const std::string& line : Split(sOut, '\n')) {
        std::vector<std::string> f = Split(line, '\t');
        if (f[0] != "V" || f.size() < 3) {
            continue;
        }
        aVerdict[f[1]] = f[2];
        if (f[2] == "ok") {
            nOk++;
        } else if (f[2] != "not declared in luajit") {
            if (nBad++ < 5) {
                printf("  %s: %s\n", f[1].c_str(), f[2].c_str());
            }
        }
    }
    Check(bRan && nOk == nRecords && nBad == 0,
          "  every declared record has the compiler's size, alignment, member offsets and sizes, and bitfields");
    auto ok = [&](const char* pszRecord) {
        auto it = aVerdict.find(pszRecord);
        return it != aVerdict.end() && it->second == "ok";
    };

    // Through the raw tier: the records arrive as their cdata, fields at the compiler's offsets.
    D2LuaRuntime* pRt =
        TestMakeRuntime(D2LUA_SIDE_SERVER, { std::string(pszRoot) + "/Redivivus/Lua/test/override-mods" }, { "ovffi" }, "", {}, {}, { "ovffi" });
    if (!pRt) {
        Check(0, "raw tier runtime");
        return;
    }
    const char* const apRecords[] = { "D2UnitStrc", "D2SkillStrc", "D2SkillListStrc", "D2DynamicPathStrc", "D2RoomStrc", "D2StatListStrc" };
    for (const char* pszRecord : apRecords) {
        if (!ok(pszRecord)) {
            printf("SKIP %s is not declared on this target: %s\n", pszRecord, aVerdict.count(pszRecord) ? aVerdict[pszRecord].c_str() : "not compiled");
        }
    }
    // the sizes and offsets the mod's patch logged against the compiler's
    {
        std::string sWant = "[ovffi] ffi layout";
        auto add = [&](const char* pszRecord, const char* pszField) {
            const Layout& l = aLayouts[pszRecord];
            sWant += " " + (ok(pszRecord) ? Num(l.nSize) : std::string("x"));
            sWant += " " + (ok(pszRecord) && l.aFields.count(pszField) ? Num(l.aFields.at(pszField).nOffset) : std::string("x"));
        };
        add("D2UnitStrc", "nUnitGUID");
        add("D2SkillStrc", "nPar1");
        add("D2DynamicPathStrc", "tSavedTargetCoord");
        add("D2RoomStrc", "nIdleTicks");
        add("D2StatListStrc", "nFlags");
        CheckLogged(sWant.c_str(), "  in a granted mod ffi.sizeof/ffi.offsetof of the declared records are the compiler's sizeof/offsetof");
    }
    D2LuaRuntime* pWas = D2LuaOv_BindThread(D2LUA_SIDE_SERVER, pRt);
    if (ok("D2SkillStrc") && ok("D2DynamicPathStrc") && ok("D2RoomStrc") && ok("D2StatListStrc")) {
        Mem tSkill = Make(aLayouts, "D2SkillStrc"), tPath = Make(aLayouts, "D2DynamicPathStrc"), tRoom = Make(aLayouts, "D2RoomStrc"),
            tList = Make(aLayouts, "D2StatListStrc");
        tSkill.Put("nMode", 3);
        tPath.Put("tSavedTargetCoord", 321);
        tRoom.Put("nClientsMax", 5);
        tList.Put("nOwnerGUID", 0xABCDEF);
        ClearLog();
        int n = Via(&TestShared::Records, "TestShared.Records")((D2SkillStrc*)tSkill.Ptr(), (D2DynamicPathStrc*)tPath.Ptr(),
                                                                (D2RoomStrc*)tRoom.Ptr(), (D2StatListStrc*)tList.Ptr());
        CheckLogged("[ovffi] ffi records ctype<struct D2SkillStrc *> 3 321 5 11259375",
                    "  record pointers arrive as cdata of their declared type; fields read at the compiler's offsets");
        Check(n == 115 && tSkill.Get("nPar1") == 77 && tPath.Get("tSavedTargetCoord") == (1234u << 16 | 321u) && tRoom.Get("nIdleTicks") == 9 &&
                  tList.Get("nFlags") == 0x55 && tSkill.Get("nMode") == 3,
              "  fields written land at the compiler's offsets; next() takes the cdata back");
    }
    if (ok("D2UnitStrc") && ok("D2SkillListStrc") && ok("D2SkillStrc")) {
        Mem tUnit = Make(aLayouts, "D2UnitStrc"), tSkills = Make(aLayouts, "D2SkillListStrc"), tSkill = Make(aLayouts, "D2SkillStrc");
        tSkill.Put("nMode", 12);
        tSkills.Put("pFirstSkill", (uint64_t)(uintptr_t)tSkill.Ptr());
        tUnit.Put("nUnitGUID", 4711);
        tUnit.Put("nClassId", 6);
        tUnit.Put("pSkillsList", (uint64_t)(uintptr_t)tSkills.Ptr());
        ClearLog();
        D2UnitStrc* p = Via(&TestServer::Pick, "TestServer.Pick")((D2UnitStrc*)tUnit.Ptr(), nullptr, 0);
        CheckLogged("[ovffi] ffi unit ctype<struct D2UnitStrc *> 4711 6 12",
                    "  a unit arrives as struct D2UnitStrc cdata; pointer members lead to the records they point to");
        Check(p == (D2UnitStrc*)tUnit.Ptr() && tUnit.Get("nClassId") == 7 && tSkill.Get("nPar2") == 4242,
              "  written through the unit and through a pointer chain");
    }
    D2LuaOv_BindThread(D2LUA_SIDE_SERVER, pWas);
    D2LuaRt_Destroy(pRt);

    // The typed tier: the same records are opaque values, no cdata, no ffi, no layout reachable.
    pRt = TestMakeRuntime(D2LUA_SIDE_SERVER, { std::string(pszRoot) + "/Redivivus/Lua/test/override-mods" }, { "ovffityped", "ovffi" }, "",
                          {}, {}, { "ovffi" });
    if (!pRt) {
        Check(0, "typed tier runtime");
        return;
    }
    pWas = D2LuaOv_BindThread(D2LUA_SIDE_SERVER, pRt);
    {
        Mem tSkill = Make(aLayouts, "D2SkillStrc");
        ClearLog();
        Via(&TestShared::Records, "TestShared.Records")((D2SkillStrc*)tSkill.Ptr(), nullptr, nullptr, nullptr);
        CheckLogged("[ovffityped] typed records userdata false false nil nil nil nil",
                    "a typed mod's override gets an opaque record pointer: no fields, no cdata, no ffi in reach");
        CheckLogged("[ovffityped] typed next number", "  next() hands it a number back, never cdata");
    }
    D2LuaOv_BindThread(D2LUA_SIDE_SERVER, pWas);
    D2LuaRt_Destroy(pRt);
}
#else
void RunFfiTests(const char* pszRoot) {
    (void)pszRoot;
    int nRecords = 0;
    D2LuaFfi_Cdefs(&nRecords);
    printf("SKIP the raw tier's record layouts: no layout dump on this target (%d records declared)\n", nRecords);
}
#endif
#endif
