// license:GPLv3+

#include "core/stdafx.h"
#include "EmbeddedFit.h"

namespace VPX::InGameUI::EmbeddedFit
{

static constexpr int backgroundLevel = 6;
static constexpr float footprintMargin = 0.75f;
static constexpr float maxInwardSlope = 0.25f; // Rails closing in faster than this going down are not the sides of a table seen in perspective
static constexpr float railEdgeTolerance = 16.f; // A rail this close to the window side means the table edge was not found on that side
static constexpr float minFitHeight = 100.f; // Smaller windows are of no use, they come from rails with almost no room beside them

// Least squares fit of x = a * y + b over the kept samples, dropping the ones lying inward of the line (dark areas inside the
// playfield stop the edge walk early, so bad samples are biased inward, never outward) until the kept set is stable
static std::optional<Line> FitRail(const vector<float>& ys, const vector<float>& xs, float outward, float tolerance)
{
   vector<bool> keep(ys.size(), true);
   Line line;
   for (int iter = 0; iter < 20; iter++)
   {
      double n = 0., sy = 0., sx = 0., syy = 0., syx = 0.;
      for (size_t i = 0; i < ys.size(); i++)
         if (keep[i])
         {
            n += 1.;
            sy += ys[i];
            sx += xs[i];
            syy += static_cast<double>(ys[i]) * ys[i];
            syx += static_cast<double>(ys[i]) * xs[i];
         }
      const double det = n * syy - sy * sy;
      if (n < 8. || det == 0.)
         return std::nullopt;
      line.slope = static_cast<float>((n * syx - sy * sx) / det);
      line.offset = static_cast<float>((sx - line.slope * sy) / n);
      bool stable = true;
      for (size_t i = 0; i < ys.size(); i++)
      {
         const bool k = (line.slope * ys[i] + line.offset - xs[i]) * outward < tolerance;
         stable &= k == keep[i];
         keep[i] = k;
      }
      if (stable)
         break;
   }
   if (std::ranges::count(keep, true) < 8)
      return std::nullopt;
   return line;
}

std::optional<Rails> FindRails(const uint8_t* rgba, int pixelW, int pixelH, int containerW, int containerH, int rotation)
{
   const bool quarter = (rotation % 180) != 0;
   const int playerPixelW = quarter ? pixelH : pixelW;
   const int playerPixelH = quarter ? pixelW : pixelH;
   const int playerW = quarter ? containerH : containerW;
   if (rgba == nullptr || playerPixelW <= 0 || playerPixelH <= 0 || playerW <= 0)
      return std::nullopt;
   const float s = static_cast<float>(playerPixelW) / static_cast<float>(playerW);
   const int rowStep = max(1, static_cast<int>(lround(2.f * s)));
   const int k = 2 * static_cast<int>(lround(3.75f * s)) + 1; // Smoothing box width
   const int gap = max(1, static_cast<int>(lround(12.f * s))); // Run of background that ends the table

   const auto lumAt = [&](int px, int py)
   {
      int wx, wy;
      switch (rotation)
      {
      case 90: wx = pixelW - 1 - py; wy = px; break;
      case 180: wx = pixelW - 1 - px; wy = pixelH - 1 - py; break;
      case 270: wx = py; wy = pixelH - 1 - px; break;
      default: wx = px; wy = py; break;
      }
      const uint8_t* p = rgba + (static_cast<size_t>(wy) * pixelW + wx) * 4;
      return static_cast<int>(max(p[0], max(p[1], p[2])));
   };

   vector<int> lum(playerPixelW);
   vector<int> prefix(playerPixelW + 1);
   vector<float> ysL, xsL, ysR, xsR;
   for (int py = 0; py < playerPixelH / 2; py += rowStep)
   {
      for (int px = 0; px < playerPixelW; px++)
      {
         lum[px] = lumAt(px, py);
         prefix[px + 1] = prefix[px] + lum[px];
      }
      // Centred box mean, zero padded at the row ends
      const auto isFg = [&](int x) { return prefix[min(playerPixelW, x + k / 2 + 1)] - prefix[max(0, x - k / 2)] > backgroundLevel * k; };
      const auto walk = [&](int outward)
      {
         int last = -1, run = 0;
         for (int x = playerPixelW / 2; x >= 0 && x < playerPixelW; x += outward)
         {
            if (isFg(x))
            {
               last = x;
               run = 0;
            }
            else if (++run >= gap && last >= 0)
               break;
         }
         if (last < 0)
            return -1;
         // The smoothed mask bleeds up to k/2 pixels past the real edge: snap inward to the outermost table pixel
         for (int d = 0; d <= k / 2; d++)
         {
            const int x = last - outward * d;
            if (x >= 0 && x < playerPixelW && lum[x] > backgroundLevel)
               return x;
         }
         return last;
      };
      if (const int x = walk(-1); x >= 0)
      {
         ysL.push_back(static_cast<float>(py));
         xsL.push_back(static_cast<float>(x));
      }
      if (const int x = walk(1); x >= 0)
      {
         ysR.push_back(static_cast<float>(py));
         xsR.push_back(static_cast<float>(x));
      }
   }

   std::optional<Line> left = FitRail(ysL, xsL, -1.f, 3.f * s);
   std::optional<Line> right = FitRail(ysR, xsR, 1.f, 3.f * s);
   if (!left || !right)
      return std::nullopt;
   left->offset /= s;
   right->offset /= s;
   const Rails rails { *left, *right };
   if (!AreRailsUsable(rails, containerW, containerH, rotation))
      return std::nullopt;
   return rails;
}

bool AreRailsUsable(const Rails& rails, int containerW, int containerH, int rotation)
{
   const bool quarter = (rotation % 180) != 0;
   const float playerW = static_cast<float>(quarter ? containerH : containerW);
   const float playerH = static_cast<float>(quarter ? containerW : containerH);
   if (rails.left.slope > maxInwardSlope || rails.right.slope < -maxInwardSlope)
      return false;
   // FindRails samples the upper half of the window
   for (const float y : { 0.f, 0.5f * playerH })
   {
      const float l = rails.left.slope * y + rails.left.offset, r = rails.right.slope * y + rails.right.offset;
      if (l <= railEdgeTolerance || r >= playerW - railEdgeTolerance || l >= r)
         return false;
   }
   return true;
}

std::optional<Rect> FitBesideRail(const Rails& rails, Corner corner, float aspect, int margin, int containerW, int containerH, int rotation)
{
   const bool quarter = (rotation % 180) != 0;
   const float playerW = static_cast<float>(quarter ? containerH : containerW);
   const float playerH = static_cast<float>(quarter ? containerW : containerH);
   const float m = static_cast<float>(margin);
   // The box spans y = m to m + h. Rails slanting outward going down bind at the box inner bottom corner, otherwise at its inner top corner.
   float h;
   if (corner == Corner::TopLeft)
   {
      const float room = rails.left.slope * m + rails.left.offset - 2.f * m;
      if (room <= 0.f)
         return std::nullopt;
      h = room / (aspect + max(0.f, -rails.left.slope));
   }
   else
   {
      const float room = playerW - 2.f * m - (rails.right.slope * m + rails.right.offset);
      if (room <= 0.f)
         return std::nullopt;
      h = room / (aspect + max(0.f, rails.right.slope));
   }
   h = min(h, playerH - 2.f * m);
   h = min(h, (playerW - 2.f * m) / aspect);
   const float w = floorf(aspect * h);
   h = floorf(h);
   if (w < 1.f || h < minFitHeight)
      return std::nullopt;
   const float x = corner == Corner::TopLeft ? m : playerW - m - w;
   const float y = m;

   // Back from player space to window space
   const float wndW = static_cast<float>(containerW), wndH = static_cast<float>(containerH);
   const auto toWindow = [&](float u, float v) -> Vertex2D
   {
      switch (rotation)
      {
      case 90: return { wndW - v, u };
      case 180: return { wndW - u, wndH - v };
      case 270: return { v, wndH - u };
      default: return { u, v };
      }
   };
   const Vertex2D a = toWindow(x, y), b = toWindow(x + w, y + h);
   const int x0 = static_cast<int>(lroundf(min(a.x, b.x))), y0 = static_cast<int>(lroundf(min(a.y, b.y)));
   const int x1 = static_cast<int>(lroundf(max(a.x, b.x))), y1 = static_cast<int>(lroundf(max(a.y, b.y)));
   return Rect { x0, y0, x1 - x0, y1 - y0 };
}

bool IsInTableFootprint(const Matrix3D& toPlayfield, const Vertex3Ds& boxMin, const Vertex3Ds& boxMax, float left, float top, float right, float bottom)
{
   if (!(boxMin.x <= boxMax.x && boxMin.y <= boxMax.y && boxMin.z <= boxMax.z))
      return true;
   const float mx = footprintMargin * (right - left), my = footprintMargin * (bottom - top);
   for (int i = 0; i < 8; i++)
   {
      const Vertex3Ds corner((i & 1) ? boxMax.x : boxMin.x, (i & 2) ? boxMax.y : boxMin.y, (i & 4) ? boxMax.z : boxMin.z);
      const Vertex3Ds p = toPlayfield.MultiplyVectorNoPerspective(corner);
      if (p.x < left - mx || p.x > right + mx || p.y < top - my || p.y > bottom + my)
         return false;
   }
   return true;
}

}
