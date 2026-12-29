// Dust and Blades - the lie of the land: regions, places, towns, and what stands where. No drawing here.
#pragma once
namespace wastes {
constexpr float WorldR = 900;
enum Region { Dunes, Greenwood, SaltFlats, AshFields, Canyons, Regions };
struct Zone { const char* name; float x, z, r; };
inline const Zone& zone(int i) { static const Zone z[] = {{"The Dunes", 0, 0, 0}, {"The Greenwood", 430, -390, 250}, {"The Salt Flats", -480, -290, 270}, {"The Ash Fields", -390, 470, 250}, {"The Red Canyons", 470, 420, 270}}; return z[i]; }
inline float in(int region, float x, float z) { const Zone& q = zone(region); float d = length(x - q.x, z - q.z) / q.r; if (d > 1.3f) return 0; return smoothstep(1.02f, 0.72f, d + 0.16f * noise({x * 0.011f, 60 + float(region), z * 0.011f})); }
inline int regionAt(vec3 p) { for (int i = 1; i < Regions; i++) if (in(i, p.x, p.z) > 0.5f) return i; return Dunes; }

enum class Spot { Town, Bandits, Gunners, Ruins, Order, Market, Nest, Claim, Pens, Salt, Green, Cinder, Gallows, Spire, Thorn, Held }; // on a person, Town means they roam
struct Place { const char* name; vec3 at; float r; Spot kind; float level; };
inline const std::vector<Place>& places() { // new places go at the end: saves count them
    static const std::vector<Place> p = {{"Last Well", {0, 0, 0}, 24, Spot::Town, 40}, {"Bandit Camp", {78, 0, -52}, 13, Spot::Bandits, 11}, {"Gun Post", {-86, 0, -84}, 14, Spot::Gunners, 18}, {"The Old Machine", {58, 0, 104}, 17, Spot::Ruins, 18}, {"Red Order Keep", {-118, 0, 62}, 20, Spot::Order, 40},
        {"Drybone", {165, 0, 40}, 24, Spot::Market, 40}, {"Hound Nest", {-6, 0, -150}, 14, Spot::Nest, 15}, {"Broken Wells", {-46, 0, 126}, 19, Spot::Claim, 0}, {"The Pens", {92, 0, -150}, 15, Spot::Pens, 17},
        {"Saltmarket", {-430, 0, -250}, 24, Spot::Salt, 44}, {"Greenhollow", {380, 0, -330}, 24, Spot::Green, 44}, {"Cinder Hold", {-360, 0, 430}, 20, Spot::Cinder, 46}, {"Gallows Rock", {430, 0, 370}, 17, Spot::Gallows, 30}, {"The Spire", {60, 0, -560}, 26, Spot::Spire, 34}, {"Thornwatch", {545, 0, -500}, 15, Spot::Thorn, 30}};
    return p;
}
constexpr int Towns = 4, MaxPlaces = 24;
inline int townPlace(int t) { static const int p[] = {0, 5, 9, 10}; return p[t]; }
inline vec3 townAt(int t) { return places()[size_t(townPlace(t))].at; }
inline Spot holdKind(int t) { return t ? places()[size_t(townPlace(t))].kind : Spot::Held; } // whoever occupies a town lives there
inline const char* townName(int t) { return places()[size_t(townPlace(t))].name; }
inline int nearestTown(vec3 p) { int b = 0; for (int t = 1; t < Towns; t++) if (length(p.x - townAt(t).x, p.z - townAt(t).z) < length(p.x - townAt(b).x, p.z - townAt(b).z)) b = t; return b; }

inline float ground(float x, float z) {
    float dune = 3.4f * fbm({x * 0.016f, 2, z * 0.022f}, 3) + 0.5f * std::sin(x * 0.11f + 2.5f * noise({x * 0.02f, 8, z * 0.02f})) + 0.35f * noise({x * 0.09f, 5, z * 0.09f});
    float m = noise({x * 0.013f + 7, 11, z * 0.013f}) + 0.35f * noise({x * 0.05f, 4, z * 0.05f}); // mesas: flat topped, too steep to walk up
    float edge = length(x, z), far = smoothstep(250, 330, edge), green = 0, salt = 0, ash = 0, canyon = 0; if (far > 0) green = in(Greenwood, x, z), salt = in(SaltFlats, x, z), ash = in(AshFields, x, z), canyon = in(Canyons, x, z);
    float rise = 14 * far * fbm({x * 0.0042f, 21, z * 0.0042f}, 3); // the outer desert rolls more
    float rock = smoothstep(0.30f, 0.40f, m) * (9 + 6 * noise({x * 0.03f, 1, z * 0.03f})) + smoothstep(0.50f, 0.58f, m) * 7;
    if (canyon > 0) { float c = noise({x * 0.010f, 71, z * 0.010f}) + 0.3f * noise({x * 0.035f, 72, z * 0.035f}); rock = mix(rock, (smoothstep(0.02f, 0.10f, c) * 13 + smoothstep(0.20f, 0.26f, c) * 11 + smoothstep(0.38f, 0.44f, c) * 9) * (1 + 0.15f * noise({x * 0.05f, 73, z * 0.05f})), canyon); }
    if (green > 0) { rock *= 1 - green; dune = mix(dune, 1.6f * noise({x * 0.03f, 31, z * 0.03f}) + 0.3f * noise({x * 0.12f, 32, z * 0.12f}), green); }
    if (salt > 0) { rock *= 1 - salt; rise *= 1 - salt; dune = mix(dune, -2 + 0.10f * noise({x * 0.05f, 41, z * 0.05f}), salt); }
    if (ash > 0) { float s = ridged({x * 0.012f, 51, z * 0.012f}, 3); rock = mix(rock, 20 * smoothstep(0.62f, 0.86f, s), ash); }
    rock = std::max(rock, smoothstep(WorldR - 60, WorldR + 55, edge) * (85 + 40 * noise({x * 0.012f, 6, z * 0.012f}) + 14 * noise({x * 0.05f, 7, z * 0.05f})));
    float keep = 1; for (auto& p : places()) if (std::fabs(x - p.at.x) < p.r + 16 && std::fabs(z - p.at.z) < p.r + 16) keep = std::min(keep, smoothstep(p.r * 0.85f, p.r + 16, length(x - p.at.x, z - p.at.z)));
    return dune * (0.12f + 0.88f * keep) + rise + rock * keep;
}
struct Block { vec3 at; float r, h; bool gate = false; }; // things you can't walk through

struct Trunk { vec3 at; float scale, yaw; int kind; vec3 tint; };
inline const std::vector<Trunk>& trunks() { // every tree in the Greenwood
    static const std::vector<Trunk> v = [] {
        std::vector<Trunk> t; const Zone& g = zone(Greenwood); constexpr float gap = 4.3f; int n = int(g.r * 1.1f / gap); for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++) {
            uint32_t h = hash3i(i, 5150, j); auto part = [&](int k) { return float(hash32(h + uint32_t(k) * 7717u) & 0xffff) / 65536.f; }; float x = g.x + (float(i) + part(1)) * gap, z = g.z + (float(j) + part(2)) * gap, w = in(Greenwood, x, z), open = noise({x * 0.017f, 90, z * 0.017f}); if (part(3) > w * 1.1f - 0.25f || open > 0.24f) continue;
            bool clear = true; for (auto& p : places()) clear &= length(x - p.at.x, z - p.at.z) > p.r + 5; if (!clear) continue; float y = ground(x, z); if (std::fabs(ground(x + 1, z) - y) + std::fabs(ground(x, z + 1) - y) > 1.2f) continue;
            t.push_back({{x, y - 0.1f, z}, part(4) < 0.2f ? 0.45f + 0.3f * part(5) : 0.8f + 0.5f * part(5), part(6) * 6.283f, int(h >> 8 & 3), vec3(0.8f + 0.4f * part(7)) * vec3(1 + 0.3f * part(8), 1, 0.9f)}); }
        return t; }();
    return v;
}
} // namespace wastes
