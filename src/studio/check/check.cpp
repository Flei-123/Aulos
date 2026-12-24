// SPDX-License-Identifier: MPL-2.0
// Collects the measurements into one report with plain language findings.
#include "check.h"
#include "loudness.h"
#include "measure.h"
#include "reference.h"

#include "studio/json_out.h"

#include <algorithm>

namespace aul::studio {
namespace {

struct Report {
    std::string body;
    std::vector<std::string> problems;

    void add(const std::string &key, const std::string &value) { body += quote(key) + ":" + value + ","; }
    void problem(const std::string &text) { problems.push_back(text); }
};

std::string list(const std::vector<std::string> &items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); ++i) out += (i ? "," : "") + items[i];
    return out + "]";
}

std::string at(double seconds) { return number(std::round(seconds * 100) / 100); }

void levels(const Clip &clip, Report &r) {
    const Loudness l = measureLoudness(clip);
    r.add("seconds", at((double)clip.frames() / kRate));
    r.add("lufs", number(l.integrated));
    r.add("loudness_range_lu", number(l.range));
    r.add("sample_peak_db", number(l.samplePeakDb));
    r.add("true_peak_db", number(l.truePeakDb));
    std::vector<std::string> curve;
    for (double v : l.shortTerm) curve.push_back(number(std::round(v * 10) / 10));
    r.add("short_term_lufs", list(curve));
    if (l.integrated < -40) r.problem("very quiet: " + number(l.integrated) + " LUFS");
    if (l.truePeakDb > -0.1) r.problem("true peak " + number(l.truePeakDb) + " dB will clip on playback");
    const size_t clipped = countClipped(clip);
    r.add("clipped_samples", number((double)clipped));
    if (clipped) r.problem(number((double)clipped) + " clipped samples");
}

void tone(const Clip &clip, const std::string &profile, Report &r) {
    const Spectrum s = measureSpectrum(clip);
    std::string bands = "{";
    for (int b = 0; b < kBandCount; ++b)
        bands += (b ? "," : "") + quote(kBandNames[b]) + ":" + number(std::round(s.bandDb[b] * 10) / 10);
    r.add("band_share_db", bands + "}");
    if (const Profile *p = findProfile(profile)) {
        std::string compared = "{\"name\":" + quote(p->name) + ",\"measured_from\":" + quote(p->source) +
                               ",\"difference_to_median_db\":{";
        for (int b = 0; b < kBandCount; ++b) {
            const double value = s.bandDb[b];
            compared += (b ? "," : "") + quote(kBandNames[b]) + ":" +
                        number(std::round((value - p->medianDb[b]) * 10) / 10);
            const bool over = value > p->highDb[b], under = value < p->lowDb[b];
            if (over || under)
                r.problem(std::string(kBandNames[b]) + " is " +
                          number(std::round(std::fabs(value - (over ? p->highDb[b] : p->lowDb[b])) * 10) / 10) +
                          " dB " + (over ? "above" : "below") + " the range of the " + p->name + " references");
        }
        r.add("reference", compared + "}}");
    }
    const Stereo st = measureStereo(clip);
    r.add("balance_left_minus_right_db", number(std::round(st.balanceDb * 10) / 10));
    r.add("stereo_correlation", number(std::round(st.correlation * 100) / 100));
    r.add("stereo_width", number(std::round(st.width * 100) / 100));
    if (std::fabs(st.balanceDb) > 3) r.problem("stereo image leans " + std::string(st.balanceDb > 0 ? "left" : "right"));
    if (st.correlation < 0) r.problem("channels are out of phase: parts vanish in mono");
}

void defects(const Clip &clip, Report &r) {
    std::vector<std::string> clicks, gaps;
    const std::vector<double> found = findClicks(clip);
    for (size_t i = 0; i < found.size() && i < 20; ++i) clicks.push_back(at(found[i]));
    for (const auto &g : findGaps(clip)) gaps.push_back("[" + at(g.first) + "," + at(g.second) + "]");
    r.add("click_times", list(clicks));
    r.add("silent_gaps", list(gaps));
    if (!found.empty()) r.problem(number((double)found.size()) + " possible clicks, first at " + at(found[0]) + " s");
    if (!gaps.empty()) r.problem(number((double)gaps.size()) + " silent gaps of half a second or more");
}

bool againstScore(const CheckRequest &request, const Clip &clip, Report &r, std::string &error) {
    Score score;
    if (!parseScore(request.score, score, error)) return false;
    const double tempo = estimateTempo(clip, score.bpm);
    r.add("tempo_bpm_heard", number(tempo));
    r.add("tempo_bpm_written", number(score.bpm));
    r.add("bars", number(score.totalBeats / score.beatsPerBar));
    const double agreement = scoreAgreement(clip, score);
    r.add("pitched_energy_on_written_notes_percent", number(std::round(agreement)));
    if (agreement < 60) r.problem("only " + number(std::round(agreement)) + " % of the pitched energy is on written notes");
    const double length = score.totalSeconds(), real = (double)clip.frames() / kRate;
    if (real < length - 0.5) r.problem("the file is shorter than the score (" + at(real) + " of " + at(length) + " s)");

    if (request.stemsDir.empty()) return true;
    std::vector<WrongNote> wrong;
    int checked = 0;
    for (const Track &t : score.tracks) {
        Clip stem;
        if (readClip(request.stemsDir + "/" + t.name + ".wav", stem)) findWrongNotes(stem, score, t, wrong, checked);
    }
    std::vector<std::string> entries;
    for (size_t i = 0; i < wrong.size() && i < 20; ++i)
        entries.push_back("{\"track\":" + quote(wrong[i].track) + ",\"seconds\":" + at(wrong[i].seconds) +
                          ",\"midi\":" + number(wrong[i].midi) + ",\"cents_off\":" + number(std::round(wrong[i].cents)) + "}");
    r.add("notes_checked", number(checked));
    r.add("wrong_notes", list(entries));
    if (!wrong.empty()) r.problem(number((double)wrong.size()) + " of " + number(checked) + " checked notes are off pitch");
    return true;
}

} // namespace

bool checkSound(const CheckRequest &request, std::string &report, std::string &error) {
    Clip clip;
    if (!readClip(request.file, clip) || clip.frames() == 0) {
        error = "cannot decode " + request.file;
        return false;
    }
    Report r;
    r.add("file", quote(request.file));
    levels(clip, r);
    tone(clip, request.profile, r);
    defects(clip, r);
    if (!request.score.empty() && !againstScore(request, clip, r, error)) return false;
    if (!request.picture.empty()) {
        if (!writeSoundPicture(request.picture, clip)) {
            error = "cannot write " + request.picture;
            return false;
        }
        r.add("picture", quote(request.picture));
    }
    std::vector<std::string> problems;
    for (const std::string &p : r.problems) problems.push_back(quote(p));
    report = "{" + r.body + "\"problems\":" + list(problems) + "}";
    return true;
}

} // namespace aul::studio
