// SPDX-License-Identifier: MPL-2.0
// Parameterised starting recipes. $a is replaced by a computed number.
#include "sound.h"

#include "studio/json_out.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace aul::studio {
namespace {

using Vars = std::map<std::string, double>;

std::string fill(std::string text, const Vars &vars) {
    /* longest names first, so $freq2 is not eaten by $freq */
    std::vector<std::pair<std::string, double>> ordered(vars.begin(), vars.end());
    std::sort(ordered.begin(), ordered.end(),
              [](const auto &a, const auto &b) { return a.first.size() > b.first.size(); });
    for (const auto &v : ordered) {
        const std::string key = "$" + v.first;
        for (size_t at; (at = text.find(key)) != std::string::npos;) text.replace(at, key.size(), number(v.second));
    }
    return text;
}

std::string impact(const TemplateParams &p) {
    const double s = p.size, bright = p.tone;
    return fill(R"({"duration":$len,"layers":[
 {"source":"sine","freq":[[0,$hit],[0.06,$low],[1.5,$deep]],"attack":0.001,"decay":$tail,"sustain":0,"drive":8,"gain":-2},
 {"source":"resonator","freq":$body,"modes":[[1,$ring,1],[1.59,$ring2,0.7],[2.14,$ring3,0.5],[3.21,$ring3,0.3]],"excite":0.008,"gain":-6,"length":0.05},
 {"source":"white","filter":"lowpass","cutoff":$snap,"attack":0.0005,"decay":0.09,"sustain":0,"length":0.12,"gain":-6},
 {"source":"brown","filter":"lowpass","cutoff":[[0,$rumble],[1,120]],"attack":0.005,"decay":$tail,"sustain":0,"gain":-5,"width":1}],
 "fx":[{"type":"saturation","drive":6,"output":-2},{"type":"reverb","decay":$room,"mix":0.22,"predelay":8}]})",
                {{"len", p.length > 0 ? p.length : 1.6 * s}, {"hit", 190 / s}, {"low", 62 / s}, {"deep", 30 / s},
                 {"tail", 0.7 * s}, {"body", 130 / s}, {"ring", 0.5 * s}, {"ring2", 0.35 * s}, {"ring3", 0.2 * s},
                 {"snap", 2500 + 9000 * bright}, {"rumble", 500 + 900 * bright}, {"room", 0.8 + s}});
}

std::string whoosh(const TemplateParams &p) {
    const double len = p.length > 0 ? p.length : 0.7 * p.size;
    return fill(R"({"duration":$len,"layers":[
 {"source":"pink","filter":"bandpass","q":1.1,"cutoff":{"rel":[[0,$lo],[0.55,$hi],[1,$lo]]},
  "amp":{"rel":[[0,0],[0.55,1],[1,0]]},"pan":{"rel":[[0,-0.8],[1,0.8]]},"gain":8},
 {"source":"white","filter":"highpass","cutoff":$air,"amp":{"rel":[[0,0],[0.55,0.5],[0.8,0]]},
  "pan":{"rel":[[0,-0.6],[1,0.9]]},"gain":-14},
 {"source":"sine","freq":{"rel":[[0,$sub],[0.55,$sub2],[1,$sub]]},"amp":{"rel":[[0,0],[0.55,0.5],[1,0]]},"gain":-10}],
 "fx":[{"type":"reverb","decay":0.9,"mix":0.15}]})",
                {{"len", len}, {"lo", 250 / p.size}, {"hi", (1200 + 3800 * p.tone) / std::sqrt(p.size)},
                 {"air", 3000 + 5000 * p.tone}, {"sub", 50 / p.size}, {"sub2", 110 / p.size}});
}

std::string riser(const TemplateParams &p) {
    const double len = p.length > 0 ? p.length : 4.0;
    return fill(R"({"duration":$len,"layers":[
 {"source":"white","filter":"bandpass","q":2,"cutoff":{"rel":[[0,200],[1,$top]]},"amp":{"rel":[[0,0.01],[0.6,0.2],[1,1]]},"release":0.01},
 {"source":"saw","voices":7,"detune":30,"width":1,"freq":{"rel":[[0,$base],[1,$end]]},"filter":"lowpass",
  "cutoff":{"rel":[[0,300],[1,$top]]},"amp":{"rel":[[0,0.02],[1,0.8]]},"release":0.01,"gain":-8},
 {"source":"sine","freq":{"rel":[[0,$base],[1,$end2]]},"amp":{"rel":[[0,0],[1,0.7]]},"release":0.01,"gain":-6,
  "gate_rate":8,"gate_duty":0.6}],
 "fx":[{"type":"reverb","decay":1.6,"mix":0.18}],"tail":0.05})",
                {{"len", len}, {"top", 4000 + 9000 * p.tone}, {"base", 110 / p.size}, {"end", 440 / p.size},
                 {"end2", 880 / p.size}});
}

/* a loopable four cylinder at `rpm`; the bank curves bend it with the rpm and
 * load parameters at run time. Three rules keep it easy on the ear for hours:
 * the pitch moves by less than the rpm does, as a gearbox full of octaves turns
 * into a siren; the tone comes from an exhaust that rings low and not from
 * overdriven edges, which end up between 2 and 5 kHz where hearing is most
 * sensitive; and a throttle opens a lowpass, so that only full load sounds bright */
std::string engine(const TemplateParams &p) {
    const double rpm = std::max(600.0f, p.rpm), firing = rpm / 30.0;
    /* every partial fits a whole number of times into the loop, so it has no seam */
    const double cycles = std::max(4.0, std::round(firing) * 2.0), len = cycles / firing, slow = 1 / len;
    return fill(R"({"duration":$len,"loop":true,"layers":[
 {"source":"saw","freq":$f,"filter":"lowpass","cutoff":$cut,"q":0.7,"attack":0,"release":0.001,"gain":-7},
 {"source":"triangle","freq":$uneven,"filter":"lowpass","cutoff":$cut,"attack":0,"release":0.001,"gain":-9},
 {"source":"sine","freq":$f,"attack":0,"release":0.001,"gain":-4},
 {"source":"sine","freq":$half,"attack":0,"release":0.001,"gain":-9},
 {"source":"triangle","freq":$three,"filter":"lowpass","cutoff":$cut,"attack":0,"release":0.001,"gain":-15},
 {"source":"brown","filter":"bandpass","cutoff":$intake,"q":0.6,"gate_rate":$f,"gate_duty":0.6,"attack":0,"release":0.001,"gain":-8,"width":0.6}],
 "fx":[{"type":"eq","bands":[{"type":"peak","freq":$body,"gain":5,"q":0.9},{"type":"highpass","freq":35},{"type":"lowpass","freq":$dull}]},
       {"type":"saturation","drive":2,"output":-1}],
 "event":{"parameters":[
   {"name":"rpm","target":"pitch","default":$rpm,"curve":[[$rpm_low,0.5],[$rpm,1.0],[$rpm_high,2.1]]},
   {"name":"load","target":"volume","default":1,"curve":[[0,0.4],[1,0.75]]},
   {"name":"load","target":"lowpass","default":1,"curve":[[0,$closed],[1,$open]]}]}})",
                {{"len", len}, {"f", firing}, {"half", firing / 2}, {"three", firing * 1.5}, {"uneven", firing + 3 * slow},
                 {"cut", 450 + 700 * p.tone}, {"intake", 350 + 300 * p.tone}, {"body", 170 / p.size},
                 {"dull", 1600 + 1800 * p.tone}, {"rpm", rpm}, {"rpm_low", rpm * 0.4}, {"rpm_high", rpm * 3.0},
                 {"closed", 700 + 700 * p.tone}, {"open", 1800 + 2000 * p.tone}});
}

std::string laser(const TemplateParams &p) {
    const double len = p.length > 0 ? p.length : 0.35 * p.size;
    return fill(R"({"duration":$len,"layers":[
 {"source":"square","freq":{"rel":[[0,$top],[0.3,$mid],[1,$end]]},"filter":"lowpass","cutoff":$cut,"q":2.5,
  "attack":0.001,"decay":$len,"sustain":0.15,"release":0.04,"gain":-10},
 {"source":"fm","freq":{"rel":[[0,$top2],[1,$end]]},"fm_ratio":1.41,"fm_index":{"rel":[[0,6],[1,0.5]]},
  "attack":0.001,"decay":$len,"sustain":0,"release":0.04,"gain":-6},
 {"source":"white","filter":"highpass","cutoff":5000,"attack":0.0005,"decay":0.03,"sustain":0,"length":0.05,"gain":-12}],
 "fx":[{"type":"delay","time":70,"feedback":0.3,"mix":0.22,"pingpong":1}],"tail":0.35})",
                {{"len", len}, {"top", 2600 / p.size}, {"top2", 3400 / p.size}, {"mid", 900 / p.size},
                 {"end", 140 / p.size}, {"cut", 3000 + 9000 * p.tone}});
}

std::string door(const TemplateParams &p) {
    return fill(R"({"duration":1.4,"layers":[
 {"source":"saw","freq":[[0,$creak],[0.25,$creak2],[0.55,$creak]],"filter":"bandpass","cutoff":[[0,700],[0.55,1300]],"q":7,
  "amp":[[0,0],[0.1,0.5],[0.45,0.35],[0.6,0]],"gate_rate":38,"gate_duty":0.5,"length":0.65,"gain":-4},
 {"source":"resonator","at":0.75,"freq":$wood,"modes":[[1,0.22,1],[1.72,0.14,0.8],[2.9,0.08,0.6],[4.6,0.05,0.4]],"excite":0.01,"length":0.04,"gain":0},
 {"source":"sine","at":0.75,"freq":[[0,120],[0.08,55]],"attack":0.001,"decay":0.18,"sustain":0,"length":0.22,"gain":-4},
 {"source":"resonator","at":0.86,"freq":1900,"modes":[[1,0.05,1],[1.53,0.04,0.7]],"excite":0.002,"length":0.01,"gain":-12}],
 "fx":[{"type":"reverb","decay":$room,"mix":0.2,"predelay":6}]})",
                {{"creak", 95 / p.size}, {"creak2", 150 / p.size}, {"wood", 150 / p.size}, {"room", 0.5 + 0.4 * p.size}});
}

std::string thunder(const TemplateParams &p) {
    const double len = p.length > 0 ? p.length : 6.0 * p.size;
    return fill(R"({"duration":$len,"layers":[
 {"source":"white","filter":"lowpass","cutoff":[[0,$crack],[0.25,1500]],"attack":0.002,"decay":0.35,"sustain":0,"length":0.5,"gain":-4,"width":1},
 {"source":"brown","at":0.08,"filter":"lowpass","cutoff":[[0,900],[$len,90]],
  "amp":{"rel":[[0,0.5],[0.06,1],[0.14,0.35],[0.22,0.85],[0.34,0.3],[0.46,0.65],[0.65,0.2],[1,0]]},"gain":4,"drive":6},
 {"source":"brown","at":0.3,"voices":2,"width":1,"filter":"bandpass","cutoff":220,"q":0.8,
  "amp":{"rel":[[0,0],[0.1,0.8],[0.3,0.3],[0.5,0.7],[1,0]]},"gain":0},
 {"source":"sine","freq":[[0,48],[$len,26]],"amp":{"rel":[[0,0],[0.05,0.8],[0.5,0.3],[1,0]]},"gain":-8}],
 "fx":[{"type":"reverb","decay":3.5,"mix":0.3,"size":1.8,"predelay":30}]})",
                {{"len", len}, {"crack", 5000 + 10000 * p.tone}});
}

std::string footstep(const TemplateParams &p) {
    struct Surface { double body, ring, grain, cut, grains; };
    static const std::map<std::string, Surface> kSurfaces = {
        {"stone", {420, 0.03, -10, 5200, 0.05}},  {"wood", {190, 0.12, -16, 2600, 0.04}},
        {"gravel", {700, 0.015, -2, 6500, 0.16}}, {"grass", {240, 0.02, -8, 1800, 0.14}},
        {"metal", {620, 0.45, -16, 4200, 0.04}},
    };
    auto it = kSurfaces.find(p.surface);
    if (it == kSurfaces.end()) return "";
    const Surface &s = it->second;
    return fill(R"({"duration":0.35,"layers":[
 {"source":"sine","freq":[[0,$thud],[0.05,55]],"attack":0.002,"decay":0.09,"sustain":0,"length":0.11,"gain":-6},
 {"source":"resonator","freq":$body,"modes":[[1,$ring,1],[1.83,$ring,0.6],[2.71,$ring,0.4]],"excite":0.006,"length":0.02,"gain":-6},
 {"source":"white","at":0.004,"filter":"bandpass","cutoff":$cut,"q":0.6,"attack":0.004,"decay":$grains,"sustain":0,"length":$grains2,"gain":$grain},
 {"source":"white","at":0.07,"filter":"bandpass","cutoff":$cut2,"q":0.7,"attack":0.008,"decay":$grains,"sustain":0,"length":$grains2,"gain":$grain2}],
 "fx":[{"type":"reverb","decay":0.4,"size":0.5,"mix":0.1,"predelay":4}]})",
                {{"thud", 130 / p.size}, {"body", s.body / p.size}, {"ring", s.ring}, {"cut", s.cut * (0.6 + 0.8 * p.tone)},
                 {"cut2", s.cut * 0.7}, {"grain", s.grain}, {"grain2", s.grain - 6}, {"grains", s.grains},
                 {"grains2", s.grains * 1.3}});
}

const std::map<std::string, std::string (*)(const TemplateParams &)> kTemplates = {
    {"impact", impact}, {"whoosh", whoosh}, {"riser", riser},     {"engine", engine},
    {"laser", laser},   {"door", door},     {"thunder", thunder}, {"footstep", footstep},
};

} // namespace

std::vector<std::string> templateNames() {
    std::vector<std::string> names;
    for (const auto &t : kTemplates) names.push_back(t.first);
    return names;
}

std::string templateRecipe(const std::string &name, const TemplateParams &params) {
    auto it = kTemplates.find(name);
    if (it == kTemplates.end()) return "";
    TemplateParams p = params;
    p.size = std::min(4.0f, std::max(0.2f, p.size));
    p.tone = std::min(1.0f, std::max(0.0f, p.tone));
    return it->second(p);
}

} // namespace aul::studio
