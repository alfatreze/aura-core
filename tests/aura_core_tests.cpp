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
#include "aura/nds_bootstrap_tx.hpp"
#include "aura/physics.hpp"
#include "aura/pico_swap_protocol.hpp"
#include "aura/profile_state_format.hpp"
#include "aura/profiles.hpp"
#include "aura/portrait.hpp"
#include "aura/save_swap_engine.hpp"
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

void TestPortraitContract() {
    using namespace aura;
    // Golden vector shared with Lens. A byte-order or CRC change must fail.
    std::array<uint8_t,kPortraitBytes> data{};
    std::memcpy(data.data(),"ALP1owner001",12);
    data[12]=3;
    data[13]=9;
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x){
        const unsigned p=0x8000 | x | y<<5 | (x^y)<<10;
        const auto i=16+2*(y*32+x);
        data[i]=uint8_t(p);
        data[i+1]=uint8_t(p>>8);
    }
    auto sign=[&]{
        const auto crc=PortraitCrc32(data.data(),2064);
        for(unsigned i=0;i<4;++i)data[2064+i]=uint8_t(crc>>(8*i));
        return crc;
    };
    CHECK(sign()==0x4389ca5fu);
    Portrait out{};
    auto decode=[&]{return DecodePortrait(data.data(),data.size(),"owner001",3,out);};
    CHECK(decode() && out.set==9 && out.pixels[1]==0x8401 && out.pixels[32]==0x8420);
    CHECK(!DecodePortrait(data.data(),2067,"owner001",3,out));
    CHECK(!DecodePortrait(data.data(),2069,"owner001",3,out));
    CHECK(!DecodePortrait(data.data(),2068,"owner002",3,out));
    CHECK(!DecodePortrait(data.data(),2068,"owner001",4,out));
    CHECK(!ValidPortraitUid("") && !ValidPortraitUid("owner001x") && !ValidPortraitUid("own/r001"));
    data[16]^=1;
    CHECK(!decode());
    data[16]^=1;
    for(unsigned i:{0u,4u,12u,13u,14u,15u,17u}){
        auto prev=data[i];
        data[i]=i==17?0:42;
        sign();
        CHECK(!decode());
        data[i]=prev;
    }
    data[13]=255;
    sign();
    CHECK(decode() && out.set==255);
    data[12]=12;
    sign();
    CHECK(!DecodePortrait(data.data(),data.size(),"owner001",12,out));
    ++gPassed;
}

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
    for (const auto* bad : {"playframes=1x", "playframes=429496729600", "playframes=5184001", "playframes=-1"}) {
        const char* badArgs[] = {"launcher",bad};
        CHECK(!aura_parse_playframes_arg(2,badArgs,&frames));
    }
    const char* duplicate[] = {"playframes=3600","playframes=7200"};
    CHECK(!aura_parse_playframes_arg(2,duplicate,&frames));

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
    const auto changed = [&](const std::string& token, const std::string& replacement) {
        std::string copy = raw;
        copy.replace(copy.find(token), token.size(), replacement);
        return copy;
    };
    // Persisted player identifiers must not collapse into another player's directory.
    CHECK(ParseProfilesManifestJson(changed("alice002", "ALICE002"), parsed));
    CHECK(parsed.activeUid == "alice002");
    CHECK(ParseProfilesManifestJson(changed("owner001", "OWNER001"), parsed));
    CHECK(parsed.profiles[0].uid8 == "owner001");
    CHECK(!ParseProfilesManifestJson(changed("alice002", "alice0029"), parsed));
    CHECK(!ParseProfilesManifestJson(changed("owner001", "owner/001"), parsed));
    CHECK(!ParseProfilesManifestJson(changed("ABXY", "ABXZ"), parsed));
    CHECK(!ParseProfilesManifestJson(changed(",", ""), parsed));
    CHECK(!ParseProfilesManifestJson(changed(",", ",,"), parsed));
    CHECK(!ParseProfilesManifestJson(changed("]", ",]"), parsed));
    CHECK(!ParseProfilesManifestJson(changed("{", "{,"), parsed));
    CHECK(IsSharedSaveNoticeRequired(true, false, false, false));
    CHECK(!IsSharedSaveNoticeRequired(false, false, false, false));
    ++gPassed;
}

class MockSaveSwapHost final : public aura::ISaveSwapHost {
public:
    bool eligible = true;
    bool duplicateData = true;
    uint32_t secureDeleteCalls = 0;
    uint32_t commitCalls = 0;
    std::vector<aura::SaveFileEntry> liveFiles;

    bool CheckTitleEligibleAndDuplicateData(
        uint64_t titleId, uint8_t mediaType, bool& outDuplicateData, std::string& outError) override {
        if (!eligible || titleId == 0 || mediaType != 1) {
            outError = "Not eligible";
            return false;
        }
        outDuplicateData = duplicateData;
        return true;
    }

    bool ExportLiveSaveFiles(
        uint64_t titleId, uint8_t mediaType, std::vector<aura::SaveFileEntry>& outFiles, std::string& outError) override {
        if (!eligible || titleId == 0 || mediaType != 1) {
            outError = "Cannot export";
            return false;
        }
        outFiles = liveFiles;
        return true;
    }

    bool WriteAndCommitLiveSaveFiles(
        uint64_t titleId, uint8_t mediaType, const std::vector<aura::SaveFileEntry>& files, std::string& outError) override {
        if (!eligible || titleId == 0 || mediaType != 1) {
            outError = "Cannot commit";
            return false;
        }
        liveFiles = files;
        ++commitCalls;
        return true;
    }

    bool DeleteSdSecureValue(uint64_t, std::string&) override {
        ++secureDeleteCalls;
        return true;
    }
};

void TestPhase3CheckpointSwapEngineAndCrashRecovery() {
    using namespace aura;

    const std::string root = "/tmp/aura_phase3_swap_test";
    swap_detail::RemoveDirRecursive(root);
    const uint64_t tid = 0x000400000011C400ULL;

    MockSaveSwapHost host;
    const std::vector<uint8_t> ownerBytes = {'O', 'W', 'N', '1', 0x42};
    const std::vector<uint8_t> aliceBytes = {'A', 'L', 'C', '2', 0x99};
    const std::vector<uint8_t> rogueBytes = {'H', 'O', 'M', 'E', 0x77};
    host.liveFiles = {{"/main.dat", ownerBytes}, {"/sub/slot.bin", {1, 2, 3}}};
    const std::string ownerSha = ComputeSaveFingerprint(host.liveFiles);

    // 1. Ineligible guards: Cart (mediaType == 2) and duplicateData == false
    {
        auto rCart = Swap3dsSaveProfile(root, host, tid, 2, "owner001", "alice002");
        CHECK(rCart.outcome == SwapOutcome::IneligibleTitle);

        host.duplicateData = false;
        auto rNoDup = Swap3dsSaveProfile(root, host, tid, 1, "owner001", "alice002");
        CHECK(rNoDup.outcome == SwapOutcome::DuplicateDataUnsupported);
        host.duplicateData = true;
    }

    // 2. Happy swap owner001 -> alice002 -> owner001
    {
        auto r1 = Swap3dsSaveProfile(root, host, tid, 1, "owner001", "alice002", "20261215_000000", 0, 12ULL * 1024ULL * 1024ULL, true);
        CHECK(r1.outcome == SwapOutcome::Swapped);
        CHECK(host.liveFiles.empty());  // alice starts fresh
        CHECK(host.secureDeleteCalls == 1);

        // Alice launches from Aura, writes her save, returns to Aura, and switches back to owner001
        CHECK(RecordAuraCtrLaunchSession(root, tid, "alice002", r1.incomingSha256After, 1797336250ULL, true));
        host.liveFiles = {{"/main.dat", aliceBytes}};
        CHECK(ConsumeAndTrustPendingCtrLaunchSession(root, host));
        const std::string aliceSha = ComputeSaveFingerprint(host.liveFiles);
        auto r2 = Swap3dsSaveProfile(root, host, tid, 1, "alice002", "owner001");
        CHECK(r2.outcome == SwapOutcome::Swapped);
        CHECK(ComputeSaveFingerprint(host.liveFiles) == ownerSha);
        CHECK(host.secureDeleteCalls == 2);

        // Verify alice's snapshot stayed preserved on SD
        std::vector<SaveFileEntry> aliceSaved;
        CHECK(CollectSdSaveTree(Profile3dsTitleSaveDir(root, "alice002", FormatTitleId16Hex(tid)), "", aliceSaved));
        CHECK(ComputeSaveFingerprint(aliceSaved) == aliceSha);
    }

    // 3. External HOME Menu modification -> Quarantine + ResolveQuarantinedSave
    {
        host.liveFiles = {{"/main.dat", rogueBytes}};
        auto rQ = Swap3dsSaveProfile(root, host, tid, 1, "owner001", "alice002", "20261215_120000");
        CHECK(rQ.outcome == SwapOutcome::QuarantinedNeedsOwnerChoice);
        CHECK(!rQ.quarantineDir.empty());
        CHECK(swap_detail::DirExists(rQ.quarantineDir));
        // Live save untouched on quarantine abort; owner001 snapshot also preserved!
        CHECK(host.liveFiles.size() == 1 && host.liveFiles[0].data == rogueBytes);

        std::string err;
        CHECK(ResolveQuarantinedSave(root, rQ.quarantineDir, tid, "owner001", err));
        CHECK(!swap_detail::DirExists(rQ.quarantineDir));
        // Now owner001 matches rogueBytes, so swapping to alice002 succeeds cleanly!
        auto rOk = Swap3dsSaveProfile(root, host, tid, 1, "owner001", "alice002");
        CHECK(rOk.outcome == SwapOutcome::Swapped);
        CHECK(host.liveFiles.size() == 1 && host.liveFiles[0].data == aliceBytes);

        // Restore clean baseline back to owner001 with rogueBytes -> reset to ownerBytes for crash loop
        auto rBack = Swap3dsSaveProfile(root, host, tid, 1, "alice002", "owner001");
        CHECK(rBack.outcome == SwapOutcome::Swapped);
    }

    // 4. Crash injection across Steps 1..6 + RecoverInterruptedSwap: ZERO save loss!
    for (int step = 1; step <= 6; ++step) {
        const std::string crashRoot = "/tmp/aura_phase3_crash_" + std::to_string(step);
        swap_detail::RemoveDirRecursive(crashRoot);
        MockSaveSwapHost crashHost;
        crashHost.liveFiles = {{"/main.dat", ownerBytes}};
        const std::string cOwnerSha = ComputeSaveFingerprint(crashHost.liveFiles);
        const std::vector<SaveFileEntry> alicePreset = {{"/main.dat", aliceBytes}};
        const std::string cAliceSha = ComputeSaveFingerprint(alicePreset);
        std::string wAliceErr;
        CHECK(WriteSnapshotWithManifestAtomic(
            Profile3dsTitleSaveDir(crashRoot, "alice002", FormatTitleId16Hex(tid)),
            Profile3dsTitleMetaFile(crashRoot, "alice002", FormatTitleId16Hex(tid)),
            FormatTitleId16Hex(tid), alicePreset, cAliceSha, wAliceErr));
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(crashRoot), {{FormatTitleId16Hex(tid), "owner001", cOwnerSha}}));

        auto rCrash = Swap3dsSaveProfile(crashRoot, crashHost, tid, 1, "owner001", "alice002", "20261215", step);
        CHECK(rCrash.outcome == SwapOutcome::StepFailed);

        std::string note;
        CHECK(RecoverInterruptedSwap(crashRoot, crashHost, note));
        CHECK(!aura_fs_file_exists(SwapJournalFile(crashRoot).c_str()));

        // Verify owner001 snapshot is intact in profile storage for ALL 6 crash steps:
        std::vector<SaveFileEntry> ownerDisk;
        const std::string ownerDir = Profile3dsTitleSaveDir(crashRoot, "owner001", FormatTitleId16Hex(tid));
        if (step >= 2) {
            CHECK(CollectSdSaveTree(ownerDir, "", ownerDisk));
            CHECK(ComputeSaveFingerprint(ownerDisk) == cOwnerSha);
        }

        const std::string liveAfterSha = ComputeSaveFingerprint(crashHost.liveFiles);
        if (step <= 3) {
            // Steps 1-3: rolled back cleanly; live still equals owner001
            CHECK(liveAfterSha == cOwnerSha);
        } else {
            // Steps 4-6: forward-completed cleanly; live equals alice002 and owner001 saved on SD
            CHECK(liveAfterSha == cAliceSha);
            auto ownersAfter = ParseActiveSaveOwners(swap_detail::ReadTextFile(ActiveSaveOwnersFile(crashRoot)));
            CHECK(ownersAfter.size() == 1 && ownersAfter[0].ownerUid == "alice002");
        }
        swap_detail::RemoveDirRecursive(crashRoot);
    }

    swap_detail::RemoveDirRecursive(root);
    ++gPassed;
}

void TestWave2SnapshotRecoveryAndIdentity() {
    using namespace aura;
    const uint64_t tid = 0x000400000011C400ULL;
    const std::string tidHex = FormatTitleId16Hex(tid);

    // P2-08: Save tree filter parity (preserves empty dirs, zero-byte, main.bak, .part, Unicode; ignores AppleDouble/.Spotlight)
    {
        const std::string pRoot = "/tmp/aura_p208_parity";
        swap_detail::RemoveDirRecursive(pRoot);
        swap_detail::EnsureDirTree(pRoot + "/emptydir");
        swap_detail::EnsureDirTree(pRoot + "/sub");
        swap_detail::EnsureDirTree(pRoot + "/Caf\xC3\xA9");
        swap_detail::EnsureDirTree(pRoot + "/.Spotlight-V100");
        CHECK(aura_atomic_write_bytes((pRoot + "/zero.bin").c_str(), "", 0));
        const char bakBytes[] = {'B', 'A', 'K'};
        const char partBytes[] = {'P', 'A', 'R', 'T'};
        const char uniBytes[] = {'U', 'N', 'I'};
        CHECK(aura_atomic_write_bytes((pRoot + "/main.bak").c_str(), bakBytes, sizeof(bakBytes)));
        CHECK(aura_atomic_write_bytes((pRoot + "/sub/slot.part").c_str(), partBytes, sizeof(partBytes)));
        CHECK(aura_atomic_write_bytes((pRoot + "/Caf\xC3\xA9/data.sav").c_str(), uniBytes, sizeof(uniBytes)));
        CHECK(aura_atomic_write_bytes((pRoot + "/._main.bak").c_str(), "AD", 2));
        CHECK(aura_atomic_write_bytes((pRoot + "/.Spotlight-V100/idx").c_str(), "SP", 2));
        CHECK(aura_atomic_write_bytes((pRoot + "/.DS_Store").c_str(), "DS", 2));

        std::vector<SaveFileEntry> collected;
        std::string err;
        CHECK(CollectSdSaveTree(pRoot, "", collected, &err));
        CHECK(collected.size() == 5);
        const std::string digest = ComputeSaveFingerprint(collected);
        CHECK(digest.size() == 64);

        // Print-independent golden self-check via explicit vector order permutation
        std::vector<SaveFileEntry> permuted = {
            {"/sub/slot.part", {'P', 'A', 'R', 'T'}, false},
            {"/emptydir", {}, true},
            {"/main.bak", {'B', 'A', 'K'}, false},
            {"/Caf\xC3\xA9/data.sav", {'U', 'N', 'I'}, false},
            {"/zero.bin", {}, false},
        };
        CHECK(ComputeSaveFingerprint(permuted) == digest);
        std::printf("  [GOLDEN P2-08 SHA256] %s\n", digest.c_str());
        swap_detail::RemoveDirRecursive(pRoot);
    }

    // P0-01: Corrupt/unreadable/denied incoming snapshot aborts cleanly with ZERO live mutations
    {
        const std::string r1 = "/tmp/aura_p001_test";
        swap_detail::RemoveDirRecursive(r1);
        MockSaveSwapHost h1;
        h1.liveFiles = {{"/main.dat", {'A', 'A', 'A'}}};
        const std::string aSha = ComputeSaveFingerprint(h1.liveFiles);
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(r1), {{tidHex, "owner001", aSha}}));

        // Inject alice002 snapshot with nested subdir + unreadable file (chmod 0000) & denied dir (chmod 0000)
        const std::string aliceDir = Profile3dsTitleSaveDir(r1, "alice002", tidHex);
        swap_detail::EnsureDirTree(aliceDir + "/nested");
        CHECK(aura_atomic_write_bytes((aliceDir + "/first.bin").c_str(), "1234", 4));
        CHECK(aura_atomic_write_bytes((aliceDir + "/nested/secret.bin").c_str(), "5678", 4));
        ::chmod((aliceDir + "/nested/secret.bin").c_str(), 0000);
        auto resFileErr = Swap3dsSaveProfile(r1, h1, tid, 1, "owner001", "alice002");
        ::chmod((aliceDir + "/nested/secret.bin").c_str(), 0644);
        CHECK(resFileErr.outcome == SwapOutcome::CorruptIncomingSnapshot);
        CHECK(h1.commitCalls == 0);
        CHECK(h1.secureDeleteCalls == 0);
        CHECK(!aura_fs_file_exists(SwapJournalFile(r1).c_str()));

        // Deny directory access (chmod 0000)
        ::chmod((aliceDir + "/nested").c_str(), 0000);
        auto resDirErr = Swap3dsSaveProfile(r1, h1, tid, 1, "owner001", "alice002");
        ::chmod((aliceDir + "/nested").c_str(), 0755);
        CHECK(resDirErr.outcome == SwapOutcome::CorruptIncomingSnapshot);
        CHECK(h1.commitCalls == 0);
        CHECK(h1.secureDeleteCalls == 0);

        // Manifest count/digest mismatch (truncated nested file)
        std::string writeErr;
        std::vector<SaveFileEntry> validAlice = {{"/first.bin", {'1', '2', '3', '4'}}, {"/nested/secret.bin", {'5', '6', '7', '8'}}};
        CHECK(WriteSnapshotWithManifestAtomic(aliceDir, Profile3dsTitleMetaFile(r1, "alice002", tidHex),
                                              tidHex, validAlice, ComputeSaveFingerprint(validAlice), writeErr));
        // Corrupt file length inside snapshot without updating manifest
        CHECK(aura_atomic_write_bytes((aliceDir + "/first.bin").c_str(), "12", 2));
        auto resManMismatch = Swap3dsSaveProfile(r1, h1, tid, 1, "owner001", "alice002");
        CHECK(resManMismatch.outcome == SwapOutcome::CorruptIncomingSnapshot);
        CHECK(h1.commitCalls == 0);

        // Absent profile WITHOUT explicit opt-in refuses creating an empty archive (`P0-01`)!
        auto resFreshDenied = Swap3dsSaveProfile(r1, h1, tid, 1, "owner001", "bob003", "20261215_000000", 0, 12ULL * 1024ULL * 1024ULL, false);
        CHECK(resFreshDenied.outcome == SwapOutcome::FreshSaveNeedsConfirmation);
        CHECK(h1.commitCalls == 0);

        // Intentional brand-new absent profile WITH explicit opt-in succeeds cleanly!
        auto resFresh = Swap3dsSaveProfile(r1, h1, tid, 1, "owner001", "bob003", "20261215_000000", 0, 12ULL * 1024ULL * 1024ULL, true);
        CHECK(resFresh.outcome == SwapOutcome::Swapped);
        CHECK(h1.liveFiles.empty());
        CHECK(h1.commitCalls == 1);
        swap_detail::RemoveDirRecursive(r1);
    }

    // P0-02: Third live state C, equal A==B hashes across phases, and failed export/secure-delete/double reboot
    {
        const std::string r2 = "/tmp/aura_p002_test";
        swap_detail::RemoveDirRecursive(r2);
        MockSaveSwapHost h2;
        h2.liveFiles = {{"/main.dat", {'A', 'A'}}};
        const std::string shaA = ComputeSaveFingerprint(h2.liveFiles);
        const std::vector<SaveFileEntry> snapB = {{"/main.dat", {'B', 'B'}}};
        const std::string shaB = ComputeSaveFingerprint(snapB);
        const std::vector<SaveFileEntry> extC = {{"/main.dat", {'C', 'C', '!'}}};
        const std::string shaC = ComputeSaveFingerprint(extC);
        std::string wErr;
        CHECK(WriteSnapshotWithManifestAtomic(
            Profile3dsTitleSaveDir(r2, "alice002", tidHex),
            Profile3dsTitleMetaFile(r2, "alice002", tidHex), tidHex, snapB, shaB, wErr));
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(r2), {{tidHex, "owner001", shaA}}));

        // Interrupt at Step 3 (COMMITTING_B) then mutate live archive externally to third state C!
        auto rStep3 = Swap3dsSaveProfile(r2, h2, tid, 1, "owner001", "alice002", "20261215", 3);
        CHECK(rStep3.outcome == SwapOutcome::StepFailed);
        h2.liveFiles = extC;

        std::string note;
        // Double reboot: both runs MUST block without overwriting C or deleting owner001/journal!
        CHECK(RecoverInterruptedSwapEx(r2, h2, note, "20261215_c") == RecoverOutcome::BlockedNeedsIntervention);
        CHECK(RecoverInterruptedSwapEx(r2, h2, note, "20261215_c") == RecoverOutcome::BlockedNeedsIntervention);
        CHECK(ComputeSaveFingerprint(h2.liveFiles) == shaC);
        CHECK(aura_fs_file_exists(SwapJournalFile(r2).c_str()));
        CHECK(swap_detail::DirExists(r2 + ProfilePaths::QuarantineDir() + "/" + tidHex + "_rec20261215_c"));

        // Equal A == B hashes: COMMITTING_B rolls back; COMMITTED_B finalizes forward
        SwapJournalRecord eqJ;
        eqJ.schemaVersion = 2;
        eqJ.state = "RESTORING";
        eqJ.phase = "COMMITTING_B";
        eqJ.titleIdHex = tidHex;
        eqJ.titleId = tid;
        eqJ.mediaType = 1;
        eqJ.fromUid = "owner001";
        eqJ.toUid = "alice002";
        eqJ.outgoingSha256 = shaA;
        eqJ.incomingSha256 = shaA;
        eqJ.fileCount = 1;
        h2.liveFiles = {{"/main.dat", {'A', 'A'}}};
        CHECK(WriteSwapJournal(SwapJournalFile(r2), eqJ));
        CHECK(RecoverInterruptedSwapEx(r2, h2, note) == RecoverOutcome::RolledBack);

        eqJ.phase = "COMMITTED_B";
        CHECK(WriteSwapJournal(SwapJournalFile(r2), eqJ));
        CHECK(RecoverInterruptedSwapEx(r2, h2, note) == RecoverOutcome::FinalizedForward);
        swap_detail::RemoveDirRecursive(r2);
    }

    // P0-03: Same-process retry after Step 4 commit with stale caller owner (A selected & B selected)
    {
        const std::string r3 = "/tmp/aura_p003_test";
        swap_detail::RemoveDirRecursive(r3);
        MockSaveSwapHost h3;
        const std::vector<SaveFileEntry> snapA = {{"/main.dat", {'O', 'W', 'N'}}};
        const std::string shaA = ComputeSaveFingerprint(snapA);
        const std::vector<SaveFileEntry> snapB = {{"/main.dat", {'A', 'L', 'C'}}};
        const std::string shaB = ComputeSaveFingerprint(snapB);
        std::string wErr;
        CHECK(WriteSnapshotWithManifestAtomic(
            Profile3dsTitleSaveDir(r3, "alice002", tidHex),
            Profile3dsTitleMetaFile(r3, "alice002", tidHex), tidHex, snapB, shaB, wErr));
        h3.liveFiles = snapA;
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(r3), {{tidHex, "owner001", shaA}}));

        // Fail at Step 4 (B committed to live archive, owner json still says owner001!)
        auto rFail4 = Swap3dsSaveProfile(r3, h3, tid, 1, "owner001", "alice002", "20261215", 4);
        CHECK(rFail4.outcome == SwapOutcome::StepFailed);
        uint32_t commitsAfterCrash = h3.commitCalls;

        // Same-process retry selecting B with stale fromUid = "owner001": must finalize B -> NoOpSameProfile, NEVER snapshot B over A!
        auto rRetryB = Swap3dsSaveProfile(r3, h3, tid, 1, "owner001", "alice002");
        CHECK(rRetryB.outcome == SwapOutcome::NoOpSameProfile);
        CHECK(h3.commitCalls == commitsAfterCrash);

        std::vector<SaveFileEntry> preservedA;
        CHECK(CollectSdSaveTree(Profile3dsTitleSaveDir(r3, "owner001", tidHex), "", preservedA));
        CHECK(ComputeSaveFingerprint(preservedA) == shaA);

        // Repeat crash scenario and retry selecting bob003 with stale fromUid = "owner001": must reject stale owner!
        swap_detail::RemoveDirRecursive(r3);
        MockSaveSwapHost h3b;
        h3b.liveFiles = snapA;
        CHECK(WriteSnapshotWithManifestAtomic(
            Profile3dsTitleSaveDir(r3, "alice002", tidHex),
            Profile3dsTitleMetaFile(r3, "alice002", tidHex), tidHex, snapB, shaB, wErr));
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(r3), {{tidHex, "owner001", shaA}}));
        CHECK(Swap3dsSaveProfile(r3, h3b, tid, 1, "owner001", "alice002", "20261215", 4).outcome == SwapOutcome::StepFailed);
        auto rRetryBob = Swap3dsSaveProfile(r3, h3b, tid, 1, "owner001", "bob003");
        CHECK(rRetryBob.outcome == SwapOutcome::StaleOwnerNeedsRetry);
        preservedA.clear();
        CHECK(CollectSdSaveTree(Profile3dsTitleSaveDir(r3, "owner001", tidHex), "", preservedA));
        CHECK(ComputeSaveFingerprint(preservedA) == shaA);
        swap_detail::RemoveDirRecursive(r3);
    }

    // P0-04: Malformed/traversal/invalid-media/duplicate-UID journals leave sentinel files & journal untouched
    {
        const std::string r4 = "/tmp/aura_p004_test";
        swap_detail::RemoveDirRecursive(r4);
        swap_detail::EnsureDirTree(r4 + "/_aura/profiles");
        swap_detail::EnsureDirTree(r4 + "/_aura/p/evil");
        CHECK(aura_atomic_write_bytes((r4 + "/_aura/p/evil/sentinel.bin").c_str(), "KEEP", 4));

        MockSaveSwapHost h4;
        const char* badJournals[] = {
            "{\"schemaVersion\":2,\"state\":\"RESTORING\",\"phase\":\"COMMITTING_B\",\"titleIdHex\":\"../evil\",\"mediaType\":1,\"fromUid\":\"owner001\",\"toUid\":\"alice002\",\"outgoingSha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"incomingSha256\":\"1111111111111111111111111111111111111111111111111111111111111111\",\"fileCount\":1}",
            "{\"schemaVersion\":2,\"state\":\"RESTORING\",\"phase\":\"COMMITTING_B\",\"titleIdHex\":\"000400000011C400\",\"mediaType\":2,\"fromUid\":\"owner001\",\"toUid\":\"alice002\",\"outgoingSha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"incomingSha256\":\"1111111111111111111111111111111111111111111111111111111111111111\",\"fileCount\":1}",
            "{\"schemaVersion\":2,\"state\":\"RESTORING\",\"phase\":\"COMMITTING_B\",\"titleIdHex\":\"000400000011C400\",\"mediaType\":1,\"fromUid\":\"owner001\",\"toUid\":\"owner001\",\"outgoingSha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"incomingSha256\":\"1111111111111111111111111111111111111111111111111111111111111111\",\"fileCount\":1}",
            "{\"schemaVersion\":2,\"phase\":\"STAGED_A\",\"titleIdHex\":\"000400000011C400"
        };
        for (const char* rawJ : badJournals) {
            FILE* jf = std::fopen(SwapJournalFile(r4).c_str(), "wb");
            CHECK(jf != nullptr);
            std::fwrite(rawJ, 1, std::strlen(rawJ), jf);
            std::fclose(jf);
            std::string note;
            CHECK(RecoverInterruptedSwapEx(r4, h4, note) == RecoverOutcome::BlockedNeedsIntervention);
            CHECK(aura_fs_file_exists(SwapJournalFile(r4).c_str()));
            CHECK(aura_fs_file_exists((r4 + "/_aura/p/evil/sentinel.bin").c_str()));
            CHECK(h4.commitCalls == 0);
        }
        swap_detail::RemoveDirRecursive(r4);
    }

    ++gPassed;
}

void TestP103ValidatedGenerationReplacementAndRecovery() {
    const std::string base = "/tmp/aura_p103_test.json";
    const std::string part = base + ".part";
    const std::string bak = base + ".bak";
    const std::string src = "/tmp/aura_p103_src.bin";
    const std::string copyDst = "/tmp/aura_p103_copy.bin";
    const std::string copyPart = copyDst + ".part";
    const std::string copyBak = copyDst + ".bak";

    std::remove(base.c_str());
    std::remove(part.c_str());
    std::remove(bak.c_str());
    std::remove(src.c_str());
    std::remove(copyDst.c_str());
    std::remove(copyPart.c_str());
    std::remove(copyBak.c_str());

    // 1. Corrupt current JSON beside valid .bak -> MUST restore valid .bak (never clobber .bak!)
    {
        FILE* fb = std::fopen(bak.c_str(), "wb");
        CHECK(fb != nullptr);
        const char* validJson = "{\"themeId\":\"sakura\",\"ok\":true}\n";
        std::fwrite(validJson, 1, std::strlen(validJson), fb);
        std::fclose(fb);

        FILE* fd = std::fopen(base.c_str(), "wb");
        CHECK(fd != nullptr);
        const char* truncatedJson = "{\"themeId\":\"sak";
        std::fwrite(truncatedJson, 1, std::strlen(truncatedJson), fd);
        std::fclose(fd);

        FILE* fp = std::fopen(part.c_str(), "wb");
        CHECK(fp != nullptr);
        std::fwrite("{\"broken\":", 1, 10, fp);
        std::fclose(fp);

        CHECK(aura_recover_atomic_file_validated(base.c_str(), aura_validate_json_object_file, nullptr) ==
              AURA_RECOVER_RESTORED_BAK);
        CHECK(aura_validate_json_object_file(base.c_str(), nullptr));
        CHECK(!aura_fs_file_exists(bak.c_str()));
        CHECK(!aura_fs_file_exists(part.c_str()));
    }

    // 2. Missing dst & .bak beside complete validated .part -> promotes .part cleanly
    {
        std::remove(base.c_str());
        std::remove(bak.c_str());
        FILE* fp = std::fopen(part.c_str(), "wb");
        CHECK(fp != nullptr);
        const char* validJson2 = "{\"schemaVersion\":1,\"promoted\":true}\n";
        std::fwrite(validJson2, 1, std::strlen(validJson2), fp);
        std::fclose(fp);

        CHECK(aura_recover_atomic_file_validated(base.c_str(), aura_validate_json_object_file, nullptr) ==
              AURA_RECOVER_PROMOTED_PART);
        CHECK(aura_validate_json_object_file(base.c_str(), nullptr));
        CHECK(!aura_fs_file_exists(part.c_str()));
    }

    // 3. Corrupt dst + corrupt .bak + corrupt .part -> BLOCKED without deleting evidence
    {
        FILE* fd = std::fopen(base.c_str(), "wb");
        std::fwrite("not-json", 1, 8, fd);
        std::fclose(fd);
        FILE* fb = std::fopen(bak.c_str(), "wb");
        std::fwrite("{\"incomplete", 1, 12, fb);
        std::fclose(fb);
        FILE* fp = std::fopen(part.c_str(), "wb");
        std::fwrite("{", 1, 1, fp);
        std::fclose(fp);

        CHECK(aura_recover_atomic_file_validated(base.c_str(), aura_validate_json_object_file, nullptr) ==
              AURA_RECOVER_BLOCKED_CORRUPT);
        CHECK(aura_fs_file_exists(base.c_str()));
        CHECK(aura_fs_file_exists(bak.c_str()));
        CHECK(aura_fs_file_exists(part.c_str()));
    }

    // 4. Verified exact-byte write + FNV-1a/size atomic copy & replacement preserves valid .bak over corrupt dst
    {
        const char* validInit = "{\"v\":1}";
        CHECK(aura_atomic_write_bytes(base.c_str(), validInit, std::strlen(validInit)));
        CHECK(aura_validate_json_object_file(base.c_str(), nullptr));

        // Corrupt dst, valid .bak present -> atomic replace with invalid staging MUST refuse & keep valid .bak
        FILE* fb = std::fopen(bak.c_str(), "wb");
        std::fwrite(validInit, 1, std::strlen(validInit), fb);
        std::fclose(fb);
        FILE* fd = std::fopen(base.c_str(), "wb");
        std::fwrite("{truncated", 1, 10, fd);
        std::fclose(fd);
        FILE* fp = std::fopen(part.c_str(), "wb");
        std::fwrite("{bad_stage", 1, 10, fp);
        std::fclose(fp);
        CHECK(!aura_atomic_replace_file_validated(part.c_str(), base.c_str(), aura_validate_json_object_file, nullptr));
        CHECK(aura_validate_json_object_file(bak.c_str(), nullptr));

        // Atomic copy file with reopened FNV-1a verification
        FILE* fs = std::fopen(src.c_str(), "wb");
        CHECK(fs != nullptr);
        const char payload[] = "SAV_BINARY_PAYLOAD_1234567890";
        std::fwrite(payload, 1, sizeof(payload) - 1, fs);
        std::fclose(fs);
        CHECK(aura_atomic_copy_file(src.c_str(), copyDst.c_str()));
        AuraByteSpan expectSpan{payload, sizeof(payload) - 1};
        CHECK(aura_validate_exact_bytes(copyDst.c_str(), &expectSpan));
        CHECK(!aura_fs_file_exists(copyBak.c_str()));
        CHECK(!aura_fs_file_exists(copyPart.c_str()));
    }

    std::remove(base.c_str());
    std::remove(part.c_str());
    std::remove(bak.c_str());
    std::remove(src.c_str());
    std::remove(copyDst.c_str());
    std::remove(copyPart.c_str());
    std::remove(copyBak.c_str());
    ++gPassed;
}

void TestWave3OwnershipManifestConstraintsAndSessionSecurity() {
    using namespace aura;
    const uint64_t tid = 0x000400000011C400ULL;
    const std::string tidHex = FormatTitleId16Hex(tid);

    // 1. P1-09: JSON parser infinite-loop guard + strict duplicate/owner/activeUid checks
    {
        std::string_view weirdJson = "{\"a\":,}";
        size_t pos = 5;
        CHECK(!detail::SkipJsonValue(weirdJson, pos));  // Zero progress must fail instead of hanging/true!

        ProfilesManifest m;
        // Duplicate UID8
        CHECK(!ParseProfilesManifestJson(
            "{\"schemaVersion\":1,\"activeUid\":\"owner001\",\"profiles\":[{\"uid8\":\"owner001\",\"isOwner\":true},{\"uid8\":\"owner001\",\"isOwner\":false}]}",
            m));
        // Two owners rejected
        CHECK(!ParseProfilesManifestJson(
            "{\"schemaVersion\":1,\"activeUid\":\"owner001\",\"profiles\":[{\"uid8\":\"owner001\",\"isOwner\":true},{\"uid8\":\"alice002\",\"isOwner\":true}]}",
            m));
        // Zero owners rejected
        CHECK(!ParseProfilesManifestJson(
            "{\"schemaVersion\":1,\"activeUid\":\"alice002\",\"profiles\":[{\"uid8\":\"alice002\",\"isOwner\":false}]}",
            m));
        // Invalid activeUid rejected instead of defaulting silently
        CHECK(!ParseProfilesManifestJson(
            "{\"schemaVersion\":1,\"activeUid\":\"ghost999\",\"profiles\":[{\"uid8\":\"owner001\",\"isOwner\":true}]}",
            m));
        // Trailing garbage rejected
        CHECK(!ParseProfilesManifestJson(
            "{\"schemaVersion\":1,\"activeUid\":\"owner001\",\"profiles\":[{\"uid8\":\"owner001\",\"isOwner\":true}]}TRAILING",
            m));
    }

    // 2. P2-14: UTF-8 boundary-safe 24-byte truncation + quote/backslash JSON escaping round-trip
    {
        UserProfile p = DefaultOwnerProfile();
        // 3-byte UTF-8 CJK characters ("あ" = 3 bytes x 9 = 27 bytes -> must cut at 24 bytes without splitting UTF-8!)
        p.displayName = "あああああああああ";
        ClampUserProfile(p);
        CHECK(p.displayName.size() == 24);

        p.displayName = "Quote \"A\" \\ B";
        p.uid8 = "owner001";
        ProfilesManifest man;
        man.activeUid = "owner001";
        man.profiles = {p};
        std::string raw = SerializeProfilesManifestJson(man);
        ProfilesManifest roundTrip;
        CHECK(ParseProfilesManifestJson(raw, roundTrip));
        CHECK(roundTrip.profiles.size() == 1);
        CHECK(roundTrip.profiles[0].displayName == "Quote \"A\" \\ B");
    }

    // 3. P0-07: Assign 2 files over 4 existing files -> no merged tree, previous archive preserved, intentional empty OK
    {
        const std::string root = "/tmp/aura_p007_test";
        swap_detail::RemoveDirRecursive(root);

        const std::string targetDir = Profile3dsTitleSaveDir(root, "alice002", tidHex);
        const std::string targetMeta = Profile3dsTitleMetaFile(root, "alice002", tidHex);
        std::vector<SaveFileEntry> existingFour = {
            {"/f1.bin", {'1'}}, {"/f2.bin", {'2'}}, {"/sub/f3.bin", {'3'}}, {"/f4.bin", {'4'}}};
        std::string wErr;
        CHECK(WriteSnapshotWithManifestAtomic(targetDir, targetMeta, tidHex, existingFour,
                                              ComputeSaveFingerprint(existingFour), wErr));

        const std::string qDir = root + ProfilePaths::QuarantineDir() + "/" + tidHex + "_20261215_q";
        std::vector<SaveFileEntry> twoFiles = {{"/new1.bin", {'N', '1'}}, {"/new2.bin", {'N', '2'}}};
        CHECK(AtomicQuarantineSaveTree(qDir, twoFiles));

        MockSaveSwapHost host;
        host.liveFiles = twoFiles;
        std::string archivedPrev;
        std::string qErr;
        CHECK(ResolveQuarantinedSaveEx(root, &host, qDir, tid, "alice002", true, true, qErr, &archivedPrev));
        CHECK(!archivedPrev.empty() && swap_detail::DirExists(archivedPrev));

        // Verify previous 4 files survived in archivedPrev
        std::vector<SaveFileEntry> prevCheck;
        CHECK(CollectSdSaveTree(archivedPrev, "", prevCheck));
        CHECK(prevCheck.size() == 4);

        // Verify new alice002 snapshot has ONLY the 2 quarantined files (no merged f1..f4!)
        std::vector<SaveFileEntry> newCheck;
        CHECK(CollectSdSaveTree(targetDir, "", newCheck));
        CHECK(newCheck.size() == 2);

        // Intentional empty quarantine dir resolves cleanly when live archive is also empty
        const std::string qEmpty = root + ProfilePaths::QuarantineDir() + "/" + tidHex + "_20261215_empty";
        swap_detail::EnsureDirTree(qEmpty);
        host.liveFiles.clear();
        CHECK(ResolveQuarantinedSaveEx(root, &host, qEmpty, tid, "alice002", false, true, qErr));
        swap_detail::RemoveDirRecursive(root);
    }

    // 4. P1-01: Unarmed launch session (failed jump) NEVER trusts external edit; armed session trusts edit
    {
        const std::string root = "/tmp/aura_p101_test";
        swap_detail::RemoveDirRecursive(root);
        MockSaveSwapHost host;
        const std::vector<SaveFileEntry> initSave = {{"/main.dat", {'1'}}};
        const std::string initSha = ComputeSaveFingerprint(initSave);
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(root), {{tidHex, "alice002", initSha}}));

        // Prepare unarmed session (simulating launch failure before aptSetChainloader)
        CHECK(RecordAuraCtrLaunchSession(root, tid, "alice002", initSha, 1797336254ULL, false));
        host.liveFiles = {{"/main.dat", {'E', 'X', 'T'}}};
        CHECK(!ConsumeAndTrustPendingCtrLaunchSession(root, host));
        auto owners = ParseActiveSaveOwners(swap_detail::ReadTextFile(ActiveSaveOwnersFile(root)));
        CHECK(owners.size() == 1 && owners[0].sha256Hex == initSha);  // Must NOT auto-trust!

        // Prepare armed session with owner drift -> refused
        CHECK(RecordAuraCtrLaunchSession(root, tid, "owner001", initSha, 1797336255ULL, true));
        CHECK(!ConsumeAndTrustPendingCtrLaunchSession(root, host));  // Owner is still alice002, refused!

        // Valid armed session matching alice002 + previousSha256 -> trusted cleanly!
        CHECK(RecordAuraCtrLaunchSession(root, tid, "alice002", initSha, 1797336256ULL, false));
        CHECK(ArmAuraCtrLaunchSession(root, tid));
        CHECK(ConsumeAndTrustPendingCtrLaunchSession(root, host));
        owners = ParseActiveSaveOwners(swap_detail::ReadTextFile(ActiveSaveOwnersFile(root)));
        CHECK(owners.size() == 1 && owners[0].sha256Hex == ComputeSaveFingerprint(host.liveFiles));
        swap_detail::RemoveDirRecursive(root);
    }

    ++gPassed;
}

void TestWave4TrackBIdentityLoaderTxAndBounds() {
    using namespace aura;

    // 1. P0-10: Canonicalization + prefix stripping (NTR-AMCE == AMCE) + Mod19 vs Mod20 FNV32 disambiguation
    {
        char liteOut[128]{}, auraOut[128]{}, lensOut[128]{};
        CHECK(aura_resolve_save(false, "alice002", "AMCE", "/roms/nds/Mario Kart DS.nds", liteOut, sizeof(liteOut)));
        CHECK(aura_resolve_save(false, "alice002", "NTR-AMCE", "sdmc:/roms/nds/Mario Kart DS.nds", auraOut, sizeof(auraOut)));
        CHECK(aura_resolve_save(false, "alice002", "AMCE", "roms\\nds\\Mario Kart DS.nds", lensOut, sizeof(lensOut)));
        CHECK(std::string(liteOut) == std::string(auraOut));
        CHECK(std::string(liteOut) == std::string(lensOut));
        std::printf("  [GOLDEN P0-10 MKDS] %s\n", liteOut);

        // Historically colliding CRC-8 pairs Mod19 vs Mod20 both give crc8=fb, but distinct FNV32!
        CHECK(aura_crc8_path("/roms/nds/Mod19.nds") == aura_crc8_path("/roms/nds/Mod20.nds"));
        char mod19[128]{}, mod20[128]{};
        CHECK(aura_resolve_save(false, "alice002", "ADAE", "/roms/nds/Mod19.nds", mod19, sizeof(mod19)));
        CHECK(aura_resolve_save(false, "alice002", "ADAE", "/roms/nds/Mod20.nds", mod20, sizeof(mod20)));
        CHECK(std::string(mod19) != std::string(mod20));

        // Slot 0..3 isolation + reject excessive truncation
        char slot2[128]{}, tooSmall[12]{};
        CHECK(aura_resolve_ds_slot_save_path(false, "alice002", "NTR-AMCE", "roms/nds/MKDS.nds", 2, slot2, sizeof(slot2)));
        CHECK(std::string(slot2).ends_with(".sav2"));
        CHECK(!aura_resolve_ds_slot_save_path(true, "owner001", "AMCE", "/roms/nds/LongRomTitle.nds", 0, tooSmall, sizeof(tooSmall)));
    }

    // 2. P1-05 & P1-07: Complete binary image validation + DLDI bounds validation
    {
        uint8_t img9Zero[1024]{};
        uint8_t img9[1024]{};
        img9[0] = 0xFE; img9[1] = 0xFF; img9[2] = 0xFF; img9[3] = 0xEA;
        uint8_t img7[sizeof(pload_header7_t) + 256]{};
        auto* h7 = reinterpret_cast<pload_header7_t*>(img7);
        bool hasPle1 = false;
        char err[128]{};

        // Zero-filled ARM9 or truncated ARM9 or odd/unaligned entryPoint rejected
        h7->apiVersion = 4;
        h7->entryPoint = 0x06000490u;
        CHECK(!pload_validate_images(img9Zero, sizeof(img9Zero), img7, sizeof(img7), &hasPle1, err, sizeof(err)));
        h7->entryPoint = 0x06000491u;  // Odd!
        h7->enhanced.magic = PLOAD_ENHANCED_MAGIC;
        CHECK(!pload_validate_images(img9, 256, img7, sizeof(img7), &hasPle1, err, sizeof(err)));
        CHECK(!pload_validate_images(img9, sizeof(img9), img7, sizeof(img7), &hasPle1, err, sizeof(err)));
        h7->entryPoint = 0x06000492u;  // 2-byte unaligned ARM entryPoint!
        CHECK(!pload_validate_images(img9, sizeof(img9), img7, sizeof(img7), &hasPle1, err, sizeof(err)));
        h7->entryPoint = 0x06000480u;  // Overlaps PLE1 block!
        CHECK(!pload_validate_images(img9, sizeof(img9), img7, sizeof(img7), &hasPle1, err, sizeof(err)));
        h7->entryPoint = static_cast<uint32_t>(0x06000000u + sizeof(img7) - 2u);  // Truncated 2-byte instruction!
        CHECK(!pload_validate_images(img9, sizeof(img9), img7, sizeof(img7), &hasPle1, err, sizeof(err)));

        // EntryPoint past binary end rejected
        h7->entryPoint = static_cast<uint32_t>(0x06000000u + sizeof(img7) + 4u);
        CHECK(!pload_validate_images(img9, sizeof(img9), img7, sizeof(img7), &hasPle1, err, sizeof(err)));

        // Legacy v1 binary with small header size & no PLE1 passes with hasPle1 == false
        h7->apiVersion = 1;
        h7->entryPoint = 0x06000320u;
        CHECK(pload_validate_images(img9, sizeof(img9), img7, 0x380u, &hasPle1, err, sizeof(err)));
        CHECK(!hasPle1);

        // Full v4 + PLE1 binary passes with hasPle1 == true
        h7->apiVersion = 4;
        h7->entryPoint = 0x06000490u;
        h7->enhanced.magic = PLOAD_ENHANCED_MAGIC;
        CHECK(pload_validate_images(img9, sizeof(img9), img7, sizeof(img7), &hasPle1, err, sizeof(err)));
        CHECK(hasPle1);

        // DLDI 8K, 16K ok vs 32K exceeding 16K ARM7 IWRAM rejected
        uint8_t dldi[64]{};
        dldi[0] = 0xED; dldi[1] = 0xA5; dldi[2] = 0x8D; dldi[3] = 0xBF;
        dldi[0x0D] = 13;  // 8 KiB
        dldi[0x0F] = 14;  // allocated 16 KiB
        size_t copyBytes = 0;
        CHECK(pload_validate_dldi_bounds(dldi, 16384u, 16384u, &copyBytes) && copyBytes == 8192u);
        dldi[0x0D] = 14;  // 16 KiB
        CHECK(pload_validate_dldi_bounds(dldi, 16384u, 16384u, &copyBytes) && copyBytes == 16384u);
        dldi[0x0D] = 15;  // 32 KiB
        dldi[0x0F] = 15;
        CHECK(!pload_validate_dldi_bounds(dldi, 32768u, 16384u, &copyBytes));  // Exceeds ARM7 16K IWRAM!
    }

    // 3. P0-09: PicoSwapJournalV2 strict parse/reject
    {
        PicoSwapJournalV2 j;
        j.txId = "tx01";
        j.writer = "lumen";
        j.phase = "COMMITTING";
        j.targetPackId = "official";
        j.hadPrev9 = true;
        j.hadPrev7 = true;
        j.prevSha9 = std::string(64, 'a');
        j.prevSha7 = std::string(64, 'b');
        j.newSha9 = std::string(64, 'c');
        j.newSha7 = std::string(64, 'd');
        std::string raw = SerializePicoSwapJournalV2(j);
        PicoSwapJournalV2 parsed;
        CHECK(ParsePicoSwapJournalV2(raw, parsed));
        CHECK(parsed.writer == "lumen" && parsed.phase == "COMMITTING");
        CHECK(!ParsePicoSwapJournalV2("{\"schemaVersion\":1,\"state\":\"DONE\"}", parsed));
        CHECK(!ParsePicoSwapJournalV2(raw + "GARBAGE", parsed));
    }

    // 4. P1-04: nds-bootstrap.ini transaction (original present, absent, and external modification respected)
    {
        const std::string root = "/tmp/aura_p104_test";
        swap_detail::RemoveDirRecursive(root);
        swap_detail::EnsureDirTree(root);
        const std::string pend = root + "/pending.ini";
        const std::string glob = root + "/global.ini";
        const std::string bak = root + "/backup.bak";
        const std::string txp = root + "/tx.json";

        // Case A: Original present -> staged -> restored cleanly
        CHECK(aura_atomic_write_bytes(glob.c_str(), "ORIG_INI=1\n", 11));
        CHECK(aura_atomic_write_bytes(pend.c_str(), "AURA_INI=1\n", 11));
        std::string err;
        CHECK(StageNdsBootstrapIniTx(pend, glob, bak, txp, "tx1", err));
        CHECK(!aura_fs_file_exists(pend.c_str()));
        CHECK(RestoreNdsBootstrapIniTx(glob, bak, txp) == BootstrapRestoreStatus::RestoredOriginal);
        CHECK(swap_detail::ReadTextFile(glob) == "ORIG_INI=1\n");

        // Case B: Original absent -> staged -> removed cleanly
        std::remove(glob.c_str());
        CHECK(aura_atomic_write_bytes(pend.c_str(), "AURA_INI=2\n", 11));
        CHECK(StageNdsBootstrapIniTx(pend, glob, bak, txp, "tx2", err));
        CHECK(RestoreNdsBootstrapIniTx(glob, bak, txp) == BootstrapRestoreStatus::RemovedStagedOriginalAbsent);
        CHECK(!aura_fs_file_exists(glob.c_str()));

        // Case C: External edit after staging -> MUST NOT overwrite user's newer INI!
        CHECK(aura_atomic_write_bytes(glob.c_str(), "ORIG_INI=3\n", 11));
        CHECK(aura_atomic_write_bytes(pend.c_str(), "AURA_INI=3\n", 11));
        CHECK(StageNdsBootstrapIniTx(pend, glob, bak, txp, "tx3", err));
        CHECK(aura_atomic_write_bytes(glob.c_str(), "TWILIGHT_EDITED=1\n", 18));
        CHECK(RestoreNdsBootstrapIniTx(glob, bak, txp) == BootstrapRestoreStatus::SkippedExternalModification);
        CHECK(swap_detail::ReadTextFile(glob) == "TWILIGHT_EDITED=1\n");
        swap_detail::RemoveDirRecursive(root);
    }

    ++gPassed;
}

void TestWave5TrackCContractsAndGoldenVectors() {
    using namespace aura;

    // 1. P1-08: ComputeSaveFingerprint const-ref & Swap3dsSaveProfile budget guard before mutation
    {
        std::vector<SaveFileEntry> entries = {
            {"/sub/slot.part", {'P', 'A', 'R', 'T'}, false},
            {"/emptydir", {}, true},
            {"/main.bak", {'B', 'A', 'K'}, false},
            {"/Caf\xC3\xA9/data.sav", {'U', 'N', 'I'}, false},
            {"/zero.bin", {}, false},
        };
        const std::string fp = ComputeSaveFingerprint(entries);
        CHECK(fp == "c2f15029c423dfa11ff6d07e5b69dd0b53909c30bf7b24b9217824fae11c28dc");
        CHECK(ComputeSaveTreeBytes(entries) == 10u);

        const std::string bRoot = "/tmp/aura_p108_budget_test";
        swap_detail::RemoveDirRecursive(bRoot);
        MockSaveSwapHost bHost;
        const uint64_t tid = 0x000400000011C400ULL;
        bHost.liveFiles = {{"/big.bin", std::vector<uint8_t>(2048, 0x5A)}};
        auto rBudget = Swap3dsSaveProfile(bRoot, bHost, tid, 1, "owner001", "alice002", "20261215", 0, 1024u);
        CHECK(rBudget.outcome == SwapOutcome::StepFailed);
        CHECK(bHost.commitCalls == 0);
        CHECK(bHost.secureDeleteCalls == 0);
        CHECK(!aura_fs_file_exists(SwapJournalFile(bRoot).c_str()));
        swap_detail::RemoveDirRecursive(bRoot);
    }

    // 2. P2-01 + P2-02: Peek/Ack launch state, sessionId, idempotent playtime, >32 KiB preservation & shared favorites
    {
        AuraLaunchState st{};
        std::snprintf(st.uid8, sizeof(st.uid8), "alice002");
        std::snprintf(st.romPath, sizeof(st.romPath), "/roms/nds/Mario Kart DS.nds");
        std::snprintf(st.gameCode, sizeof(st.gameCode), "AMCE");
        std::snprintf(st.savePath, sizeof(st.savePath), "/_aura/p/alice002/nds/AMCE.sav");
        std::snprintf(st.loaderId, sizeof(st.loaderId), "rasalopa");
        std::snprintf(st.sessionId, sizeof(st.sessionId), "sess_1797_amce_01");
        st.launchedAtUtc = 1797337000ULL;

        const std::string lp = "/tmp/aura_p201_launch.json";
        std::remove(lp.c_str());
        CHECK(aura_save_launch_state_atomic(lp.c_str(), &st));

        AuraLaunchState peeked{};
        CHECK(aura_peek_launch_state(lp.c_str(), &peeked));
        CHECK(std::string(peeked.sessionId) == "sess_1797_amce_01");
        CHECK(aura_fs_file_exists(lp.c_str()));  // Peek does NOT unlink before durable credit!
        CHECK(aura_ack_launch_state(lp.c_str()));
        CHECK(!aura_fs_file_exists(lp.c_str()));

        // Shared favorites parses BOTH legacy bare array AND canonical object
        std::vector<std::string> favKeys;
        CHECK(ParseProfileFavoritesJson("[\"/roms/nds/A.nds\", \"000400000011C400\", \"/roms/nds/A.nds\"]", favKeys));
        CHECK(favKeys.size() == 2);
        std::string canonFav = SerializeProfileFavoritesJson("alice002", favKeys);
        std::vector<std::string> roundFav;
        CHECK(ParseProfileFavoritesJson(canonFav, roundFav));
        CHECK(roundFav == favKeys);
        CHECK(!ParseProfileFavoritesJson("{\"schemaVersion\":1}", roundFav));

        // Legacy playtime > 32 KiB preserves all entries without truncation + idempotent session replay
        std::string largeTxt;
        for (int i = 0; i < 4500; ++i) {
            largeTxt += "G" + std::to_string(1000 + i) + "=12\n";
        }
        CHECK(largeTxt.size() > 36 * 1024);
        ProfilePlaytimeDoc ptDoc;
        CHECK(ParseLegacyPlaytimeTxt(largeTxt, "alice002", ptDoc));
        CHECK(ptDoc.entries.size() == 4500);
        CHECK(CreditPlaytimeSessionIdempotent(ptDoc, "AMCE", 15, peeked.sessionId));
        CHECK(!CreditPlaytimeSessionIdempotent(ptDoc, "AMCE", 15, peeked.sessionId));  // Replay ignored!
        CHECK(LookupPlaytimeMinutes(ptDoc, "AMCE") == 15);
        CHECK(LookupPlaytimeMinutes(ptDoc, "G5499") == 12);

        ProfilePlaytimeDoc roundPt;
        CHECK(ParseProfilePlaytimeJson(SerializeProfilePlaytimeJson(ptDoc), roundPt));
        CHECK(roundPt.entries.size() == 4501);
        CHECK(!CreditPlaytimeSessionIdempotent(roundPt, "AMCE", 15, peeked.sessionId));
    }

    // 3. P2-11 + schema parity: check hotkey_validation_vectors.json & push_v2_header.schema.json
    {
        std::string hkJson = swap_detail::ReadTextFile("schemas/golden/hotkey_validation_vectors.json");
        if (hkJson.empty()) hkJson = swap_detail::ReadTextFile("aura-core/schemas/golden/hotkey_validation_vectors.json");
        CHECK(!hkJson.empty());

        struct HotkeyVec {
            uint16_t qr, igm, rts;
            bool expected;
        };
        const HotkeyVec kVecs[] = {
            {2944, 1792, 897, true},
            {4097, 0, 0, false},
            {1, 0, 0, false},
            {780, 0, 0, false},
            {2944, 0, 780, false},
            {897, 0, 0, false},
            {2944, 898, 0, false},
            {2944, 2944, 0, false},
            {2944, 1792, 1792, false},
            {2944, 0, 0, true},
        };
        for (const auto& v : kVecs) {
            CHECK(hkJson.find(std::to_string(v.qr)) != std::string::npos);
            char err[128]{};
            CHECK(aura_validate_hotkey_set(v.qr, v.igm, v.rts, err, sizeof(err)) == v.expected);
        }

        std::string pushSchema = swap_detail::ReadTextFile("schemas/push_v2_header.schema.json");
        if (pushSchema.empty()) pushSchema = swap_detail::ReadTextFile("aura-core/schemas/push_v2_header.schema.json");
        CHECK(pushSchema.find("\"maximum\": 6") != std::string::npos);
    }

    ++gPassed;
}

void TestRound2StorageSnapshotRecoveryAndContractHardening() {
    using namespace aura;
    const uint64_t tid = 0x000400000011C400ULL;
    const std::string tidHex = FormatTitleId16Hex(tid);

    // 1. P1-03: Preserve pre-existing valid .bak when dst is absent, incoming differs, & promotion rename fails;
    //    reject "{}" from overriding valid journal .bak before semantic parsing.
    {
        const std::string dst = "/tmp/aura_r2_p103.json";
        const std::string bak = dst + ".bak";
        const std::string part = dst + ".part";
        std::remove(dst.c_str());
        std::remove(bak.c_str());
        std::remove(part.c_str());

        const std::string oldPayload = "{\"schemaVersion\":2,\"state\":\"RESTORING\",\"phase\":\"STAGED_A\",\"titleIdHex\":\"000400000011C400\",\"mediaType\":1,\"fromUid\":\"owner001\",\"toUid\":\"alice002\",\"outgoingSha256\":\"" +
            std::string(64, 'a') + "\",\"incomingSha256\":\"" + std::string(64, 'b') + "\",\"fileCount\":1}\n";
        FILE* fb = std::fopen(bak.c_str(), "wb");
        CHECK(fb != nullptr);
        std::fwrite(oldPayload.data(), 1, oldPayload.size(), fb);
        std::fclose(fb);

        // Simulate failed promotion rename where dst is absent -> replace into a non-existent parent/invalid or read-only dir?
        // Test via aura_atomic_replace_file_ex with non-existent part first, AND read-only dst parent dir if possible,
        // plus "{}" primary alongside valid journal .bak!
        CHECK(aura_atomic_write_bytes(part.c_str(), "{\"other\":1}", 11));
        std::remove((part + ".bak").c_str());
        // Make a subdirectory named dst so rename(part, dst) fails with EISDIR!
        swap_detail::EnsureDirTree(dst);
        AuraByteSpan span{"{\"other\":1}", 11};
        CHECK(!aura_atomic_replace_file_ex(part.c_str(), dst.c_str(), aura_validate_exact_bytes, &span, NULL, NULL));
        CHECK(aura_fs_probe_file(bak.c_str()) == AURA_PROBE_REGULAR);
        swap_detail::RemoveDirRecursive(dst);
        std::remove(part.c_str());

        // Write "{}" primary over valid journal .bak -> semantic recovery MUST restore valid journal!
        FILE* fe = std::fopen(dst.c_str(), "wb");
        CHECK(fe != nullptr);
        std::fwrite("{}", 1, 2, fe);
        std::fclose(fe);
        CHECK(aura_recover_atomic_file_validated(dst.c_str(), ValidateSwapJournalFile, nullptr) ==
              AURA_RECOVER_RESTORED_BAK);
        SwapJournalRecord recJ;
        CHECK(ParseSwapJournal(swap_detail::ReadTextFile(dst), recJ));
        std::remove(dst.c_str());
        std::remove(bak.c_str());
    }

    // 2. P0-02 (second cut during Step 2 rollback) & R2-05 (>128 KiB owner map collapse protection)
    {
        const std::string root = "/tmp/aura_r2_p002_r205";
        swap_detail::RemoveDirRecursive(root);
        MockSaveSwapHost host;
        host.liveFiles = {{"/main.dat", {'A', 'N', 'E', 'W'}}};
        const std::string shaNewA = ComputeSaveFingerprint(host.liveFiles);
        const std::vector<SaveFileEntry> oldA = {{"/main.dat", {'A', 'O', 'L', 'D'}}};
        const std::string shaOldA = ComputeSaveFingerprint(oldA);
        const std::vector<SaveFileEntry> snapB = {{"/main.dat", {'B', 'S', 'N', 'P'}}};
        const std::string shaB = ComputeSaveFingerprint(snapB);

        std::string err;
        CHECK(WriteSnapshotWithManifestAtomic(
            Profile3dsTitleSaveDir(root, "alice002", tidHex),
            Profile3dsTitleMetaFile(root, "alice002", tidHex), tidHex, snapB, shaB, err));

        // Simulate crash mid-Step-2 after fromDir -> fromBak (holding A-old) while fromIncoming holds A-new!
        const std::string fromDir = Profile3dsTitleSaveDir(root, "owner001", tidHex);
        const std::string fromBak = fromDir + ".bak";
        const std::string fromIncoming = fromDir + ".incoming";
        CHECK(WriteSdSaveTree(fromBak, oldA));
        CHECK(WriteSnapshotManifest(fromBak + ".meta.json", BuildSnapshotManifest(tidHex, oldA, shaOldA)));
        CHECK(WriteSdSaveTree(fromIncoming, host.liveFiles));
        CHECK(WriteSnapshotManifest(fromIncoming + ".meta.json", BuildSnapshotManifest(tidHex, host.liveFiles, shaNewA)));
        SwapJournalRecord j;
        j.schemaVersion = 2; j.state = "RESTORING"; j.phase = "PREPARING";
        j.titleIdHex = tidHex; j.titleId = tid; j.mediaType = 1;
        j.fromUid = "owner001"; j.toUid = "alice002";
        j.outgoingSha256 = shaNewA; j.incomingSha256 = shaB; j.fileCount = 1;
        CHECK(WriteSwapJournal(SwapJournalFile(root), j));

        std::string note;
        CHECK(RecoverInterruptedSwapEx(root, host, note) == RecoverOutcome::RolledBack);
        std::vector<SaveFileEntry> restoredA;
        CHECK(CollectSdSaveTree(fromDir, "", restoredA));
        CHECK(ComputeSaveFingerprint(restoredA) == shaNewA);

        // R2-05: 950 owner records (> 128 KiB) must load & round-trip without collapsing to empty!
        std::vector<ActiveSaveOwnerRecord> bigOwners;
        for (int i = 0; i < 950; ++i) {
            bigOwners.push_back({FormatTitleId16Hex(0x0004000000100000ULL + static_cast<uint64_t>(i)), "owner001", shaNewA});
        }
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(root), bigOwners));
        std::vector<ActiveSaveOwnerRecord> loadedBig;
        CHECK(LoadActiveSaveOwnersStrict(ActiveSaveOwnersFile(root), loadedBig, err));
        CHECK(loadedBig.size() == 950);
        swap_detail::RemoveDirRecursive(root);
    }

    // 3. P0-04 (mediaType: 257 & unknown keys rejected) + P2-14 (\uXXXX UTF-8 + bounds) + P2-11 (0x030C reset) + P1-09 (>8 rejected)
    {
        SwapJournalRecord sj;
        CHECK(!ParseSwapJournal(
            "{\"schemaVersion\":2,\"state\":\"RESTORING\",\"phase\":\"COMMITTING_B\",\"titleIdHex\":\"000400000011C400\",\"mediaType\":257,\"fromUid\":\"owner001\",\"toUid\":\"alice002\",\"outgoingSha256\":\"" +
            std::string(64, 'a') + "\",\"incomingSha256\":\"" + std::string(64, 'b') + "\",\"fileCount\":1}", sj));

        std::string decoded;
        size_t pos = 0;
        CHECK(detail::ParseJsonString("\"Jos\\u00e9 \\uD83C\\uDF38\"", pos, decoded));
        CHECK(decoded == "Jos\xC3\xA9 \xF0\x9F\x8C\xB8");

        UserProfile hk = DefaultOwnerProfile();
        hk.exitComboKeys = 0x030C;  // Reserved L+R+Start+Select
        ClampUserProfile(hk);
        CHECK(hk.exitComboKeys == AURA_DEFAULT_QUICK_RETURN);

        // 9 profiles in manifest MUST be rejected as corrupt instead of truncating before owner checks!
        std::string nineJson = "{\"schemaVersion\":1,\"activeUid\":\"owner001\",\"showBootPicker\":true,\"profiles\":[";
        nineJson += SerializeProfileJson(DefaultOwnerProfile());
        for (int i = 1; i <= 8; ++i) {
            UserProfile p = DefaultOwnerProfile();
            p.isOwner = false;
            p.uid8 = "user000" + std::to_string(i);
            nineJson += "," + SerializeProfileJson(p);
        }
        nineJson += "]}";
        ProfilesManifest m9;
        CHECK(!ParseProfilesManifestJson(nineJson, m9));
    }

    // 4. P0-10 (all legacy CRC8 variants + FNV-32 binding collision detection) + R2-06 (quarantine retires matching journal)
    {
        char paths[4][AURA_MAX_SAVE_PATH]{};
        size_t cnt = 0;
        CHECK(aura_enumerate_legacy_crc8_saves("alice002", "NTR-AMCE", "/roms/nds/Mario Kart DS.nds", paths, 4, &cnt));
        CHECK(cnt >= 3);

        const std::string savMetaRoot = "/tmp/aura_r2_bind_test";
        swap_detail::RemoveDirRecursive(savMetaRoot);
        swap_detail::EnsureDirTree(savMetaRoot);
        const std::string fakeSav = savMetaRoot + "/test.sav";
        CHECK(aura_check_or_bind_ds_save_rom(fakeSav.c_str(), "/roms/nds/GameA.nds", true) == AURA_BIND_OK_NEW);
        CHECK(aura_check_or_bind_ds_save_rom(fakeSav.c_str(), "sdmc:/roms/nds/GameA.nds", false) == AURA_BIND_OK_MATCH);
        CHECK(aura_check_or_bind_ds_save_rom(fakeSav.c_str(), "/roms/nds/GameB.nds", false) == AURA_BIND_COLLISION);
        swap_detail::RemoveDirRecursive(savMetaRoot);

        // R2-06: External state C during active journal -> quarantine C -> assign C retires journal -> next recovery Clean!
        const std::string qRoot = "/tmp/aura_r2_06_test";
        swap_detail::RemoveDirRecursive(qRoot);
        MockSaveSwapHost qHost;
        const std::vector<SaveFileEntry> stA = {{"/main.dat", {'A'}}};
        const std::vector<SaveFileEntry> stB = {{"/main.dat", {'B'}}};
        const std::vector<SaveFileEntry> stC = {{"/main.dat", {'C', '!'}}};
        const std::string shaA = ComputeSaveFingerprint(stA);
        const std::string shaB = ComputeSaveFingerprint(stB);
        std::string qErr;
        CHECK(WriteSnapshotWithManifestAtomic(Profile3dsTitleSaveDir(qRoot, "alice002", tidHex),
            Profile3dsTitleMetaFile(qRoot, "alice002", tidHex), tidHex, stB, shaB, qErr));
        CHECK(SaveActiveSaveOwners(ActiveSaveOwnersFile(qRoot), {{tidHex, "owner001", shaA}}));
        qHost.liveFiles = stA;
        CHECK(Swap3dsSaveProfile(qRoot, qHost, tid, 1, "owner001", "alice002", "20261215", 3).outcome == SwapOutcome::StepFailed);
        qHost.liveFiles = stC;
        std::string note;
        CHECK(RecoverInterruptedSwapEx(qRoot, qHost, note, "c1") == RecoverOutcome::BlockedNeedsIntervention);
        const std::string qDir = qRoot + ProfilePaths::QuarantineDir() + "/" + tidHex + "_recc1";
        CHECK(ResolveQuarantinedSaveEx(qRoot, &qHost, qDir, tid, "owner001", true, true, qErr));
        CHECK(!aura_fs_file_exists(SwapJournalFile(qRoot).c_str()));
        CHECK(RecoverInterruptedSwapEx(qRoot, qHost, note, "c2") == RecoverOutcome::Clean);
        swap_detail::RemoveDirRecursive(qRoot);
    }

    ++gPassed;
}

}  // namespace

int main() {
    TestPortraitContract();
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
    TestPhase3CheckpointSwapEngineAndCrashRecovery();
    TestP103ValidatedGenerationReplacementAndRecovery();
    TestWave2SnapshotRecoveryAndIdentity();
    TestWave3OwnershipManifestConstraintsAndSessionSecurity();
    TestWave4TrackBIdentityLoaderTxAndBounds();
    TestWave5TrackCContractsAndGoldenVectors();
    TestRound2StorageSnapshotRecoveryAndContractHardening();

    std::printf("=== Aura Core C++20 Tests ===\nSummary: %d passed, %d failed\n", gPassed, gFailed);
    return (gFailed == 0) ? 0 : 1;
}
