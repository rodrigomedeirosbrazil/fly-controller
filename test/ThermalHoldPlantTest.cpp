#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <vector>
#include "../src/Power/ThermalHoldController.h"
using namespace std;

// Closed-loop check of ThermalHoldController against a synthetic motor plant
// (mirror of simulate_s in the thermal-hold sim): dT/dt = a*I^2 - b*(T - Tamb),
// I = min(Imax, c*(out/100)^p) delayed 3 s, noisy integer readings.

struct Plant {
    double a, b, tamb, c, p, imax;
    int maxC;
};

static const Plant TMOTOR = {102.7e-6, 0.0053, 21.0, 424.0, 2.62, 225.0, 150};
static const Plant XAG = {47.8e-6, 0.0096, 35.0, 280.0, 2.59, 202.0, 110};

static const int PERIOD_MS = 500;
static const int SUBSTEPS = 4;
static const int LAG_PERIODS = 6;  // 3 s current delay

struct Trace {
    vector<int> reading;
    vector<int> ceiling;
    vector<int> demand;
};

// demandFn(timeS, reading) -> demand %
template <typename DemandFn>
static Trace run(const Plant& pl, double sigma, unsigned seed, int seconds, DemandFn demandFn) {
    mt19937 rng(seed);
    normal_distribution<double> noise(0.0, sigma);
    ThermalHoldController ctrl;
    double T = pl.tamb;
    vector<double> ihist(LAG_PERIODS + 1, 0.0);
    Trace tr;
    const int steps = seconds * 1000 / PERIOD_MS;
    int lastReading = static_cast<int>(lround(T));
    for (int i = 0; i < steps; i++) {
        const uint32_t nowMs = static_cast<uint32_t>(i) * PERIOD_MS;
        const int reading = static_cast<int>(lround(T + noise(rng)));
        const int demand = demandFn(nowMs / 1000.0, lastReading);
        lastReading = reading;
        ThermalHoldInput in{nowMs, reading * 1000, true, pl.maxC * 1000,
                            static_cast<uint8_t>(demand)};
        const int ceiling = ctrl.update(in);
        const int out = min(demand, ceiling);
        const double cur = out <= 1 ? 0.0 : min(pl.imax, pl.c * pow(out / 100.0, pl.p));
        ihist.push_back(cur);
        const double il = ihist[ihist.size() - 1 - LAG_PERIODS];
        const double dt = (PERIOD_MS / 1000.0) / SUBSTEPS;
        for (int s = 0; s < SUBSTEPS; s++) T += (pl.a * il * il - pl.b * (T - pl.tamb)) * dt;
        tr.reading.push_back(reading);
        tr.ceiling.push_back(ceiling);
        tr.demand.push_back(demand);
    }
    return tr;
}

static int stdDemand(double tS, int) { return tS < 90.0 ? 100 : 80; }

static const double SIGMAS[] = {0.5, 1.0};
static const int RUN_S = 690;
static const int TAIL_STEPS = 300 * 1000 / PERIOD_MS;

static void checkNeverExceeds(const Plant& pl) {
    for (double sigma : SIGMAS)
        for (unsigned seed = 1; seed <= 5; seed++) {
            Trace tr = run(pl, sigma, seed, RUN_S, stdDemand);
            const int mx = *max_element(tr.reading.begin(), tr.reading.end());
            assert(mx <= pl.maxC);
        }
}

void test_tmotor_never_exceeds_max() {
    checkNeverExceeds(TMOTOR);
    cout << "PASS test_tmotor_never_exceeds_max" << endl;
}

void test_xag_never_exceeds_max() {
    checkNeverExceeds(XAG);
    cout << "PASS test_xag_never_exceeds_max" << endl;
}

void test_settles_in_margin_band() {
    for (const Plant* pl : {&TMOTOR, &XAG})
        for (double sigma : SIGMAS)
            for (unsigned seed = 1; seed <= 5; seed++) {
                Trace tr = run(*pl, sigma, seed, RUN_S, stdDemand);
                double sum = 0;
                const size_t n = tr.reading.size();
                for (size_t i = n - TAIL_STEPS; i < n; i++) sum += tr.reading[i];
                const double mean = sum / TAIL_STEPS;
                assert(mean >= pl->maxC - 7.0 && mean <= pl->maxC);
            }
    cout << "PASS test_settles_in_margin_band" << endl;
}

void test_no_drift_to_zero() {
    for (const Plant* pl : {&TMOTOR, &XAG})
        for (double sigma : SIGMAS)
            for (unsigned seed = 1; seed <= 5; seed++) {
                Trace tr = run(*pl, sigma, seed, RUN_S, stdDemand);
                const size_t n = tr.ceiling.size();
                double sum = 0, sumSq = 0;
                int lo = 100;
                for (size_t i = n - TAIL_STEPS; i < n; i++) {
                    sum += tr.ceiling[i];
                    sumSq += static_cast<double>(tr.ceiling[i]) * tr.ceiling[i];
                    lo = min(lo, tr.ceiling[i]);
                }
                const double mean = sum / TAIL_STEPS;
                const double sd = sqrt(max(0.0, sumSq / TAIL_STEPS - mean * mean));
                assert(lo >= 30);
                assert(sd < 8.0);
            }
    cout << "PASS test_no_drift_to_zero" << endl;
}

void test_xag_surge_near_limit() {
    for (double sigma : SIGMAS)
        for (unsigned seed = 1; seed <= 5; seed++) {
            bool surged = false;
            auto demandFn = [&surged](double, int lastReading) {
                if (lastReading >= 94) surged = true;
                return surged ? 92 : 80;
            };
            Trace tr = run(XAG, sigma, seed, 1200, demandFn);
            assert(surged);
            const int mx = *max_element(tr.reading.begin(), tr.reading.end());
            assert(mx <= 110);
            // The ceiling's effect on the output at the current demand never steps more than
            // 5 points per update. The raw ceiling may jump from 100 to its seed on activation
            // (and back on release), but that happens above the pilot's demand: no effect.
            for (size_t i = 1; i < tr.ceiling.size(); i++) {
                const int now = min(tr.demand[i], tr.ceiling[i]);
                const int before = min(tr.demand[i], tr.ceiling[i - 1]);
                assert(abs(now - before) <= 5);
            }
        }
    cout << "PASS test_xag_surge_near_limit" << endl;
}

int main() {
    test_tmotor_never_exceeds_max();
    test_xag_never_exceeds_max();
    test_settles_in_margin_band();
    test_no_drift_to_zero();
    test_xag_surge_near_limit();
    return 0;
}
