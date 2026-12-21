/* VISE plugins/luau/src/plugin.cpp: ASCII-folding, geen locale-afhankelijkheid. */
static unsigned lower_ascii(unsigned c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

static uint32_t jenkins_hash(const unsigned char *s, size_t n, int literal)
{
    uint32_t h = 0;
    for (size_t i = 0; i < n; ++i) {
        h += literal ? s[i] : lower_ascii(s[i]);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

static int jenkins(lua_State *L, int literal)
{
    size_t n;
    const unsigned char *s = (const unsigned char *)luaL_checklstring(L, 1, &n);
    lua_pushnumber(L, jenkins_hash(s, n, literal));
    return 1;
}

static int joaat(lua_State *L) { return jenkins(L, 0); }
static int joaat_lit(lua_State *L) { return jenkins(L, 1); }

static void push_hex(lua_State *L, uint64_t x)
{
    char hex[18] = {'0', 'x'};
    for (unsigned j = 0; j < 16; ++j)
        hex[17-j] = "0123456789ABCDEF"[(x >> (4*j)) & 15];
    lua_pushlstring(L, hex, sizeof(hex));
}

static uint64_t rotate_left(uint64_t x, unsigned bits)
{
    return (x << bits) | (x >> (64 - bits));
}

static uint64_t finalize64(uint64_t x)
{
    x = (x ^ (x >> 33)) * UINT64_C(0xff51afd7ed558ccd);
    x = (x ^ (x >> 33)) * UINT64_C(0xc4ceb9fe1a85ec53);
    return x ^ (x >> 33);
}

/* MurmurHash3 x64_128, seed 0, laagste 64 bits. */
static int mm3_64(lua_State *L)
{
    size_t n;
    const unsigned char *s = (const unsigned char *)luaL_checklstring(L, 1, &n);
    const uint64_t c1 = UINT64_C(0x87c37b91114253d5), c2 = UINT64_C(0x4cf5ad432745937f);
    uint64_t a = 0, b = 0;
    for (size_t i = 0; i < n;) {
        uint64_t k[2] = {0};
        size_t count = n - i < 16 ? n - i : 16;
        for (size_t j = 0; j < count; ++j) {
            unsigned c = s[i++];
            k[j/8] |= (uint64_t)(c == '\\' ? '/' : lower_ascii(c)) << (8 * (j % 8));
        }
        a ^= rotate_left(k[0] * c1, 31) * c2;
        uint64_t mix = rotate_left(k[1] * c2, 33) * c1;
        if (count < 16) {
            b ^= mix;
            break;
        }
        a = (rotate_left(a, 27) + b) * 5 + 0x52dce729;
        b = (rotate_left(b ^ mix, 31) + a) * 5 + 0x38495ab5;
    }
    b ^= n;
    a = (a ^ n) + b;
    push_hex(L, finalize64(a) + finalize64(b + a));
    return 1;
}

static unsigned hex_digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' :
           c >= 'a' && c <= 'f' ? c - 'a' + 10 :
           c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16;
}

static int anim_hash(lua_State *L)
{
    if (lua_type(L, 1) == LUA_TNUMBER) {
        double x = lua_tonumber(L, 1);
        if (!(x >= 0 && x <= UINT32_MAX && (uint32_t)x == x))
            luaL_argerror(L, 1, "anim hash must be a uint32");
        lua_pushnumber(L, x);
        return 1;
    }
    size_t n;
    luaL_checktype(L, 1, LUA_TSTRING);
    const char *s = lua_tolstring(L, 1, &n);
    while (n && (*s == ' ' || *s == '\t')) {
        ++s;
        --n;
    }
    while (n && (s[n-1] == ' ' || s[n-1] == '\t'))
        --n;
    if (!n)
        luaL_argerror(L, 1, "anim hash string is empty");
    if (n >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        if (n < 3 || n > 10)
            luaL_argerror(L, 1, "invalid anim hash");
        uint32_t hash = 0;
        for (size_t i = 2; i < n; ++i) {
            unsigned d = hex_digit(s[i]);
            if (d >= 16)
                luaL_argerror(L, 1, "invalid anim hash");
            hash = (hash << 4) | d;
        }
        lua_pushnumber(L, hash);
    } else {
        if (memchr(s, 0, n))
            luaL_argerror(L, 1, "invalid anim hash");
        lua_pushnumber(L, jenkins_hash((const unsigned char *)s, n, 0));
    }
    return 1;
}
