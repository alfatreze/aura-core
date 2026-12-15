#include "aura/color.hpp"
#include "aura/gift_unwrap.hpp"
#include "aura/metadata.hpp"
#include "aura/physics.hpp"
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
    st.Clamp();
    CHECK(st.darkModeOverride == 0);
    CHECK(st.depth3dPercent == 100);
    ++gPassed;
}

}  // namespace

int main() {
    TestColorContrastAndGlassPrism();
    TestCanonicalThemesAndJsonRoundTrip();
    TestInertialScrollerAndParallax();
    TestGiftUnwrap4BeatSequence();
    TestMetadataPathsAndHelpers();

    std::printf("=== Aura Core C++20 Tests ===\nSummary: %d passed, %d failed\n", gPassed, gFailed);
    return (gFailed == 0) ? 0 : 1;
}
