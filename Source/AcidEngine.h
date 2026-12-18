// ACID MACHINE(HTML版)のベースの音の作り方を、そのままC++にしたもの。
// ノコギリ波/矩形波 → ローパスフィルター2段 → (ディストーション) → 音量 → ディレイ
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>
#include <algorithm>

class AcidEngine
{
public:
    struct Params
    {
        bool square = false, dist = false, dly = false;
        double tune = 0;      // 半音
        double cut = 35, res = 45, env = 75, dec = 40, acc = 40;   // ACID MACHINE のつまみと同じ数字
        double vol = 50;      // 0〜100 (HTML版の 0〜.6 に当たる)
        double bpm = 130;     // ディレイの長さ(付点8分)に使う
    };

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        tmp.assign ((size_t) maxBlock, 0.f);
        dlyBuf.assign ((size_t) (sr * 2.0) + 8, 0.f);
        os = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) maxBlock);
        reset();
    }
    void reset()
    {
        phase = 0; updCount = 0; f1 = {}; f2 = {}; g = 0; attLeft = 0; releasing = false; gate = false; glideLeft = 0;
        std::fill (dlyBuf.begin(), dlyBuf.end(), 0.f); dlyW = 0; envVal = 0; baseSm = -1;
        if (os) os->reset();
    }
    void setParams (const Params& p) { P = p; }

    bool gateOpen() const { return gate; }

    // slide=true で、鳴っている音から次の音へなめらかにつなぐ（音の頭は鳴らし直さない）
    void noteOn (int note, bool accent, bool slide)
    {
        const double fr = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        if (slide && gate)
        {
            glideTarget = fr;
            glideTotal = std::max (1, (int) (.07 * sr));
            glideLeft = glideTotal;
            glideMul = std::pow (fr / freqNow, 1.0 / glideTotal);
            return;
        }
        freqNow = fr; glideLeft = 0;
        gate = true; releasing = false;
        g = 0; attTotal = std::max (1, (int) (.004 * sr)); attLeft = attTotal;
        accMult = accent ? 1.0 + P.acc / 60.0 * .7 : 1.0;
        const double base = cutHz (P.cut);
        depth = std::min (base + P.env * 70.0 * (accent ? 1.5 : 1.0), 14000.0) - base;
        const double tau = std::max (1e-4, P.dec / 100.0 * (accent ? .5 : 1.0) / 3.0);
        envStep8 = std::exp (-8.0 / (tau * sr));
        envVal = 1.0;
    }
    // 古い音に戻るとき（鳴らし直さず、音の高さだけ動かす）
    void glideTo (int note) { noteOn (note, false, true); }
    void gateOff()
    {
        gate = false; releasing = true;
        relCoef = 1.0 - std::exp (-1.0 / (.012 * sr));
    }

    // out に足し込む（モノラル）
    void process (float* out, int n)
    {
        const double tuneMul = std::pow (2.0, P.tune / 12.0);
        const double Q = P.res / 7.0;
        const double baseT = cutHz (P.cut);
        if (baseSm < 0) baseSm = baseT;
        if (P.dist != lastDist) { if (os) os->reset(); lastDist = P.dist; }

        for (int i = 0; i < n; ++i)
        {
            if (updCount == 0)
            {
                updCount = 8;
                baseSm += (baseT - baseSm) * .25;
                const double fc = std::min (baseSm + depth * envVal, 14000.0);
                setLP (fc, Q);
                envVal *= envStep8;
            }
            --updCount;
            if (glideLeft > 0)
            {
                freqNow *= glideMul;
                if (--glideLeft == 0) freqNow = glideTarget;
            }
            const double dt = std::min (.45, freqNow * tuneMul / sr);
            phase += dt; phase -= std::floor (phase);
            double v, p2 = phase + .5; p2 -= std::floor (p2);
            if (! P.square) v = 2*p2 - 1 - blep (p2, dt);   // ブラウザのノコギリ波と同じ：0から上がりはじめる
            else            v = (phase < .5 ? 1.0 : -1.0) + blep (phase, dt) - blep (p2, dt);
            v *= kOscScale;   // ブラウザの矩形波・ノコギリ波は、最大値が1になるようにそろえられていて、実際の高さは約0.85
            tmp[(size_t) i] = (float) f2.run (f1.run (v, a, b), a, b);
        }

        if (P.dist)   // 4倍にして、ひずませて、戻す
        {
            float* ptr = tmp.data();
            juce::dsp::AudioBlock<float> blk (&ptr, 1, (size_t) n);
            auto up = os->processSamplesUp (blk);
            float* u = up.getChannelPointer (0);
            for (size_t j = 0; j < up.getNumSamples(); ++j) { const float x = u[j]; u[j] = (41.f * x) / (1.f + 40.f * std::abs (x)); }
            os->processSamplesDown (blk);
            for (int i = 0; i < n; ++i) tmp[(size_t) i] *= .6f;
        }

        const double vol = P.vol * .006;
        const double dly = std::min ((double) dlyBuf.size() - 4, 60.0 / P.bpm * .75 * sr);
        const float send = P.dly ? .6f : 0.f;
        for (int i = 0; i < n; ++i)
        {
            if (releasing) g += (0.0 - g) * relCoef;
            else if (attLeft > 0) { g += 1.0 / attTotal; if (--attLeft == 0) g = 1.0; }
            const float amp = (float) (tmp[(size_t) i] * g * accMult * vol);
            // ディレイ(戻り .4 / 出力 .7)
            double rp = (double) dlyW - dly; if (rp < 0) rp += (double) dlyBuf.size();
            const int i0 = (int) rp, i1 = (i0 + 1) % (int) dlyBuf.size();
            const float y = dlyBuf[(size_t) i0] + (dlyBuf[(size_t) i1] - dlyBuf[(size_t) i0]) * (float) (rp - i0);
            dlyBuf[(size_t) dlyW] = amp * send + .4f * y;
            dlyW = (dlyW + 1) % (int) dlyBuf.size();
            out[i] += .7f * (amp + .7f * y);
        }
    }

private:
    struct Bq
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double run (double x, const double* a, const double* b)   // a: a1,a2  b: b0,b1,b2 (割り算ずみ)
        {
            const double y = b[0]*x + b[1]*x1 + b[2]*x2 - a[0]*y1 - a[1]*y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y; return y;
        }
    };
    static constexpr double kOscScale = 0.848;
    static double cutHz (double v) { return 80.0 * std::pow (125.0, (v - 5.0) / 95.0); }
    static double blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t*t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t*t + t + t + 1.0; }
        return 0.0;
    }
    // WebAudio の lowpass と同じ式（Q は dB）
    void setLP (double f, double qdb)
    {
        f = std::min (f, sr * .45);
        const double w = 2*juce::MathConstants<double>::pi*f/sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2*std::pow (10.0, qdb/20)), a0 = 1 + al;
        b[0] = (1-c)/2/a0; b[1] = (1-c)/a0; b[2] = b[0]; a[0] = -2*c/a0; a[1] = (1-al)/a0;
    }

    double sr = 44100;
    Params P; bool lastDist = false;
    double phase = 0, freqNow = 110, glideTarget = 110, glideMul = 1; int glideLeft = 0, glideTotal = 1;
    Bq f1, f2; double a[2] {}, b[3] {};
    double g = 0, accMult = 1, depth = 0, envVal = 0, envStep8 = .99, baseSm = -1, relCoef = .01;
    int updCount = 0;   // フィルターは8サンプルごとに計算し直す（ブロックの区切りに関係なく同じ音になるよう、数えつづける）
    int attLeft = 0, attTotal = 1; bool releasing = false, gate = false;
    std::vector<float> tmp, dlyBuf; int dlyW = 0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
};
