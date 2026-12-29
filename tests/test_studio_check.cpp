// SPDX-License-Identifier: MPL-2.0
// sound.check against signals whose properties are known in advance.
#include "studio_fixture.h"

#include "studio/check/loudness.h"
#include "studio/check/measure.h"

#include <algorithm>

using harness::check;
using harness::near;
using namespace aul::studio;

static Clip clipOf(std::vector<float> data) {
    Clip clip;
    clip.data = std::move(data);
    return clip;
}

static void testMeasurements() {
    /* BS.1770: a stereo 997 Hz sine at -20 dBFS reads -20 LUFS */
    const Clip sine = clipOf(fixture::tone(997, 5.0, 0.1f));
    near("loudness of a -20 dBFS sine, LUFS", measureLoudness(sine).integrated, -20, 0.15);
    near("true peak of the same sine, dB", measureLoudness(sine).truePeakDb, -20, 0.15);
    near("a 997 Hz sine is centred, balance dB", measureStereo(sine).balanceDb, 0, 0.01);
    check("clean sine has no clicks", findClicks(sine).empty());
    check("clean sine has no gaps", findGaps(sine).empty());

    Clip spiked = sine;
    spiked.data[100000 * 2] = 0.9f;
    const std::vector<double> clicks = findClicks(spiked);
    near("an injected spike is found at its time", clicks.size() == 1 ? clicks[0] : -1, 100000.0 / kRate, 0.002);

    Clip holed = sine;
    std::fill(holed.data.begin() + 2 * kRate * 2, holed.data.begin() + 3 * kRate * 2, 0.0f);
    const auto gaps = findGaps(holed);
    near("a second of silence is one gap", gaps.size() == 1 ? gaps[0].second - gaps[0].first : -1, 1.0, 0.11);

    Clip beats;
    beats.resize(kRate * 10);
    uint32_t noise = 1;
    for (size_t start = 0; start < beats.frames(); start += kRate / 2)
        for (size_t i = 0; i < 2400 && start + i < beats.frames(); ++i)
            beats.data[(start + i) * 2] = beats.data[(start + i) * 2 + 1] =
                aul::randomBipolar(noise) * 0.6f * (1.0f - (float)i / 2400.0f);
    near("noise bursts twice a second are 120 bpm", estimateTempo(beats, 0), 120, 1.0);

    Clip lopsided = sine;
    for (size_t i = 0; i < lopsided.frames(); ++i) lopsided.data[i * 2 + 1] *= 0.5f;
    near("half level on the right reads +6 dB to the left", measureStereo(lopsided).balanceDb, 6, 0.1);
}

/* quiet tone with a bang in it, as a film's mix comes */
static std::vector<float> roughMix() {
    std::vector<float> mix = fixture::tone(997, 6.0, 0.05f);
    for (size_t i = 3 * kRate * 2; i < (3 * kRate + kRate / 10) * 2; ++i) mix[i] *= 18.0f;
    return mix;
}

static void testMaster() {
    std::vector<float> mix = roughMix();
    const uint32_t frames = (uint32_t)(mix.size() / 2);
    near("a mix is brought to its loudness, LUFS", aul_studio_master(mix.data(), frames, -16, -1, 60), -16, 0.4);
    const Loudness now = measureLoudness(clipOf(mix));
    near("and measures as it says, LUFS", now.integrated, -16, 0.4);
    check("no peak leaves the ceiling", now.truePeakDb <= -1.0);

    std::vector<float> quiet = fixture::tone(997, 3.0, 0.001f);
    near("a whisper gets no louder than allowed, LUFS",
         aul_studio_master(quiet.data(), (uint32_t)(quiet.size() / 2), -16, -1, 12), -48, 0.3);
    std::vector<float> silence(kRate * 2, 0.0f);
    aul_studio_master(silence.data(), kRate, -16, -1, 60);
    check("silence stays silent", std::all_of(silence.begin(), silence.end(), [](float s) { return s == 0; }));
}

static void testAgainstScore(const std::string &dir) {
    const std::string head = "tempo 100\ninst lead = synth:organ\nsection a 2\n lead: ";
    writeText(dir + "/right.score", head + "a4:2 c5:2 | e5:2 d5:2\n");
    writeText(dir + "/wrong.score", head + "a4:2 c5:2 | f#5:2 d5:2\n");
    fixture::run("music.build", "{\"score\":\"" + dir + "/right.score\",\"library\":\"\",\"out\":\"" + dir +
                                    "/mix.wav\",\"stems\":\"" + dir + "/stems\"}");
    const std::string common = "{\"file\":\"" + dir + "/mix.wav\",\"stems\":\"" + dir + "/stems\",\"score\":\"" + dir;
    const auljson::Value good = fixture::run("sound.check", common + "/right.score\",\"picture\":\"" + dir + "/p.png\"}");
    const auljson::Value bad = fixture::run("sound.check", common + "/wrong.score\"}");
    auto wrongNotes = [](const auljson::Value &reply) {
        const auljson::Value *data = reply.find("data"), *list = data ? data->find("wrong_notes") : nullptr;
        return list ? (double)list->array.size() : -1.0;
    };
    near("the written notes raise no complaint", wrongNotes(good), 0, 0);
    near("a note that differs from the score is reported", wrongNotes(bad), 1, 0);
    near("every note was checked", fixture::number(good, "notes_checked"), 4, 0);
    /* slow attacks and long releases of a legato line are not wrong notes */
    writeText(dir + "/pad.score", "tempo 60\ninst lead = synth:warm_pad\nsection a 4\n lead: a3:2 e4 | c4 g4 | f3 b3 | d4 a3\n");
    fixture::run("music.build", "{\"score\":\"" + dir + "/pad.score\",\"library\":\"\",\"out\":\"" + dir +
                                    "/pad.wav\",\"stems\":\"" + dir + "/padstems\"}");
    const auljson::Value pad = fixture::run("sound.check", "{\"file\":\"" + dir + "/pad.wav\",\"stems\":\"" + dir +
                                                               "/padstems\",\"score\":\"" + dir + "/pad.score\"}");
    near("a legato pad raises no complaint", wrongNotes(pad), 0, 0);
    std::string png;
    check("sound picture is a png", readText(dir + "/p.png", png) && png.rfind("\x89PNG", 0) == 0 && png.size() > 1000);
    check("unreadable file is an error, not a crash",
          !fixture::run("sound.check", "{\"file\":\"" + dir + "/missing.wav\"}").memberBool("ok", true));
}

int main() {
    fixture::Scratch scratch;
    testMeasurements();
    testMaster();
    testAgainstScore(scratch.dir);
    return harness::report();
}
