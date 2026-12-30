// Unit tests for the visualizer's parsing, evaluation, and rendering.
// Plain assert-style checks; the process exits nonzero on any failure.

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

#include "../src/canvas.hpp"
#include "../src/parse.hpp"
#include "../src/plotter.hpp"
#include "../src/trig.hpp"

namespace {

int failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " << #cond     \
                << '\n';                                                       \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

bool Near(double a, double b, double eps = 1e-9) {
  return std::fabs(a - b) < eps;
}

using namespace trigviz;

void TestParseAngle() {
  CHECK(Near(*ParseAngle("1.5"), 1.5));
  CHECK(Near(*ParseAngle("-2"), -2.0));
  CHECK(Near(*ParseAngle("pi"), kPi));
  CHECK(Near(*ParseAngle("-pi"), -kPi));
  CHECK(Near(*ParseAngle("2pi"), 2 * kPi));
  CHECK(Near(*ParseAngle("-pi/2"), -kPi / 2));
  CHECK(Near(*ParseAngle("3pi/4"), 3 * kPi / 4));
  CHECK(Near(*ParseAngle("0.5pi"), kPi / 2));
  CHECK(Near(*ParseAngle("2*pi"), 2 * kPi));
  CHECK(Near(*ParseAngle(" PI / 2 "), kPi / 2));
  CHECK(Near(*ParseAngle("\xCF\x80"), kPi)); // UTF-8 pi
  CHECK(!ParseAngle(""));
  CHECK(!ParseAngle("garbage"));
  CHECK(!ParseAngle("pi/0"));
  CHECK(!ParseAngle("1.5x"));
  CHECK(!ParseAngle("-"));
  CHECK(Near(*ParseAngle("1e3"), 1000.0));

  // Non-finite literals and expressions must be rejected by the parser itself
  // (std::stod accepts "nan"/"inf", and overflow must not produce inf/NaN).
  CHECK(!ParseAngle("nan"));
  CHECK(!ParseAngle("NaN"));
  CHECK(!ParseAngle("inf"));
  CHECK(!ParseAngle("-inf"));
  CHECK(!ParseAngle("infinity"));
  CHECK(!ParseAngle("1e999"));
  CHECK(!ParseAngle("-1e999"));
  CHECK(!ParseAngle("nanpi"));
  CHECK(!ParseAngle("infpi"));
  CHECK(!ParseAngle("pi/nan"));
  CHECK(!ParseAngle("pi/inf"));
}

void TestFormatPiFraction() {
  CHECK(FormatPiFraction(0, 8, true) == "0");
  CHECK(FormatPiFraction(8, 8, true) == "pi");
  CHECK(FormatPiFraction(-8, 8, true) == "-pi");
  CHECK(FormatPiFraction(4, 8, true) == "pi/2");
  CHECK(FormatPiFraction(-4, 8, true) == "-pi/2");
  CHECK(FormatPiFraction(12, 8, true) == "3pi/2");
  CHECK(FormatPiFraction(16, 8, true) == "2pi");
  CHECK(FormatPiFraction(2, 8, true) == "pi/4");
  CHECK(FormatPiFraction(6, 8, true) == "3pi/4");
  CHECK(FormatPiFraction(8, 8, false) == "\xCF\x80");
}

void TestNiceStep() {
  CHECK(Near(NiceStep(0.9), 1.0));
  CHECK(Near(NiceStep(1.0), 1.0));
  CHECK(Near(NiceStep(1.4), 2.0));
  CHECK(Near(NiceStep(2.2), 2.5));
  CHECK(Near(NiceStep(3.0), 5.0));
  CHECK(Near(NiceStep(7.0), 10.0));
  CHECK(Near(NiceStep(0.3), 0.5));

  // Degenerate/extreme targets must still yield a positive finite step.
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  CHECK(NiceStep(0.0) == 1.0);
  CHECK(NiceStep(-5.0) == 1.0);
  CHECK(NiceStep(nan) == 1.0);
  CHECK(NiceStep(inf) == 1.0);
  CHECK(std::isfinite(NiceStep(1e-320)) && NiceStep(1e-320) > 0.0);
  CHECK(std::isfinite(NiceStep(1e308)) && NiceStep(1e308) > 0.0);
}

void TestLookup() {
  CHECK(FindByKey('s') && std::string(FindByKey('s')->name) == "sine");
  CHECK(FindByKey('T') && std::string(FindByKey('T')->name) == "cotangent");
  CHECK(FindByKey('x') == nullptr);
  CHECK(FindByName("sin") == FindByKey('s'));
  CHECK(FindByName("COSINE") == FindByKey('c'));
  CHECK(FindByName("cot") == FindByKey('T'));
  CHECK(FindByName("nope") == nullptr);
}

void TestEvaluate() {
  const TrigFunction &sine = *FindByKey('s');
  const TrigFunction &tangent = *FindByKey('t');
  const TrigFunction &cosecant = *FindByKey('C');
  const TrigFunction &secant = *FindByKey('S');

  CHECK(Near(*Evaluate(sine, kPi / 2), 1.0));
  CHECK(Near(*Evaluate(tangent, kPi / 4), 1.0, 1e-6));
  CHECK(Near(*Evaluate(secant, 0.0), 1.0));
  CHECK(!Evaluate(tangent, kPi / 2));  // asymptote
  CHECK(!Evaluate(cosecant, 0.0));     // asymptote
  CHECK(!Evaluate(cosecant, kPi));     // asymptote

  Transform t;
  t.amplitude = 2.0;
  t.offset = 1.0;
  CHECK(Near(*Evaluate(sine, kPi / 2, t), 3.0)); // 2*sin(pi/2) + 1

  Transform freq;
  freq.frequency = 2.0;
  CHECK(Near(*Evaluate(sine, kPi / 4, freq), 1.0)); // sin(2 * pi/4)

  Transform phase;
  phase.phase = kPi / 2;
  CHECK(Near(*Evaluate(sine, 0.0, phase), 1.0)); // sin(0 + pi/2)

  // The asymptote check applies to the transformed argument.
  Transform shiftIntoAsymptote;
  shiftIntoAsymptote.phase = kPi / 2;
  CHECK(!Evaluate(tangent, 0.0, shiftIntoAsymptote));

  // Non-finite inputs, transform parameters and overflowing results are
  // rejected rather than propagated into the renderer.
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  CHECK(!Evaluate(sine, nan));
  CHECK(!Evaluate(sine, inf));
  CHECK(!Evaluate(sine, -inf));
  CHECK(!Evaluate(tangent, nan));
  Transform bad;
  bad.amplitude = nan;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.amplitude = inf;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.frequency = inf;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.frequency = nan;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.phase = nan;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.phase = -inf;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.offset = nan;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.offset = inf;
  CHECK(!Evaluate(sine, 1.0, bad));
  bad = Transform{};
  bad.amplitude = 1e308;
  bad.offset = 1e308;
  CHECK(!Evaluate(sine, kPi / 2, bad)); // 1e308 + 1e308 overflows to inf
  // Huge x with a frequency that overflows the argument is also skipped.
  bad = Transform{};
  bad.frequency = 1e308;
  CHECK(!Evaluate(sine, 1e308, bad));
}

void TestCanvas() {
  {
    Canvas c(1, 1);
    c.SetDot(0, 0, -1);
    CHECK(c.Render(false, false) == "\xE2\xA0\x81\n"); // U+2801
  }
  {
    Canvas c(1, 1);
    for (int dx = 0; dx < 2; ++dx)
      for (int dy = 0; dy < 4; ++dy)
        c.SetDot(dx, dy, -1);
    CHECK(c.Render(false, false) == "\xE2\xA3\xBF\n"); // U+28FF, full cell
  }
  {
    Canvas c(1, 1);
    c.SetDot(0, 0, -1); // top dot only
    CHECK(c.Render(false, true) == "'\n");
    c.SetDot(0, 3, -1); // plus a bottom dot
    CHECK(c.Render(false, true) == ":\n");
  }
  {
    // Strong text (labels) wins over dots; weak text (axes) loses.
    Canvas c(2, 1);
    c.SetDot(0, 0, -1);
    c.SetText(0, 0, 'X', true);
    c.SetDot(2, 0, -1);
    c.SetText(1, 0, '|', false);
    std::string r = c.Render(false, false);
    CHECK(r[0] == 'X');
    CHECK(r.substr(1, 3) == "\xE2\xA0\x81");
  }
  {
    // Out-of-bounds writes are ignored rather than crashing.
    Canvas c(2, 2);
    c.SetDot(-1, 0, -1);
    c.SetDot(100, 100, -1);
    c.SetText(-5, 0, 'x', true);
    c.SetText(0, 99, 'x', true);
    CHECK(c.Render(false, false) == "\n\n");
  }
  {
    // Non-positive sizes are rejected instead of wrapping to a huge size_t.
    int threw = 0;
    try {
      Canvas c(0, 1);
      (void)c;
    } catch (const std::invalid_argument &) {
      ++threw;
    }
    try {
      Canvas c(-4, 2);
      (void)c;
    } catch (const std::invalid_argument &) {
      ++threw;
    }
    try {
      Canvas c(2, 0);
      (void)c;
    } catch (const std::invalid_argument &) {
      ++threw;
    }
    try {
      Canvas c(2, -3);
      (void)c;
    } catch (const std::invalid_argument &) {
      ++threw;
    }
    CHECK(threw == 4);
  }
  {
    // An impossibly large (but representable) size overflows the allocator
    // safely with an exception rather than allocating/corrupting memory.
    bool threw = false;
    try {
      Canvas c(std::numeric_limits<int>::max(), std::numeric_limits<int>::max());
      (void)c;
    } catch (const std::exception &) {
      threw = true;
    }
    CHECK(threw);
  }
}

bool ThrowsInvalidPlot(const PlotOptions &opt,
                       const std::vector<const TrigFunction *> &funcs) {
  try {
    (void)RenderPlot(funcs, opt);
  } catch (const std::invalid_argument &) {
    return true;
  }
  return false;
}

void TestValidation() {
  const std::vector<const TrigFunction *> sine = {FindByKey('s')};
  const std::vector<const TrigFunction *> tangent = {FindByKey('t')};
  PlotOptions base;
  base.width = 60;
  base.height = 20;
  base.color = false;

  // The baseline must be valid.
  CHECK(!ThrowsInvalidPlot(base, sine));
  CHECK(!ThrowsInvalidPlot(base, tangent));

  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  PlotOptions o;

  o = base;
  o.width = 0;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.width = -10;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.height = 0;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.height = -1;
  CHECK(ThrowsInvalidPlot(o, sine));

  o = base;
  o.xmin = nan;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.xmax = inf;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.xmin = -inf;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.xmin = 2.0;
  o.xmax = 2.0;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.xmin = 3.0;
  o.xmax = 2.0;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.xmin = -1e308;
  o.xmax = 1e308; // xmax - xmin overflows to inf
  CHECK(ThrowsInvalidPlot(o, sine));

  o = base;
  o.ymax = -1.0;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.ymax = nan;
  CHECK(ThrowsInvalidPlot(o, sine));
  o = base;
  o.ymax = inf;
  CHECK(ThrowsInvalidPlot(o, sine));

  Transform bad;
  bad.amplitude = nan;
  o = base;
  o.transform = bad;
  CHECK(ThrowsInvalidPlot(o, sine));
  bad = Transform{};
  bad.frequency = inf;
  o = base;
  o.transform = bad;
  CHECK(ThrowsInvalidPlot(o, sine));
  bad = Transform{};
  bad.phase = -inf;
  o = base;
  o.transform = bad;
  CHECK(ThrowsInvalidPlot(o, sine));
  bad = Transform{};
  bad.offset = nan;
  o = base;
  o.transform = bad;
  CHECK(ThrowsInvalidPlot(o, sine));

  // A null function entry is rejected rather than dereferenced.
  CHECK(ThrowsInvalidPlot(base, {nullptr}));

  // 4 * amplitude overflows only once the automatic (unbounded) y range is
  // computed, so this is caught inside RenderPlot.
  o = base;
  o.transform.amplitude = 1e308;
  CHECK(!ThrowsInvalidPlot(o, sine)); // bounded: ymax = 1e308 + 0.5 is finite
  CHECK(ThrowsInvalidPlot(o, tangent)); // unbounded: 4 * 1e308 overflows

  // Extreme but valid ranges render without producing inf/NaN labels or
  // crashing; small canvases clip labels safely.
  PlotOptions big = base;
  big.ymax = 1e308;
  std::string bigPlot = RenderPlot(sine, big);
  CHECK(bigPlot.find("sine") != std::string::npos);
  CHECK(bigPlot.find("nan") == std::string::npos);
  CHECK(bigPlot.find("inf") == std::string::npos);

  PlotOptions tiny = base;
  tiny.ymax = 1e-300;
  std::string tinyPlot = RenderPlot(sine, tiny);
  CHECK(tinyPlot.find("sine") != std::string::npos);
  CHECK(tinyPlot.find("nan") == std::string::npos);
  CHECK(tinyPlot.find("inf") == std::string::npos);

  PlotOptions wide = base;
  wide.xmin = -1e300;
  wide.xmax = 1e300;
  std::string widePlot = RenderPlot(sine, wide);
  CHECK(widePlot.find("sine") != std::string::npos);

  PlotOptions small = base;
  small.width = 1;
  small.height = 1;
  CHECK(RenderPlot(sine, small).find("sine") != std::string::npos);
  small.width = 2;
  small.height = 2;
  CHECK(RenderPlot(sine, small).find("sine") != std::string::npos);
  small.width = 3;
  small.height = 3;
  CHECK(RenderPlot(sine, small).find("sine") != std::string::npos);
}

void TestRenderPlot() {
  PlotOptions opt;
  opt.width = 60;
  opt.height = 20;
  opt.color = false;

  // A sine plot contains curve cells and pi-based labels.
  std::string plot = RenderPlot({FindByKey('s')}, opt);
  CHECK(plot.find("\xCF\x80") != std::string::npos);  // pi label
  CHECK(plot.find("sine") != std::string::npos);      // legend
  CHECK(plot.find("\xE2") != std::string::npos);      // some Braille cell

  // ASCII mode emits no multi-byte characters at all.
  opt.ascii = true;
  std::string asciiPlot = RenderPlot({FindByKey('t')}, opt);
  for (char ch : asciiPlot)
    CHECK(static_cast<unsigned char>(ch) < 0x80);
  CHECK(asciiPlot.find("pi") != std::string::npos);
  CHECK(asciiPlot.find("tangent") != std::string::npos);

  // Color mode wraps curves in ANSI escapes.
  opt.ascii = false;
  opt.color = true;
  std::string colorPlot = RenderPlot({FindByKey('c')}, opt);
  CHECK(colorPlot.find("\x1b[95m") != std::string::npos);
  CHECK(colorPlot.find("\x1b[0m") != std::string::npos);
}

} // namespace

int main() {
  TestParseAngle();
  TestFormatPiFraction();
  TestNiceStep();
  TestLookup();
  TestEvaluate();
  TestCanvas();
  TestRenderPlot();
  TestValidation();

  if (failures == 0) {
    std::cout << "All tests passed.\n";
    return 0;
  }
  std::cerr << failures << " check(s) failed.\n";
  return 1;
}
