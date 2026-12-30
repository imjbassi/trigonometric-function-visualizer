// Maps trig curves onto a Canvas: axes, pi-based tick labels, curves, legend.
#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "parse.hpp"
#include "trig.hpp"

namespace trigviz {

struct PlotOptions {
  int width = 90;   // character cells
  int height = 28;  // character cells
  double xmin = -2 * kPi;
  double xmax = 2 * kPi;
  double ymax = 0; // 0 = pick automatically from the selected functions
  bool ascii = false;
  bool color = true;
  Transform transform;
};

// Returns a human-readable reason when opt cannot be rendered safely, or
// nullopt when it is valid. Called by RenderPlot (which throws
// std::invalid_argument on failure) and by the CLI before rendering.
inline std::optional<std::string> ValidatePlotOptions(const PlotOptions &opt) {
  if (opt.width <= 0 || opt.height <= 0)
    return "width and height must be positive";
  if (!std::isfinite(opt.xmin) || !std::isfinite(opt.xmax))
    return "xmin and xmax must be finite";
  if (!(opt.xmax > opt.xmin))
    return "xmax must be greater than xmin";
  const double xrange = opt.xmax - opt.xmin;
  if (!std::isfinite(xrange) || !(xrange > 0.0))
    return "x range is too large";
  if (!std::isfinite(opt.ymax) || opt.ymax < 0.0)
    return "ymax must be finite and non-negative (0 selects automatic scaling)";
  const Transform &t = opt.transform;
  if (!std::isfinite(t.amplitude) || !std::isfinite(t.frequency) ||
      !std::isfinite(t.phase) || !std::isfinite(t.offset))
    return "amplitude, frequency, phase and offset must be finite";
  return std::nullopt;
}

namespace detail {

constexpr int kAxisColor = 90; // dim gray

inline double AutoYMax(const std::vector<const TrigFunction *> &funcs,
                       const Transform &t) {
  bool unbounded = false;
  for (const auto *f : funcs)
    if (!f->bounded)
      unbounded = true;
  double a = std::fabs(t.amplitude);
  double d = std::fabs(t.offset);
  double ymax = unbounded ? 4.0 * std::max(1.0, a) + d : a + d + 0.5;
  return std::max(ymax, 1.0);
}

} // namespace detail

// Renders the plot (axes + curves) followed by a legend line per function.
inline std::string RenderPlot(const std::vector<const TrigFunction *> &funcs,
                              const PlotOptions &opt) {
  if (auto error = ValidatePlotOptions(opt))
    throw std::invalid_argument("RenderPlot: " + *error);
  for (const auto *f : funcs)
    if (f == nullptr)
      throw std::invalid_argument("RenderPlot: function list contains null");

  Canvas canvas(opt.width, opt.height);
  const int dotW = canvas.DotWidth();
  const int dotH = canvas.DotHeight();
  const double xrange = opt.xmax - opt.xmin;
  double ymax = opt.ymax > 0 ? opt.ymax
                             : detail::AutoYMax(funcs, opt.transform);
  if (!std::isfinite(ymax) || !(ymax > 0.0))
    throw std::invalid_argument(
        "RenderPlot: automatic y range is not finite; pass an explicit ymax");

  auto xToDot = [&](double x) {
    return static_cast<int>((x - opt.xmin) / xrange * dotW);
  };
  auto yToDot = [&](double y) {
    // Equivalent to (ymax - y) / (2 * ymax) * dotH, but avoids overflowing
    // 2 * ymax for very large (yet valid) y ranges.
    return static_cast<int>((1.0 - y / ymax) * 0.5 * dotH);
  };

  // Axes (weak text, so curves draw over them).
  const bool yAxisVisible = opt.xmin <= 0 && opt.xmax >= 0;
  const int yAxisCol = yAxisVisible
                           ? std::clamp(xToDot(0.0) / 2, 0, opt.width - 1)
                           : 0;
  const int xAxisRow = std::clamp(yToDot(0.0) / 4, 0, opt.height - 1);
  for (int row = 0; row < opt.height; ++row)
    canvas.SetText(yAxisCol, row, '|', false, detail::kAxisColor);
  for (int col = 0; col < opt.width; ++col)
    canvas.SetText(col, xAxisRow, '-', false, detail::kAxisColor);
  canvas.SetText(yAxisCol, xAxisRow, '+', false, detail::kAxisColor);

  // X ticks at multiples of pi/8 (doubling the step until <= 8 ticks fit).
  // Ticks are skipped when a bound is too large for its pi/8 multiple to
  // fit in an int (this also keeps the doubling below from overflowing).
  const bool ticksFit = std::fabs(opt.xmin) / (kPi / 8.0) < 1e9 &&
                        std::fabs(opt.xmax) / (kPi / 8.0) < 1e9;
  int stepEighths = 1;
  while (ticksFit && xrange / (stepEighths * kPi / 8.0) > 8.0)
    stepEighths *= 2;
  const double xstep = stepEighths * kPi / 8.0;
  const int labelRow = (xAxisRow + 1 < opt.height) ? xAxisRow + 1 : xAxisRow - 1;
  for (int n = ticksFit ? static_cast<int>(std::ceil(opt.xmin / xstep - 1e-9))
                        : 0;
       ticksFit && n <= static_cast<int>(std::floor(opt.xmax / xstep + 1e-9));
       ++n) {
    if (n == 0)
      continue;
    int col = std::clamp(xToDot(n * xstep) / 2, 0, opt.width - 1);
    canvas.SetText(col, xAxisRow, '+', false, detail::kAxisColor);
    std::string label = FormatPiFraction(n * stepEighths, 8, opt.ascii);
    int cols = static_cast<int>(Canvas::SplitGlyphs(label).size());
    int start = std::clamp(col - cols / 2, 0, std::max(0, opt.width - cols));
    canvas.SetLabel(start, labelRow, label, detail::kAxisColor);
  }

  // Y ticks at "nice" intervals, labeled beside the y-axis.
  const double ystep = NiceStep(ymax / 3.0);
  for (int n = static_cast<int>(std::ceil(-ymax / ystep));
       n <= static_cast<int>(std::floor(ymax / ystep)); ++n) {
    if (n == 0)
      continue;
    double y = n * ystep;
    int row = std::clamp(yToDot(y) / 4, 0, opt.height - 1);
    canvas.SetText(yAxisCol, row, '+', false, detail::kAxisColor);
    canvas.SetLabel(yAxisCol + 2, row, FormatNumber(y), detail::kAxisColor);
  }

  // Curves: one sample per dot column, connected vertically between
  // neighboring samples so curves read as lines rather than dotted points.
  for (const auto *f : funcs) {
    int prevRow = 0;
    double prevY = 0;
    bool prevValid = false;
    for (int dx = 0; dx < dotW; ++dx) {
      double x = opt.xmin + ((dx + 0.5) / dotW) * xrange;
      auto y = Evaluate(*f, x, opt.transform);
      bool valid = y.has_value() && std::fabs(*y) <= ymax;
      if (valid) {
        int dy = std::clamp(yToDot(*y), 0, dotH - 1);
        canvas.SetDot(dx, dy, f->color);
        // Bridge the vertical gap, but not across a jump discontinuity.
        if (prevValid && std::abs(dy - prevRow) > 1 &&
            std::fabs(*y - prevY) < ymax) {
          int lo = std::min(dy, prevRow), hi = std::max(dy, prevRow);
          for (int r = lo + 1; r < hi; ++r)
            canvas.SetDot(dx, r, f->color);
        }
        prevRow = dy;
        prevY = *y;
      }
      prevValid = valid;
    }
  }

  std::string out = canvas.Render(opt.color, opt.ascii);

  // Legend.
  out += '\n';
  for (const auto *f : funcs) {
    std::string swatch = opt.ascii ? "--" : "\xE2\x94\x80\xE2\x94\x80"; // ──
    out += "  ";
    if (opt.color)
      out += "\x1b[" + std::to_string(f->color) + "m";
    out += swatch + " " + f->name;
    if (opt.color)
      out += "\x1b[0m";
    out += "  (" + std::string(f->ratio) + ")\n";
  }
  return out;
}

} // namespace trigviz
