#include "aura/aura_atomic_fs.h"
#include "aura/aura_hotkeys.h"
#include "aura/aura_launch_state.h"
#include "aura/aura_resolve_save.h"
#include "aura/pico_loader_header.h"
#include "aura/backdrop_fx.hpp"
#include "aura/color.hpp"
#include "aura/gift_unwrap.hpp"
#include "aura/i18n.hpp"
#include "aura/metadata.hpp"
#include "aura/nds_banner.hpp"
#include "aura/physics.hpp"
#include "aura/profiles.hpp"
#include "aura/schema_contract.hpp"
#include "aura/shelves.hpp"
#include "aura/theme.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int gPassed = 0;
int gFailed = 0;

void Check(bool cond, const char* expr, const char* testName, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s (line %d): %s\n", testName, line, expr);
        ++gFailed;
    }
}

#define CHECK(expr) Check((expr), #expr, __func__, __LINE__)

void TestColorContrastAndGlassPrism() {
    using namespace aura;
    // Light theme accent ink must keep >= 4.5:1 contrast on light paper.
    const Rgb8 lightPaper(247, 235, 242);
    Rgb8 brightPink(255, 141, 184);
    Rgb8 lightInk = ContrastAccentInk(brightPink, true);
    CHECK(ContrastRatio(lightInk, lightPaper) >= 4.5);

    // Dark theme keeps bright readable accents.
    Rgb8 dimAccent(40, 32, 60);
    Rgb8 darkInk = ContrastAccentInk(dimAccent, false);
    CHECK(RelativeLuminance(darkInk) > RelativeLuminance(dimAccent));

    // Glass prism palette takes on cover color tint and brightens specular rim.
    Rgb8 cover(56, 150, 245);
    GlassPrismPalette prism = DeriveGlassPrismPalette(cover, false);
    CHECK(prism.specularRim.r > cover.r);
    CHECK(prism.specularRim.b >= cover.b);
    CHECK(prism.baseTint.b > prism.baseTint.r);
    CHECK(prism.bodyAlpha == 76);

    GlassPrismPalette lightPrism = DeriveGlassPrismPalette(cover, true);
    CHECK(lightPrism.bodyAlpha == 92);
    CHECK(Rgb5::FromRgb8(Rgb8(255, 0, 255)).ToRgb555() == static_cast<uint16_t>(31 | (31 << 10)));
    ++gPassed;
}

void TestCanonicalThemesAndJsonRoundTrip() {
    using namespace aura;
    const auto& themes = CanonicalThemes();
    CHECK(themes.size() == 10);

    for (const auto& t : themes) {
        double textRatio = ContrastRatio(t.TextPrimary(), t.BackgroundBottom());
        double inkRatio = ContrastRatio(t.AccentInk(), t.BackgroundBottom());
        CHECK(textRatio >= 7.0);
        CHECK(inkRatio >= 4.2);

        std::string json = SerializeThemeJson(t);
        auto parsed = ParseThemeJson(json, t.id);
        CHECK(parsed.has_value());
        CHECK(parsed->name == t.name);
        CHECK(parsed->darkTheme == t.darkTheme);
        CHECK(parsed->primaryColor == t.primaryColor);
    }

    CHECK(IsKnownLightThemeId("sakura-light"));
    CHECK(IsKnownLightThemeId("matcha-cream"));
    CHECK(IsKnownLightThemeId("porcelain-mono"));
    CHECK(!IsKnownLightThemeId("cyber-berry"));
    CHECK(!IsKnownLightThemeId("oled-pitch"));

    // Read an actual serialized file from themes/sakura/theme.json
    std::ifstream ifs("themes/sakura/theme.json");
    CHECK(ifs.good());
    std::ostringstream buf;
    buf << ifs.rdbuf();
    auto sakuraParsed = ParseThemeJson(buf.str(), "sakura");
    CHECK(sakuraParsed.has_value());
    CHECK(sakuraParsed->name == "Sakura Twilight");
    CHECK(sakuraParsed->darkTheme == true);
    ++gPassed;
}

void TestInertialScrollerAndParallax() {
    using namespace aura;
    InertialScroller scroller;
    scroller.SetBounds(0.0f, 300.0f);
    scroller.EndDrag(24.0f);
    for (int i = 0; i < 120; ++i) {
        scroller.UpdateFrame();
    }
    CHECK(scroller.Offset() > 100.0f && scroller.Offset() <= 300.0f);
    CHECK(!scroller.IsMoving());

    // Overscroll past minimum springs cleanly back to 0.
    scroller.JumpTo(0.0f);
    scroller.BeginDrag();
    scroller.DragDelta(-40.0f);
    scroller.EndDrag(-12.0f);
    CHECK(scroller.Offset() < 0.0f);
    for (int i = 0; i < 60; ++i) {
        scroller.UpdateFrame();
    }
    CHECK(std::fabs(scroller.Offset()) < 0.5f);

    // 3D depth = 0 flattens all layers cleanly to 2D.
    Parallax3DState flat = SolveParallax3D(0.0f, 0.8f, -0.5f);
    CHECK(flat.bgShiftX == 0.0f && flat.petalShiftX == 0.0f && flat.heroShiftX == 0.0f && flat.heroStereoPx == 0.0f);

    Parallax3DState deep = SolveParallax3D(1.0f, 1.0f, 0.0f);
    CHECK(deep.bgShiftX < 0.0f);
    CHECK(deep.heroShiftX > deep.petalShiftX);
    CHECK(deep.heroStereoPx > 5.0f);

    GlassEdgeHighlight rim = SolveGlassEdgeHighlight(1.0f, 0.5f, -0.5f);
    CHECK(rim.specularAlpha01 >= 0.45f && rim.specularAlpha01 <= 1.0f);
    ++gPassed;
}

void TestGiftUnwrap4BeatSequence() {
    using namespace aura;
    GiftUnwrapSequence seq;
    CHECK(seq.Beat() == GiftBeat::Idle);
    seq.Start();
    CHECK(seq.Beat() == GiftBeat::Charging);

    seq.Advance(0.20f);
    GiftFrameState s1 = seq.Evaluate();
    CHECK(s1.beat == GiftBeat::Charging);
    CHECK(s1.glowRadius01 > 0.4f);
    CHECK(!s1.revealVisible);

    seq.Advance(0.30f);  // Total 0.50s -> inside Burst
    GiftFrameState s2 = seq.Evaluate();
    CHECK(s2.beat == GiftBeat::Burst);
    CHECK(s2.shockwaveScale > 0.25f);

    seq.Advance(0.35f);  // Total 0.85s -> inside Reveal
    GiftFrameState s3 = seq.Evaluate();
    CHECK(s3.beat == GiftBeat::Reveal);
    CHECK(s3.revealVisible);
    CHECK(s3.revealScale >= 0.25f);

    seq.Advance(1.00f);  // Finishes cleanly
    GiftFrameState s4 = seq.Evaluate();
    CHECK(s4.beat == GiftBeat::Done);
    CHECK(std::fabs(s4.revealScale - 1.0f) < 1e-4f);

    auto particles = GiftUnwrapSequence::BurstParticles(Rgb8(255, 165, 99));
    CHECK(particles.size() == 18);
    CHECK(particles[0].color == Rgb8(255, 165, 99));
    ++gPassed;
}

void TestMetadataPathsAndHelpers() {
    using namespace aura;
    CHECK(AuraPaths::SettingsPath(EcosystemPlatform::Ctr3ds) == "/_aura/settings.json");
    CHECK(AuraPaths::SettingsPath(EcosystemPlatform::NtrPico) == "/_pico/settings.json");
    CHECK(AuraPaths::ThemeJsonPath(EcosystemPlatform::Ctr3ds, "sakura") == "/_aura/themes/sakura/theme.json");
    CHECK(AuraPaths::CoversDir(EcosystemPlatform::Ctr3ds, "3ds") == "/_aura/covers/3ds");

    char code[8] = {};
    CopyGameCode4(code, sizeof(code), "AENE-USA");
    CHECK(std::string(code) == "AENE");
    CopyGameCode4(code, sizeof(code), "AB");
    CHECK(std::string(code) == "AB");
    CHECK(FormatTitleIdHex(0x0004000000030800ULL) == "0004000000030800");

    uint16_t rtcLag = PackDate(2000, 1, 1);
    uint16_t logDates[] = {PackDate(2026, 12, 1), PackDate(2026, 12, 15)};
    CHECK(ResolveActivityAnchorDate(rtcLag, logDates, 2) == PackDate(2026, 12, 15));

    AuraSettings st;
    st.darkModeOverride = 9;
    st.depth3dPercent = 250;
    st.guestPin = "ab";
    st.locale = "invalid";
    st.Clamp();
    CHECK(st.darkModeOverride == 0);
    CHECK(st.depth3dPercent == 100);
    CHECK(st.guestPin == "1234");
    CHECK(st.locale == "en");
    CHECK(AuraPaths::LogsDir(EcosystemPlatform::Ctr3ds) == "/_aura/logs");
    CHECK(AuraPaths::BackupsDir(EcosystemPlatform::Ctr3ds) == "/_aura/backups");
    CHECK(AuraPaths::BacklogPath(EcosystemPlatform::Ctr3ds) == "/_aura/backlog.json");
    CHECK(AuraPaths::CheckpointSavesDir() == "/3ds/Checkpoint/saves");
    CHECK(AuraPaths::CheckpointExtDataDir() == "/3ds/Checkpoint/extdata");
    CHECK(AuraPaths::Covers3dsDir() == "/_aura/covers/3ds");
    CHECK(AuraPaths::ShelvesPath(EcosystemPlatform::Ctr3ds) == "/_aura/shelves.json");
    CHECK(AuraPaths::RosalinaScreenshotsDir() == "/luma/screenshots");

    st.autoDayNight = true;
    st.dayThemeId = "sakura-light";
    st.nightThemeId = "midnight-ocean";
    st.dayStartHour = 7;
    st.nightStartHour = 19;
    CHECK(IsDaytimeHour(12, 7, 19));
    CHECK(!IsDaytimeHour(22, 7, 19));
    CHECK(ResolveDayNightThemeId(st, 10) == "sakura-light");
    CHECK(ResolveDayNightThemeId(st, 22) == "midnight-ocean");

    CustomShelf cozy{"cozy", "Cozy Games", PickShelfAccent(1), {}};
    CHECK(ToggleShelfItem(cozy, "0004000000086300"));
    CHECK(ShelfContainsItem(cozy, "0004000000086300"));
    CHECK(!ToggleShelfItem(cozy, "0004000000086300"));
    CHECK(SlugifyShelfId("Zelda & Cozy!") == "zelda-cozy");

    CHECK(std::string(BacklogRibbonLabel(BacklogRibbon::Playing)) == "Playing");
    CHECK(std::string(BacklogRibbonSlug(BacklogRibbon::Completed100)) == "completed_100");
    CHECK(ParseBacklogRibbon("completed_100") == BacklogRibbon::Completed100);
    CHECK(ParseBacklogRibbon("backlog") == BacklogRibbon::Backlog);
    CHECK(NextBacklogRibbon(BacklogRibbon::Backlog) == BacklogRibbon::None);

    // i18n lookup + cycle
    CHECK(LocaleFromCode("es") == Locale::Es);
    CHECK(LocaleFromCode("unknown") == Locale::En);
    CHECK(std::string(Tr(Locale::Es, UiStr::Launch)) == "Iniciar");
    CHECK(std::string(Tr(Locale::De, UiStr::System)) == "System");
    CHECK(NextLocale(Locale::De) == Locale::En);
    ++gPassed;
}

void TestNdsStaticAndAnimatedDsiBannerDecode() {
    using namespace aura;
    std::vector<uint8_t> banner(0x23C0, 0);
    banner[0] = 0x03; banner[1] = 0x01;  // v0x0103

    // Static frame + animated frame 0 & frame 1 palettes
    banner[0x0222] = 0x1F; banner[0x0223] = 0x00;  // color 1 = pure red BGR555
    banner[0x0020] = 0x01;                         // pixel(0,0) = 1
    banner[0x1240] = 0x01;                         // anim frame 0 pixel(0,0) = 1
    banner[0x1440] = 0x01;                         // anim frame 1 pixel(0,0) = 1
    banner[0x2242] = 0x1F; banner[0x2243] = 0x00;  // anim pal 0 color 1 = red
    banner[0x2262] = 0x00; banner[0x2263] = 0x7C;  // anim pal 1 color 1 = blue

    // Sequence tokens: step 0 = bmp 0, pal 0, dur 10; step 1 = bmp 1, pal 1, dur 10
    uint16_t t0 = 10u | (0u << 8) | (0u << 11);
    uint16_t t1 = 10u | (1u << 8) | (1u << 11);
    banner[0x2340] = static_cast<uint8_t>(t0 & 0xFF); banner[0x2341] = static_cast<uint8_t>(t0 >> 8);
    banner[0x2342] = static_cast<uint8_t>(t1 & 0xFF); banner[0x2343] = static_cast<uint8_t>(t1 >> 8);
    uint16_t animCrc = NdsBannerCrc16(banner.data() + 0x1240, 0x1180);
    banner[0x0008] = static_cast<uint8_t>(animCrc & 0xFF);
    banner[0x0009] = static_cast<uint8_t>(animCrc >> 8);

    NdsBannerAnim anim;
    CHECK(DecodeNdsBanner32(banner.data(), banner.size(), anim));
    CHECK(anim.valid && anim.animated);
    CHECK(anim.frameCount == 2);
    CHECK(anim.FrameIndexAtTick(3) == 0);
    CHECK(anim.FrameIndexAtTick(13) == 1);
    CHECK(anim.FrameIndexAtTick(23) == 0);
    CHECK(anim.frames[0][0] != anim.frames[1][0]);
    ++gPassed;
}

void TestSharedSchemasAndGoldenFixtures() {
    using namespace aura;
    auto readAll = [](const char* rel) -> std::string {
        std::ifstream ifs(rel);
        std::ostringstream buf;
        buf << ifs.rdbuf();
        return buf.str();
    };

    std::string settingsJson = readAll("schemas/golden/settings_golden.json");
    CHECK(!settingsJson.empty());
    CHECK(ValidateSettingsJsonKeys(settingsJson));

    std::string themeJson = readAll("schemas/golden/theme_golden.json");
    CHECK(!themeJson.empty());
    CHECK(ValidateThemeJsonKeys(themeJson));
    CHECK(ParseThemeJson(themeJson, "sakura").has_value());

    std::string backlogJson = readAll("schemas/golden/backlog_golden.json");
    CHECK(!backlogJson.empty());
    CHECK(ValidateBacklogJsonKeys(backlogJson));
    CHECK(AuraPaths::EffectsDir(EcosystemPlatform::Ctr3ds) == "/_aura/effects");
    CHECK(AuraPaths::EffectsDir(EcosystemPlatform::NtrPico) == "/_pico/effects");
    ++gPassed;
}

void TestBackdropFxParsingClampingAndFallbacks() {
    using namespace aura;
    auto readAll = [](const char* rel) -> std::string {
        std::ifstream ifs(rel);
        std::ostringstream buf;
        buf << ifs.rdbuf();
        return buf.str();
    };

    // 1. Parse and verify all 6 canonical effect.json packs on disk.
    auto builtIns = LoadBuiltInBackdropEffects();
    CHECK(builtIns.size() == 6);

    const char* ids[6] = {"prism-rays", "sakura-drift", "silk-wave", "aurora-mesh", "starlight-bokeh", "calm"};
    for (const char* id : ids) {
        std::string path = std::string("effects/") + id + "/effect.json";
        std::string raw = readAll(path.c_str());
        CHECK(!raw.empty());
        CHECK(ValidateEffectJsonKeys(raw));
        BackdropEffectSpec spec;
        CHECK(ParseBackdropEffectJson(raw, id, spec));
        CHECK(spec.id == id);
    }

    // Verify specific locked visual caps & whisper-soft silk wave parameters.
    const auto* prism = ResolveEffectForTarget(builtIns, "prism-rays", FxTarget::N3ds, false);
    CHECK(prism && prism->layers.size() == 2 && prism->layers[1].kind == FxLayerKind::CaseRefraction);
    CHECK(prism->layers[1].n3ds.count == 5 && prism->layers[1].n3ds.extraCaustic);
    CHECK(prism->layers[1].o3ds.count == 3 && !prism->layers[1].o3ds.extraCaustic);

    const auto* sakura = ResolveEffectForTarget(builtIns, "sakura-drift", FxTarget::N3ds, false);
    CHECK(sakura && sakura->layers.size() == 3);
    CHECK(sakura->layers[1].n3ds.count == 32 && sakura->layers[1].o3ds.count == 16 && sakura->layers[1].ds.count == 12);

    const auto* silk = ResolveEffectForTarget(builtIns, "silk-wave", FxTarget::N3ds, false);
    CHECK(silk && silk->layers.size() == 2 && silk->layers[1].kind == FxLayerKind::Ribbons);
    CHECK(silk->layers[1].opacity >= 0.05f && silk->layers[1].opacity <= 0.08f);
    CHECK(silk->layers[1].crestOpacity >= 0.18f && silk->layers[1].crestOpacity <= 0.22f);
    CHECK(silk->layers[1].amplitude >= 6.0f && silk->layers[1].amplitude <= 10.0f);
    CHECK(silk->layers[1].n3ds.count == 3 && silk->layers[1].n3ds.secondary == 48);
    CHECK(silk->layers[1].o3ds.count == 2 && silk->layers[1].o3ds.secondary == 24);
    CHECK(silk->layers[1].ds.count == 2 && silk->layers[1].ds.secondary == 16);

    const auto* aurora = ResolveEffectForTarget(builtIns, "aurora-mesh", FxTarget::N3ds, false);
    CHECK(aurora && aurora->layers[1].n3ds.count == 8 && aurora->layers[1].n3ds.secondary == 6);
    CHECK(aurora->layers[1].o3ds.count == 6 && aurora->layers[1].o3ds.secondary == 4);

    const auto* bokeh = ResolveEffectForTarget(builtIns, "starlight-bokeh", FxTarget::Ds, false);
    CHECK(bokeh && bokeh->layers[1].n3ds.count == 18 && bokeh->layers[1].o3ds.count == 10 && bokeh->layers[1].ds.count == 8);

    // 2. Target fallback + Reduce Motion enforcement.
    const auto* dsPrism = ResolveEffectForTarget(builtIns, "prism-rays", FxTarget::Ds, false);
    CHECK(dsPrism && dsPrism->id == "sakura-drift");
    const auto* dsAurora = ResolveEffectForTarget(builtIns, "aurora-mesh", FxTarget::Ds, false);
    CHECK(dsAurora && dsAurora->id == "sakura-drift");
    const auto* reduced = ResolveEffectForTarget(builtIns, "prism-rays", FxTarget::N3ds, true);
    CHECK(reduced && reduced->id == "calm");

    // 3. Clamping malformed / extreme SD effect JSON (layers > 4, particle counts = 9999, sprite > 64, path traversal).
    const std::string wildJson = R"({
      "schemaVersion": 1,
      "id": "Wild Effect!!",
      "name": "Wild",
      "targets": ["n3ds", "o3ds", "ds"],
      "layers": [
        { "kind": "gradient", "opacity": 5.0 },
        { "kind": "particles", "shape": "sprite", "sprite": "../../etc/passwd", "spriteMaxW": 256, "spriteMaxH": 128,
          "opacity": -2.0, "speed": 99.0, "amplitude": 999.0,
          "tiers": { "n3ds": { "count": 9999 }, "o3ds": { "count": 9999 }, "ds": { "count": 9999 } } },
        { "kind": "ribbons", "tiers": { "n3ds": { "count": 50, "secondary": 500 }, "o3ds": { "count": 20, "secondary": 200 }, "ds": { "count": 10, "secondary": 100 } } },
        { "kind": "case_refraction", "tiers": { "n3ds": { "count": 99 }, "o3ds": { "count": 99 }, "ds": { "count": 99, "extraCaustic": true } } },
        { "kind": "mesh_grid", "tiers": { "n3ds": { "count": 99, "secondary": 99 } } }
      ]
    })";
    BackdropEffectSpec clamped;
    CHECK(ParseBackdropEffectJson(wildJson, "fallback", clamped));
    CHECK(clamped.layers.size() == 4);
    CHECK(clamped.id == "wildeffect");
    CHECK(clamped.layers[0].opacity <= 1.0f);
    CHECK(clamped.layers[1].spriteFile.empty());
    CHECK(clamped.layers[1].spriteMaxW <= 64 && clamped.layers[1].spriteMaxH <= 64);
    CHECK(clamped.layers[1].opacity == 0.0f && clamped.layers[1].speed <= 4.0f && clamped.layers[1].amplitude <= 32.0f);
    CHECK(clamped.layers[1].n3ds.count <= 48 && clamped.layers[1].o3ds.count <= 24 && clamped.layers[1].ds.count <= 16);
    CHECK(clamped.layers[2].n3ds.count <= 4 && clamped.layers[2].n3ds.secondary <= 64);
    CHECK(clamped.layers[2].o3ds.count <= 3 && clamped.layers[2].o3ds.secondary <= 32);
    CHECK(clamped.layers[2].ds.count <= 2 && clamped.layers[2].ds.secondary <= 20);
    CHECK(clamped.layers[3].n3ds.count <= 6 && clamped.layers[3].o3ds.count <= 4 && clamped.layers[3].ds.count == 0);
    CHECK(!clamped.layers[3].ds.extraCaustic);

    // 4. Reject invalid schemaVersion or empty layers.
    BackdropEffectSpec bad;
    CHECK(!ParseBackdropEffectJson(R"({"schemaVersion":99,"id":"bad","name":"Bad","layers":[{"kind":"gradient"}]})", "bad", bad));
    CHECK(!ParseBackdropEffectJson(R"({"schemaVersion":1,"id":"empty","name":"Empty","layers":[]})", "empty", bad));
    ++gPassed;
}

void TestPhase0AtomicFsAndSaveResolver() {
    using namespace aura;
    // 1. Atomic write, replace, and crash recovery (.bak restoration)
    const std::string base = "/tmp/aura_atomic_test.txt";
    const std::string bak = base + ".bak";
    const std::string part = base + ".part";
    std::remove(base.c_str());
    std::remove(bak.c_str());
    std::remove(part.c_str());

    CHECK(aura_atomic_write_bytes(base.c_str(), "v1_data", 7));
    CHECK(aura_fs_file_exists(base.c_str()));
    CHECK(!aura_fs_file_exists(bak.c_str()));
    CHECK(!aura_fs_file_exists(part.c_str()));

    CHECK(aura_atomic_write_bytes(base.c_str(), "v2_updated", 10));
    CHECK(!aura_fs_file_exists(bak.c_str()));

    // Simulate power loss after dst -> dst.bak before part -> dst completed:
    std::rename(base.c_str(), bak.c_str());
    {
        FILE* pf = std::fopen(part.c_str(), "wb");
        CHECK(pf != nullptr);
        std::fwrite("partial", 1, 7, pf);
        std::fclose(pf);
    }
    CHECK(!aura_fs_file_exists(base.c_str()));
    CHECK(aura_recover_atomic_file(base.c_str()));
    CHECK(aura_fs_file_exists(base.c_str()));
    CHECK(!aura_fs_file_exists(bak.c_str()));
    CHECK(!aura_fs_file_exists(part.c_str()));
    std::remove(base.c_str());

    // 2. Deterministic DS save resolver: Owner empty vs secondary collision-free ASCII
    char outSav[128]{};
    CHECK(aura_resolve_save(true, "owner001", "AENE", "/roms/nds/Electroplankton.nds", outSav, sizeof(outSav)));
    CHECK(outSav[0] == '\0');

    CHECK(aura_resolve_effective_ds_sav_path(true, "owner001", "AENE", "sdmc:/roms/nds/Electroplankton.nds", outSav, sizeof(outSav)));
    CHECK(std::string(outSav) == "/roms/nds/Electroplankton.sav");

    char hackA[128]{}, hackB[128]{};
    CHECK(aura_resolve_save(false, "p2alice", "ADAJ", "/roms/nds/Pokemon Diamond (USA).nds", hackA, sizeof(hackA)));
    CHECK(aura_resolve_save(false, "p2alice", "ADAJ", "/roms/nds/Pokemon Diamond (Hack).nds", hackB, sizeof(hackB)));
    CHECK(std::string(hackA).rfind("/_aura/p/p2alice/nds/ADAJ_", 0) == 0);
    CHECK(std::string(hackA) != std::string(hackB));
    CHECK(std::strlen(hackA) < 64);

    // Strip sd:/sdmc:/fat: produces identical hash for same SD path
    char hackC[128]{};
    CHECK(aura_resolve_save(false, "p2alice", "ADAJ", "sdmc:/roms/nds/Pokemon Diamond (USA).nds", hackC, sizeof(hackC)));
    CHECK(std::string(hackA) == std::string(hackC));
    ++gPassed;
}

void TestPhase1LoaderContractLaunchStateAndHotkeys() {
    using namespace aura;

    // 1. pload_header7_t v4 & PLE1 entryPoint safety guard
    pload_header7_t hdr{};
    hdr.apiVersion = 3;
    hdr.entryPoint = static_cast<pload_ptr32_t>(0x06000400u);  // UNSAFE: sits inside enhanced block!
    hdr.enhanced.magic = PLOAD_ENHANCED_MAGIC;
    hdr.enhanced.flags = 0;
    hdr.enhanced.exitComboKeys = 0;
    CHECK(!pload_has_safe_enhanced_block(&hdr));
    CHECK(!pload_apply_extended_header(&hdr, 2, true, PLOAD_ENHANCED_FLAG_QUICK_RETURN, AURA_DEFAULT_QUICK_RETURN));
    CHECK(hdr.v4.gameLanguage == 0);  // apiVersion < 4 must NOT write v4
    CHECK(hdr.enhanced.flags == 0);   // unsafe entryPoint must NOT write PLE1

    hdr.apiVersion = 4;
    hdr.entryPoint = static_cast<pload_ptr32_t>(0x06000490u);  // SAFE: strictly past 0x48C
    CHECK(pload_has_safe_enhanced_block(&hdr));
    CHECK(pload_apply_extended_header(&hdr, 2, true, PLOAD_ENHANCED_FLAG_QUICK_RETURN, AURA_DEFAULT_QUICK_RETURN));
    CHECK(hdr.v4.gameLanguage == 2);
    CHECK(hdr.enhanced.flags == PLOAD_ENHANCED_FLAG_QUICK_RETURN);
    CHECK(hdr.enhanced.exitComboKeys == AURA_DEFAULT_QUICK_RETURN);

    // 2. launch.json atomic round-trip & playframes= parser
    AuraLaunchState lst{};
    std::snprintf(lst.uid8, sizeof(lst.uid8), "alice002");
    std::snprintf(lst.romPath, sizeof(lst.romPath), "/roms/nds/Mario Kart DS.nds");
    std::snprintf(lst.gameCode, sizeof(lst.gameCode), "AMCE");
    std::snprintf(lst.savePath, sizeof(lst.savePath), "/_aura/p/alice002/nds/AMCE_4f.sav");
    std::snprintf(lst.loaderId, sizeof(lst.loaderId), "rasalopa");
    lst.launchedAtUtc = 1797336254ULL;
    const std::string lpath = "/tmp/aura_launch_state_test.json";
    std::remove(lpath.c_str());
    CHECK(aura_save_launch_state_atomic(lpath.c_str(), &lst));

    AuraLaunchState consumed{};
    CHECK(aura_load_and_consume_launch_state(lpath.c_str(), &consumed));
    CHECK(consumed.valid && std::string(consumed.uid8) == "alice002");
    CHECK(std::string(consumed.romPath) == "/roms/nds/Mario Kart DS.nds");
    CHECK(consumed.launchedAtUtc == 1797336254ULL);
    CHECK(!aura_fs_file_exists(lpath.c_str()));  // Consumed cleanly

    const char* argvSim[3] = {"sd:/_picoboot.nds", "--extra", "playframes=36000"};
    uint32_t frames = 0;
    CHECK(aura_parse_playframes_arg(3, argvSim, &frames));
    CHECK(frames == 36000u);

    // 3. Centralized hotkey validation rejects collisions & single buttons
    char err[128]{};
    CHECK(aura_validate_hotkey_set(AURA_DEFAULT_QUICK_RETURN, AURA_KEY_L | AURA_KEY_R | AURA_KEY_X, AURA_KEY_SLIPPERSTREE_RTS_A, err, sizeof(err)));
    CHECK(!aura_validate_hotkey_set(AURA_KEY_A, 0, 0, err, sizeof(err)));
    CHECK(!aura_validate_hotkey_set(AURA_KEY_SDK_SOFT_RESET, 0, 0, err, sizeof(err)));
    CHECK(!aura_validate_hotkey_set(AURA_KEY_SLIPPERSTREE_RTS_A, 0, 0, err, sizeof(err)));
    CHECK(!aura_validate_hotkey_set(AURA_DEFAULT_QUICK_RETURN, AURA_DEFAULT_QUICK_RETURN, 0, err, sizeof(err)));
    ++gPassed;
}

void TestPhase2MultiUserProfilesContract() {
    using namespace aura;

    CHECK(std::string(ProfilePaths::ManifestPath()) == "/_aura/profiles/profiles.json");
    CHECK(ProfilePaths::NdsSavesDir("alice002") == "/_aura/p/alice002/nds");
    CHECK(ProfilePaths::Ctr3dsSavesDir("alice002") == "/_aura/p/alice002/3ds");
    CHECK(SanitizeProfileUid8("Al!ce 2026!!") == "alce2026");

    std::string gen = GenerateProfileUid8("Abel's Kid!", 42u);
    CHECK(gen.size() == 8 && SanitizeProfileUid8(gen) == gen);

    CHECK(IsValidKidLockPin(""));
    CHECK(IsValidKidLockPin("UDLR"));
    CHECK(!IsValidKidLockPin("1234"));
    CHECK(!IsValidKidLockPin("UDL"));

    UserProfile owner = DefaultOwnerProfile();
    UserProfile alice;
    alice.uid8 = "alice002";
    alice.displayName = "Alice";
    alice.avatarId = 3;
    alice.accentColor = ProfileAvatarPresetColor(3);
    alice.pinCombo = "ABXY";
    alice.themeId = "sakura-light";
    alice.backdropFxId = "silk-wave";
    alice.languageOverride = 2;
    alice.exitComboKeys = AURA_KEY_L | AURA_KEY_R | AURA_KEY_Y;
    alice.isOwner = false;

    CHECK(VerifyKidLockPin(alice, "abxy"));
    CHECK(!VerifyKidLockPin(alice, "UDLR"));

    ProfilesManifest man;
    man.activeUid = "alice002";
    man.showBootPicker = true;
    man.profiles = {owner, alice};

    std::string raw = SerializeProfilesManifestJson(man);
    ProfilesManifest parsed;
    CHECK(ParseProfilesManifestJson(raw, parsed));
    CHECK(parsed.activeUid == "alice002");
    CHECK(parsed.profiles.size() == 2);
    CHECK(parsed.profiles[0].isOwner && !parsed.profiles[1].isOwner);
    CHECK(parsed.profiles[1].themeId == "sakura-light");
    CHECK(parsed.profiles[1].backdropFxId == "silk-wave");
    CHECK(parsed.profiles[1].languageOverride == 2);
    CHECK(IsSharedSaveNoticeRequired(true, false, false, false));
    CHECK(!IsSharedSaveNoticeRequired(false, false, false, false));
    ++gPassed;
}

}  // namespace

int main() {
    TestColorContrastAndGlassPrism();
    TestCanonicalThemesAndJsonRoundTrip();
    TestInertialScrollerAndParallax();
    TestGiftUnwrap4BeatSequence();
    TestMetadataPathsAndHelpers();
    TestNdsStaticAndAnimatedDsiBannerDecode();
    TestSharedSchemasAndGoldenFixtures();
    TestBackdropFxParsingClampingAndFallbacks();
    TestPhase0AtomicFsAndSaveResolver();
    TestPhase1LoaderContractLaunchStateAndHotkeys();
    TestPhase2MultiUserProfilesContract();

    std::printf("=== Aura Core C++20 Tests ===\nSummary: %d passed, %d failed\n", gPassed, gFailed);
    return (gFailed == 0) ? 0 : 1;
}
