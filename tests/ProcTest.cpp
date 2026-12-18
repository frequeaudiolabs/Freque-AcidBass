// 画面なしで動かして、音の出かたを確かめる試験
#include "PluginProcessor.h"
#include <cstdio>
#include <cmath>
#include <fstream>

static int fails = 0, total = 0;
#define CHECK(cond, ...) do { ++total; if (!(cond)) { ++fails; std::printf ("  NG: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Ev { int t; int kind; int a, b; };   // kind: 0=noteOn 1=noteOff 2=CC
static Ev on (int t, int n, int v = 100) { return { t, 0, n, v }; }
static Ev off (int t, int n) { return { t, 1, n, 0 }; }
static Ev cc (int t, int c, int v) { return { t, 2, c, v }; }
static int S (double sec, double sr) { return (int) std::lround (sec * sr); }

static void setParam (AcidBassProcessor& p, const juce::String& id, float v)
{
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
static void clean (AcidBassProcessor& p)   // 試験しやすい設定（フィルター全開・エンベロープ弱め）
{
    setParam (p, "cut", 100); setParam (p, "res", 0); setParam (p, "env", 1); setParam (p, "dec", 70); setParam (p, "vol", 100);
}

static std::vector<float> run (AcidBassProcessor& p, std::vector<Ev> ev, double secs, int block = 512, std::vector<float>* right = nullptr)
{
    const double sr = p.getSampleRate();
    p.prepareToPlay (sr, block);
    const int total = (int) (secs * sr);
    std::vector<float> o;
    juce::AudioBuffer<float> b (2, block);
    for (int pos = 0; pos < total; pos += block)
    {
        juce::MidiBuffer m;
        for (auto& e : ev)
            if (e.t >= pos && e.t < pos + block)
            {
                if (e.kind == 0) m.addEvent (juce::MidiMessage::noteOn (1, e.a, (juce::uint8) e.b), e.t - pos);
                else if (e.kind == 1) m.addEvent (juce::MidiMessage::noteOff (1, e.a), e.t - pos);
                else m.addEvent (juce::MidiMessage::controllerEvent (1, e.a, e.b), e.t - pos);
            }
        p.processBlock (b, m);
        for (int i = 0; i < block; ++i) { o.push_back (b.getSample (0, i)); if (right) right->push_back (b.getSample (1, i)); }
    }
    return o;
}
static float peak (const std::vector<float>& v, int a = 0, int b = 1 << 30)
{
    float m = 0; for (int i = a; i < std::min<int> (b, (int) v.size()); ++i) m = std::max (m, std::abs (v[(size_t) i])); return m;
}
static float rms (const std::vector<float>& v, int a, int b)
{
    double s = 0; int n = 0; for (int i = a; i < std::min<int> (b, (int) v.size()); ++i, ++n) s += v[(size_t) i] * v[(size_t) i]; return n ? (float) std::sqrt (s / n) : 0.f;
}
static bool finite (const std::vector<float>& v) { for (float x : v) if (! std::isfinite (x)) return false; return true; }
// 自己相関で音の高さ(Hz)を測る
static double pitchAt (const std::vector<float>& v, double sr, int a, int len)
{
    const int lo = (int) (sr / 600), hi = (int) (sr / 40);
    double best = -1; int bl = lo;
    std::vector<double> r ((size_t) hi + 2, 0.0);
    for (int l = lo; l <= hi; ++l)
    {
        double s = 0, e1 = 0, e2 = 0;
        for (int i = 0; i < len && a + i + l < (int) v.size(); ++i) { s += v[(size_t) (a + i)] * v[(size_t) (a + i + l)]; e1 += v[(size_t) (a + i)] * v[(size_t) (a + i)]; e2 += v[(size_t) (a + i + l)] * v[(size_t) (a + i + l)]; }
        r[(size_t) l] = s / (std::sqrt (e1 * e2) + 1e-12);
        if (r[(size_t) l] > best) { best = r[(size_t) l]; bl = l; }
    }
    // いちばん近い最初の山を選ぶ（倍の周期にだまされないように）
    for (int l = lo + 1; l < hi; ++l)
        if (r[(size_t) l] > r[(size_t) l - 1] && r[(size_t) l] >= r[(size_t) l + 1] && r[(size_t) l] > 0.9 * best) { bl = l; break; }
    const double y0 = r[(size_t) bl - 1], y1 = r[(size_t) bl], y2 = r[(size_t) bl + 1], d = (y0 - 2*y1 + y2);
    const double off = d != 0 ? 0.5 * (y0 - y2) / d : 0;
    return sr / (bl + off);
}

// ACID MACHINE の最初のパターンを、MIDI(CC付き)にしたもの。WebAudio版と比べるために使う
static std::vector<Ev> patternEvents (double sr, double bpm)
{
    // c2 . c3a c2 . . d#2 c2s . c2 f2s g2 . c2a c3 .
    struct St { int n; bool a, s; };
    const St pat[16] = { {36,0,0},{-1,0,0},{48,1,0},{36,0,0},{-1,0,0},{-1,0,0},{39,0,0},{36,0,1},{-1,0,0},{36,0,0},{41,0,1},{43,0,0},{-1,0,0},{36,1,0},{48,0,0},{-1,0,0} };
    const double sd = 60.0 / bpm / 4.0, tick = 60.0 / bpm / 480.0;
    std::vector<Ev> ev; int ca = 0, cs = 0;
    for (int k = 0; k < 16; ++k)
    {
        if (pat[k].n < 0) continue;
        const int t0 = S (k * sd, sr);
        const bool held = k < 15 && pat[k + 1].n >= 0 && pat[k + 1].s;
        const int len = S (held ? sd + 6 * tick : sd * .85, sr);
        const int wa = pat[k].a ? 127 : 0, ws = pat[k].s ? 127 : 0;
        if (wa != ca) { ev.push_back (cc (t0, 16, wa)); ca = wa; }
        if (ws != cs) { ev.push_back (cc (t0, 65, ws)); cs = ws; }
        ev.push_back (on (t0, pat[k].n, pat[k].a ? 127 : 90));
        ev.push_back (off (t0 + len, pat[k].n));
    }
    return ev;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc > 2 && juce::String (argv[1]) == "--shot")
    {
        AcidBassProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
        juce::File out (argv[2]); out.deleteFile();
        juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("editor %d x %d\n", ed->getWidth(), ed->getHeight());
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "--dbg")
    {
        const double sr = 48000;
        for (int d = 0; d < 4; ++d)
        {
            AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512);
            setParam (p, "dist", (float) (d & 1)); setParam (p, "dly", (float) (d >> 1));
            auto pat = patternEvents (sr, 130.0);
            auto a = run (p, pat, 2.5, 512), b = run (p, pat, 2.5, 64);
            float md = 0; size_t at = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) if (std::abs (a[i] - b[i]) > md) { md = std::abs (a[i] - b[i]); at = i; }
            std::printf ("dist=%d dly=%d maxdiff=%g at %zu (peak %.3f)\n", d & 1, d >> 1, md, at, peak (a));
        }
        return 0;
    }
    if (argc > 3 && juce::String (argv[1]) == "--dump")   // WebAudio版との比べ用
    {
        AcidBassProcessor p; const double sr = 48000; p.setRateAndBufferSizeDetails (sr, 512);
        // 設定番号: 1=SAW+DIST+DLY(標準つまみ) 2=SQR(つまみ変更) 3=SAW(つまみ変更) 4=SAW+DIST 5=SAW+DLY 6=SQR+DIST 7=SQR+DLY
        const int v = juce::String (argv[3]).getIntValue();
        const bool sq = v == 2 || v == 6 || v == 7;
        setParam (p, "wave", sq ? 1.f : 0.f);
        if (v == 1 || v == 4 || v == 5 || v == 8) {}   // 標準のつまみ
        else { setParam (p, "cut", 60); setParam (p, "res", 70); setParam (p, "env", 50); setParam (p, "dec", 30); setParam (p, "acc", 50); }
        setParam (p, "dist", (v == 1 || v == 4 || v == 6) ? 1.f : 0.f); setParam (p, "dly", (v == 1 || v == 5 || v == 7) ? 1.f : 0.f);
        auto o = run (p, patternEvents (sr, 130.0), 4.0);
        std::ofstream f (argv[2], std::ios::binary); f.write ((const char*) o.data(), (std::streamsize) (o.size() * 4));
        return 0;
    }

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("== sample rate %.0f\n", sr);
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512); clean (p);
        for (int wave = 0; wave < 2; ++wave)
        {
            setParam (p, "wave", (float) wave);
            for (int note : { 33, 45, 57 })
            {
                auto o = run (p, { on (0, note), off (S (.6, sr), note) }, 0.9);
                const double want = 440.0 * std::pow (2.0, (note - 69) / 12.0), got = pitchAt (o, sr, S (.15, sr), 4096);
                CHECK (std::abs (got / want - 1.0) < 0.006, "wave %d note %d: %.2f Hz (want %.2f)", wave, note, got, want);
                CHECK (finite (o) && peak (o) > 0.05f && peak (o) < 1.5f, "wave %d note %d: level %.3f", wave, note, peak (o));
            }
        }
    }

    const double sr = 48000;
    std::printf ("== behaviour\n");
    {
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512); clean (p);
        setParam (p, "wave", 1);
        // チューン
        setParam (p, "tune", 12.f);
        auto t = run (p, { on (0, 45), off (S (.5, sr), 45) }, .6);
        CHECK (std::abs (pitchAt (t, sr, S (.15, sr), 4096) / 220.0 - 1) < 0.006, "tune +12");
        setParam (p, "tune", 0.f);
        // 音の頭の位置
        auto o = run (p, { on (1000, 45), off (S (.3, sr), 45) }, .4);
        int first = 0; while (first < (int) o.size() && o[(size_t) first] == 0.f) ++first;
        CHECK (first >= 1000 && first <= 1003, "onset at %d (want 1000)", first);
        // 音を離したら消える
        auto r = run (p, { on (0, 45), off (S (.3, sr), 45) }, .5);
        CHECK (peak (r, S (.3, sr) + S (.08, sr)) < peak (r) * 0.01f, "release not fast enough (%.4f)", peak (r, S (.38, sr)));
        CHECK (peak (r, S (.3, sr) - 2000, S (.3, sr)) > 0.05f, "note too short");
        // 左右が同じ
        std::vector<float> rr; auto ll = run (p, { on (0, 45), off (S (.2, sr), 45) }, .3, 512, &rr);
        CHECK (ll == rr, "L/R differ");
    }
    {   // アクセント
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512);   // 標準の設定のまま
        setParam (p, "wave", 0);
        auto n = run (p, { on (0, 36, 90), off (S (.4, sr), 36) }, .5);
        auto a = run (p, { cc (0, 16, 127), on (0, 36, 90), off (S (.4, sr), 36) }, .5);
        auto v = run (p, { on (0, 36, 127), off (S (.4, sr), 36) }, .5);
        const float ratio = peak (a) / peak (n);
        std::printf ("  accent/normal peak ratio %.2f\n", ratio);
        CHECK (ratio > 1.3f && ratio < 3.5f, "accent ratio %.2f", ratio);
        CHECK (a == v, "velocity 127 should equal CC16");
        // アクセントのときは、フィルターの閉じ方がはやい（あとの方が、音が小さい）
        // CC16 を0に戻すと、次の音は普通
        auto z = run (p, { cc (0, 16, 127), cc (S (.01, sr), 16, 0), on (S (.02, sr), 36, 90), off (S (.4, sr), 36) }, .5);
        CHECK (std::abs (peak (z) - peak (n)) < 1e-3f, "CC16 off");
    }
    {   // スライド
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512); clean (p);
        setParam (p, "wave", 1);
        const int t2 = S (.25, sr);
        std::vector<Ev> sl = { on (0, 45), cc (t2, 65, 127), on (t2, 57), off (t2 + S (.006, sr), 45), off (S (.6, sr), 57) };
        std::vector<Ev> ns = { on (0, 45), on (t2, 57), off (t2 + S (.006, sr), 45), off (S (.6, sr), 57) };
        auto s = run (p, sl, .7), n = run (p, ns, .7);
        const float before = rms (s, t2 - 480, t2);
        float minSl = 1e9f, minNs = 1e9f;
        for (int a = t2 - 100; a < t2 + 600; a += 24) { minSl = std::min (minSl, rms (s, a, a + 96)); minNs = std::min (minNs, rms (n, a, a + 96)); }
        std::printf ("  slide dip: %.3f of before (no slide: %.3f)\n", minSl / before, minNs / before);
        CHECK (minSl > before * 0.4f, "slide should not retrigger (%.3f)", minSl / before);
        CHECK (minNs < before * 0.5f, "no slide should retrigger (%.3f)", minNs / before);
        CHECK (std::abs (pitchAt (s, sr, S (.4, sr), 4096) / 220.0 - 1) < 0.006, "pitch after slide");
        const double mid = pitchAt (s, sr, t2 + S (.025, sr), S (.02, sr));
        std::printf ("  pitch 25ms into slide: %.1f Hz\n", mid);
        CHECK (mid > 125 && mid < 200, "glide midway %.1f", mid);
        CHECK (std::abs (pitchAt (n, sr, t2 + S (.05, sr), 2048) / 220.0 - 1) < 0.02, "no-slide jumps right away");
        // スライドは、前の音が鳴っていないと効かない（休符のあとはふつうの音）
        std::vector<Ev> rs = { on (0, 45), off (S (.1, sr), 45), cc (t2, 65, 127), on (t2, 57), off (S (.6, sr), 57) };
        auto q = run (p, rs, .7);
        float minQ = 1e9f; for (int a = t2 - 100; a < t2 + 600; a += 24) minQ = std::min (minQ, rms (q, a, a + 96));
        CHECK (minQ < 0.2f * before + 1e-9f, "slide after a rest should retrigger");
    }
    {   // 鍵盤を重ねて弾いた後、あとの鍵盤を離すと前の音に戻る
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512); clean (p); setParam (p, "wave", 1);
        auto o = run (p, { on (0, 45), on (S (.2, sr), 52), off (S (.4, sr), 52), off (S (.7, sr), 45) }, .9);
        CHECK (std::abs (pitchAt (o, sr, S (.55, sr), 4096) / 110.0 - 1) < 0.01, "back to held note: %.2f", pitchAt (o, sr, S (.55, sr), 4096));
        CHECK (peak (o, S (.5, sr), S (.65, sr)) > 0.05f, "still sounding");
        CHECK (peak (o, S (.8, sr)) < 0.01f, "silent at end");
    }
    {   // ディレイ
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512); clean (p);
        std::vector<Ev> ev = { on (0, 45), off (S (.05, sr), 45) };
        auto d0 = run (p, ev, 1.2); setParam (p, "dly", 1);
        auto d1 = run (p, ev, 1.2);
        const int e1 = S (60.0 / 130 * .75, sr);
        const float dry = peak (d0, 0, S (.05, sr)), echo = peak (d1, e1 - 200, e1 + S (.06, sr)), none = peak (d0, e1 - 200, e1 + S (.06, sr));
        std::printf ("  echo level %.3f of note; without delay %.5f\n", echo / dry, none);
        CHECK (none < 1e-4f && echo > dry * 0.3f, "echo missing");
        CHECK (peak (d1, e1 * 2 - 200, e1 * 2 + S (.06, sr)) > echo * 0.2f, "feedback echo missing");
    }
    {   // ディストーション・いろいろなつまみ・ブロックの大きさ
        AcidBassProcessor p; p.setRateAndBufferSizeDetails (sr, 512);
        auto pat = patternEvents (sr, 130.0);
        setParam (p, "dist", 1); setParam (p, "dly", 1);
        auto a = run (p, pat, 2.5, 512), b = run (p, pat, 2.5, 64), c = run (p, pat, 2.5, 333);
        float md = 0, md2 = 0; for (size_t i = 0; i < std::min ({ a.size(), b.size(), c.size() }); ++i) { md = std::max (md, std::abs (a[i] - b[i])); md2 = std::max (md2, std::abs (a[i] - c[i])); }
        CHECK (md < 1e-4f && md2 < 1e-4f, "block size changes sound (%g, %g)", md, md2);
        CHECK (finite (a) && peak (a) > 0.05f && peak (a) < 1.5f, "dist level %.3f", peak (a));
        juce::Random rnd (7); float worst = 0; bool ok = true;
        for (int k = 0; k < 40; ++k)
        {
            setParam (p, "wave", (float) rnd.nextInt (2)); setParam (p, "tune", rnd.nextFloat() * 24 - 12); setParam (p, "cut", 5 + rnd.nextFloat() * 95);
            setParam (p, "res", rnd.nextFloat() * 90); setParam (p, "env", 1 + rnd.nextFloat() * 99); setParam (p, "dec", 10 + rnd.nextFloat() * 60);
            setParam (p, "acc", 10 + rnd.nextFloat() * 50); setParam (p, "vol", rnd.nextFloat() * 100); setParam (p, "dist", (float) rnd.nextInt (2)); setParam (p, "dly", (float) rnd.nextInt (2));
            auto o = run (p, pat, 2.2); ok = ok && finite (o); worst = std::max (worst, peak (o));
        }
        std::printf ("  random settings: worst peak %.2f\n", worst);
        CHECK (ok && worst < 4.0f, "random settings: finite=%d peak=%.2f", (int) ok, worst);
    }

    std::printf ("\n%d checks, %d failed\n", total, fails);
    return fails ? 1 : 0;
}
