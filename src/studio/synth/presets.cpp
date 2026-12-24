// SPDX-License-Identifier: MPL-2.0
// Built in instruments and drums, written in the same format an AI would use.
#include "patch.h"

#include <map>

namespace aul::studio {
namespace {

const std::map<std::string, const char *> kPresets = {
    {"warm_pad", R"({"gain":-14,"layers":[
      {"source":"saw","voices":7,"detune":14,"width":0.9,"filter":"lowpass","cutoff":1400,"keytrack":0.4,
       "lfo_rate":0.17,"lfo_depth":0.35,"attack":0.7,"release":1.4},
      {"source":"triangle","semitones":-12,"gain":-6,"attack":0.5,"release":1.2}]})"},
    {"glass_pad", R"({"gain":-16,"layers":[
      {"source":"fm","fm_ratio":2.01,"fm_index":{"rel":[[0,0.4],[0.5,1.6],[1,0.5]]},"voices":3,"detune":7,
       "width":1,"attack":1.2,"release":2.5},
      {"source":"sine","semitones":12,"gain":-14,"vibrato_rate":4.5,"vibrato_cents":8,"attack":1.5,"release":2}]})"},
    {"sub_bass", R"({"gain":-8,"layers":[
      {"source":"sine","attack":0.02,"release":0.15},
      {"source":"triangle","gain":-12,"filter":"lowpass","cutoff":300,"drive":6,"attack":0.02,"release":0.15}]})"},
    {"pulse_bass", R"({"gain":-12,"layers":[
      {"source":"saw","voices":2,"detune":8,"filter":"lowpass","cutoff":260,"q":1.6,"keytrack":0.6,
       "filter_env":3,"filter_decay":0.14,"attack":0.002,"decay":0.25,"sustain":0.35,"release":0.06,"drive":8},
      {"source":"sine","gain":-6,"decay":0.3,"sustain":0.4,"release":0.06}]})"},
    {"pulse", R"({"gain":-16,"layers":[
      {"source":"square","voices":3,"detune":10,"width":0.7,"filter":"lowpass","cutoff":900,"q":1.2,
       "keytrack":0.7,"gate_rate":7.8667,"gate_duty":0.45,"attack":0.3,"release":0.2}]})"},
    {"braam", R"({"gain":-9,"layers":[
      {"source":"saw","voices":7,"detune":22,"width":0.8,"filter":"lowpass","q":1.3,
       "cutoff":{"rel":[[0,180],[0.18,2600],[1,420]]},"keytrack":0.3,"drive":16,
       "freq":[[0,0.985],[0.12,1.0]],"attack":0.06,"release":0.9},
      {"source":"square","semitones":-12,"gain":-4,"filter":"lowpass","cutoff":700,"drive":10,"attack":0.08,"release":0.9},
      {"source":"sine","semitones":-12,"gain":-3,"attack":0.02,"release":1.0},
      {"source":"pink","gain":-18,"filter":"bandpass","cutoff":{"rel":[[0,500],[0.2,2400],[1,700]]},"q":0.8,
       "attack":0.05,"release":0.7}]})"},
    {"brass_synth", R"({"gain":-14,"layers":[
      {"source":"saw","voices":5,"detune":12,"width":0.7,"filter":"lowpass","cutoff":700,"keytrack":0.8,
       "filter_env":2.2,"filter_attack":0.07,"filter_decay":0.5,"vibrato_rate":5.2,"vibrato_cents":9,
       "attack":0.05,"release":0.25}]})"},
    {"riser", R"({"gain":-12,"layers":[
      {"source":"white","filter":"bandpass","q":1.8,"cutoff":{"rel":[[0,250],[1,9000]]},
       "amp":{"rel":[[0,0.02],[0.6,0.25],[1,1]]},"attack":0.05,"release":0.04},
      {"source":"saw","voices":5,"detune":28,"width":1,"gain":-9,"freq":{"rel":[[0,0.5],[1,2]]},
       "filter":"lowpass","cutoff":{"rel":[[0,300],[1,7000]]},"amp":{"rel":[[0,0.05],[1,1]]},"release":0.04}]})"},
    {"pluck", R"({"gain":-12,"layers":[
      {"source":"saw","voices":2,"detune":6,"width":0.5,"filter":"lowpass","cutoff":500,"keytrack":1,
       "filter_env":3.5,"filter_attack":0,"filter_decay":0.25,"attack":0.002,"decay":0.6,"sustain":0,"release":0.3}]})"},
    {"bell", R"({"gain":-14,"layers":[
      {"source":"fm","fm_ratio":3.51,"fm_index":[[0,2.8],[1.5,0.2]],"attack":0.001,"decay":2.2,"sustain":0,"release":1.5},
      {"source":"sine","semitones":24,"gain":-18,"attack":0.001,"decay":0.6,"sustain":0,"release":0.4}]})"},
    {"organ", R"({"gain":-16,"layers":[
      {"source":"sine","attack":0.03,"release":0.2},{"source":"sine","semitones":12,"gain":-6,"release":0.2},
      {"source":"sine","semitones":19,"gain":-10,"release":0.2},{"source":"sine","semitones":24,"gain":-12,"release":0.2}]})"},
    /* drums: freq is in Hz here, they are played without a note */
    {"kick", R"({"gain":-2,"layers":[
      {"source":"sine","freq":[[0,160],[0.04,70],[0.3,44]],"attack":0.001,"decay":0.45,"sustain":0,"release":0.1,"length":0.45,"drive":4},
      {"source":"white","gain":-20,"filter":"highpass","cutoff":2000,"attack":0.0005,"decay":0.015,"sustain":0,"length":0.02,"release":0.01}]})"},
    {"boom", R"({"gain":-1,"layers":[
      {"source":"sine","freq":[[0,95],[0.12,48],[2,32]],"attack":0.003,"decay":2.2,"sustain":0,"length":2.4,"release":0.4,"drive":8},
      {"source":"resonator","freq":68,"modes":[[1,0.9,1],[1.59,0.6,0.7],[2.14,0.4,0.45],[2.93,0.25,0.3]],"excite":0.012,"gain":-8,"length":0.05},
      {"source":"brown","gain":-8,"filter":"lowpass","cutoff":[[0,900],[1.2,120]],"attack":0.002,"decay":1.1,"sustain":0,"length":1.4,"release":0.3}]})"},
    {"tom", R"({"gain":-4,"layers":[
      {"source":"resonator","freq":105,"modes":[[1,0.55,1],[1.6,0.3,0.6],[2.3,0.18,0.4]],"excite":0.004,"length":0.02},
      {"source":"pink","gain":-16,"filter":"lowpass","cutoff":3000,"attack":0.001,"decay":0.06,"sustain":0,"length":0.08}]})"},
    {"snare", R"({"gain":-6,"layers":[
      {"source":"white","filter":"bandpass","cutoff":2600,"q":0.6,"attack":0.001,"decay":0.18,"sustain":0,"length":0.22,"release":0.05},
      {"source":"triangle","freq":[[0,240],[0.05,185]],"gain":-6,"attack":0.001,"decay":0.11,"sustain":0,"length":0.13}]})"},
    {"hat", R"({"gain":-14,"layers":[
      {"source":"white","filter":"highpass","cutoff":7500,"attack":0.001,"decay":0.045,"sustain":0,"length":0.06,"release":0.02}]})"},
    {"clap", R"({"gain":-8,"layers":[
      {"source":"white","filter":"bandpass","cutoff":1500,"q":0.9,"attack":0.001,"decay":0.012,"sustain":0,"length":0.012},
      {"source":"white","at":0.012,"filter":"bandpass","cutoff":1500,"q":0.9,"attack":0.001,"decay":0.012,"sustain":0,"length":0.012},
      {"source":"white","at":0.025,"filter":"bandpass","cutoff":1400,"q":0.8,"attack":0.001,"decay":0.16,"sustain":0,"length":0.2}]})"},
    {"crash", R"({"gain":-13,"layers":[
      {"source":"white","voices":2,"width":1,"filter":"highpass","cutoff":[[0,3500],[2,6000]],"attack":0.001,"decay":2.0,"sustain":0,"length":2.4,"release":0.5},
      {"source":"resonator","freq":520,"gain":-18,"modes":[[1,1.6,1],[1.47,1.3,0.8],[2.09,1.1,0.7],[2.56,0.9,0.6],[3.9,0.7,0.5],[5.4,0.5,0.4]],"length":0.05}]})"},
    {"swell", R"({"gain":-13,"layers":[
      {"source":"white","voices":2,"width":1,"filter":"highpass","cutoff":3800,
       "amp":{"rel":[[0,0.02],[0.5,0.15],[0.85,0.55],[1,1]]},"attack":0.02,"release":0.35}]})"},
    {"sub_drop", R"({"gain":-4,"layers":[
      {"source":"sine","freq":{"rel":[[0,120],[1,28]]},"attack":0.01,"decay":4,"sustain":0.2,"release":0.3,"drive":5}]})"},
};

} // namespace

const char *presetJson(const std::string &name) {
    auto it = kPresets.find(name);
    return it == kPresets.end() ? nullptr : it->second;
}

std::vector<std::string> presetNames() {
    std::vector<std::string> names;
    for (const auto &p : kPresets) names.push_back(p.first);
    return names;
}

} // namespace aul::studio
