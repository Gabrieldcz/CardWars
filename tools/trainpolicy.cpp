// Trains the learned policy (src/LearnedPolicy.*) to copy the strong bot: softmax regression over the candidate actions of every recorded decision.
//   trainpolicy <data file> [more data files...] -o <weights.bin> [-inc <PolicyWeights.inc>] [-epochs N] [-lr X] [-l2 X]
// Prints how often the model picks the action the teacher picked on decisions it has not been trained on (and how often "always the plain bot choice" would).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "LearnedPolicy.hpp"

using namespace cw;

namespace {

struct Data {
    std::vector<std::uint32_t> slot;
    std::vector<float> value;
    std::vector<std::uint32_t> candBegin;       // per candidate: first feature (size = candidates + 1)
    std::vector<std::uint32_t> decCandBegin;    // per decision: first candidate (size = decisions + 1)
    std::vector<std::uint16_t> chosen;
    std::vector<std::uint8_t> phase;
    std::size_t decisions() const { return chosen.size(); }
};

template <class T>
bool get(std::ifstream& in, T& v) {
    in.read(reinterpret_cast<char*>(&v), sizeof(T));
    return static_cast<bool>(in);
}

bool load(const std::string& path, Data& d) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    if (d.candBegin.empty()) { d.candBegin.push_back(0); d.decCandBegin.push_back(0); }
    for (;;) {
        std::uint16_t n, chosen;
        std::uint8_t phase;
        if (!get(in, n) || !get(in, chosen) || !get(in, phase)) break;
        bool ok = true;
        for (int c = 0; c < n && ok; ++c) {
            std::uint16_t nf;
            if (!get(in, nf)) { ok = false; break; }
            for (int k = 0; k < nf; ++k) {
                std::uint32_t s;
                float v;
                if (!get(in, s) || !get(in, v)) { ok = false; break; }
                d.slot.push_back(s);
                d.value.push_back(v);
            }
            d.candBegin.push_back(static_cast<std::uint32_t>(d.slot.size()));
        }
        if (!ok) break;
        d.decCandBegin.push_back(static_cast<std::uint32_t>(d.candBegin.size() - 1));
        d.chosen.push_back(chosen);
        d.phase.push_back(phase);
    }
    return true;
}

double scoreOf(const Data& d, std::size_t cand, const std::vector<float>& w) {
    double s = 0;
    for (std::uint32_t k = d.candBegin[cand]; k < d.candBegin[cand + 1]; ++k) s += static_cast<double>(w[d.slot[k]]) * d.value[k];
    return s;
}

struct Eval {
    double accuracy = 0, loss = 0, plainAccuracy = 0, deviationRecall = 0, mainAccuracy = 0, fightAccuracy = 0;
    long n = 0, deviations = 0;
};

Eval evaluate(const Data& d, const std::vector<std::size_t>& ids, const std::vector<float>& w) {
    Eval e;
    long hit = 0, plainHit = 0, devHit = 0, mainN = 0, mainHit = 0, fightN = 0, fightHit = 0;
    double loss = 0;
    for (const std::size_t i : ids) {
        const std::uint32_t c0 = d.decCandBegin[i], c1 = d.decCandBegin[i + 1];
        std::vector<double> s(c1 - c0);
        double mx = -1e300;
        for (std::uint32_t c = c0; c < c1; ++c) { s[c - c0] = scoreOf(d, c, w); mx = std::max(mx, s[c - c0]); }
        double z = 0;
        for (double v : s) z += std::exp(v - mx);
        loss += -(s[d.chosen[i]] - mx - std::log(z));
        int best = 0;
        for (std::size_t c = 1; c < s.size(); ++c) if (s[c] > s[static_cast<std::size_t>(best)]) best = static_cast<int>(c);
        const bool ok = best == d.chosen[i];
        hit += ok;
        plainHit += d.chosen[i] == 0;
        if (d.chosen[i] != 0) { ++e.deviations; devHit += ok; }
        if (d.phase[i] == 0) { ++mainN; mainHit += ok; } else { ++fightN; fightHit += ok; }
        ++e.n;
    }
    if (e.n) {
        e.accuracy = static_cast<double>(hit) / static_cast<double>(e.n);
        e.plainAccuracy = static_cast<double>(plainHit) / static_cast<double>(e.n);
        e.loss = loss / static_cast<double>(e.n);
    }
    if (e.deviations) e.deviationRecall = static_cast<double>(devHit) / static_cast<double>(e.deviations);
    if (mainN) e.mainAccuracy = static_cast<double>(mainHit) / static_cast<double>(mainN);
    if (fightN) e.fightAccuracy = static_cast<double>(fightHit) / static_cast<double>(fightN);
    return e;
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> files;
    std::string outBin, outInc;
    int epochs = 14;
    double lr = 0.15, l2 = 2e-6;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-o" && i + 1 < argc) outBin = argv[++i];
        else if (a == "-inc" && i + 1 < argc) outInc = argv[++i];
        else if (a == "-epochs" && i + 1 < argc) epochs = std::atoi(argv[++i]);
        else if (a == "-lr" && i + 1 < argc) lr = std::atof(argv[++i]);
        else if (a == "-l2" && i + 1 < argc) l2 = std::atof(argv[++i]);
        else files.push_back(a);
    }
    if (files.empty() || outBin.empty()) {
        std::cerr << "usage: trainpolicy <data files...> -o <weights.bin> [-inc <PolicyWeights.inc>] [-epochs N] [-lr X] [-l2 X]\n";
        return 2;
    }
    Data d;
    for (const auto& f : files) if (!load(f, d)) { std::cerr << "cannot read " << f << "\n"; return 1; }
    std::cout << d.decisions() << " decisions, " << d.slot.size() << " feature entries\n";
    std::vector<std::size_t> all(d.decisions());
    for (std::size_t i = 0; i < all.size(); ++i) all[i] = i;
    std::mt19937 rng(12345);
    std::shuffle(all.begin(), all.end(), rng);
    const std::size_t holdout = all.size() / 10;
    std::vector<std::size_t> valid(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(holdout)), train(all.begin() + static_cast<std::ptrdiff_t>(holdout), all.end());
    std::vector<float> w(kPolicyDim, 0.0f), g2(kPolicyDim, 1e-3f);
    const Eval base = evaluate(d, valid, w);
    std::cout << "holdout " << valid.size() << " decisions: always-plain accuracy " << base.plainAccuracy * 100 << "%, decisions where the teacher deviates " << base.deviations << "\n";
    for (int epoch = 0; epoch < epochs; ++epoch) {
        std::shuffle(train.begin(), train.end(), rng);
        for (const std::size_t i : train) {
            const std::uint32_t c0 = d.decCandBegin[i], c1 = d.decCandBegin[i + 1];
            const std::size_t n = c1 - c0;
            std::vector<double> p(n);
            double mx = -1e300;
            for (std::size_t c = 0; c < n; ++c) { p[c] = scoreOf(d, c0 + static_cast<std::uint32_t>(c), w); mx = std::max(mx, p[c]); }
            double z = 0;
            for (double& v : p) { v = std::exp(v - mx); z += v; }
            for (double& v : p) v /= z;
            for (std::size_t c = 0; c < n; ++c) {
                const double grad = p[c] - (c == d.chosen[i] ? 1.0 : 0.0);
                if (std::fabs(grad) < 1e-6) continue;
                const std::uint32_t cand = c0 + static_cast<std::uint32_t>(c);
                for (std::uint32_t k = d.candBegin[cand]; k < d.candBegin[cand + 1]; ++k) {
                    const std::uint32_t s = d.slot[k];
                    const float gr = static_cast<float>(grad) * d.value[k] + static_cast<float>(l2) * w[s];
                    g2[s] += gr * gr;
                    w[s] -= static_cast<float>(lr) * gr / std::sqrt(g2[s]);
                }
            }
        }
        const Eval e = evaluate(d, valid, w);
        std::cout << "epoch " << epoch + 1 << ": holdout accuracy " << e.accuracy * 100 << "% (main " << e.mainAccuracy * 100 << "%, fight " << e.fightAccuracy * 100
                  << "%), picks the teacher deviation " << e.deviationRecall * 100 << "% of the time, loss " << e.loss << "\n" << std::flush;
    }
    {
        std::ofstream out(outBin, std::ios::binary);
        out.write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size() * sizeof(float)));
    }
    if (!outInc.empty()) {
        std::ofstream inc(outInc);
        std::vector<std::size_t> nz;
        for (std::size_t i = 0; i < w.size(); ++i) if (std::fabs(w[i]) > 1e-3f) nz.push_back(i);
        inc << "// Generated by tools/trainpolicy.cpp: the non-zero weights of the learned policy (feature slot, weight).\n";
        inc << "static const std::uint32_t kBuiltinIndex[] = {";
        for (std::size_t k = 0; k < nz.size(); ++k) inc << (k ? "," : "") << nz[k];
        inc << (nz.empty() ? "0" : "") << "};\nstatic const float kBuiltinValue[] = {";
        inc.precision(5);
        for (std::size_t k = 0; k < nz.size(); ++k) inc << (k ? "," : "") << w[nz[k]] << "f";
        inc << (nz.empty() ? "0.0f" : "") << "};\nstatic const std::size_t kBuiltinCount = " << nz.size() << ";\n";
        std::cout << nz.size() << " non-zero weights written to " << outInc << "\n";
    }
    return 0;
}
