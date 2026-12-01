// license:GPLv3+

#include "core/stdafx.h"
#include "ui/live/ingameui/EmbeddedFit.h"
#include "doctest.h"

using namespace VPX::InGameUI::EmbeddedFit;

namespace
{

// Rails of a 1728 x 1084 playfield window, slanting outward going down
const Rails rails { { -0.2f, 560.f }, { 0.2f, 1168.f } };
constexpr float ar169 = 16.f / 9.f;

void CheckRect(const std::optional<Rect>& r, int x, int y, int w, int h, int tolerance = 0)
{
   REQUIRE(r.has_value());
   CHECK(abs(r->x - x) <= tolerance);
   CHECK(abs(r->y - y) <= tolerance);
   CHECK(abs(r->w - w) <= tolerance);
   CHECK(abs(r->h - h) <= tolerance);
}

// RGBA8 image of the table between the given rails (the ones above by default), at s pixels per logical unit: a 20 unit empty
// band at the top and a few 20 x 20 unit dark holes inside the playfield
vector<uint8_t> MakeMask(int s, const Rails& r = rails)
{
   const int w = 1728 * s, h = 1084 * s;
   vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4, 0);
   const auto isHole = [s](int x, int y)
   {
      const int holes[3][2] = { { 650, 100 }, { 750, 400 }, { 1050, 300 } };
      for (const auto& hole : holes)
         if (x >= hole[0] * s && x < (hole[0] + 20) * s && y >= hole[1] * s && y < (hole[1] + 20) * s)
            return true;
      return false;
   };
   for (int y = 20 * s; y < h; y++)
   {
      const float yl = static_cast<float>(y) / static_cast<float>(s);
      const float xl = (r.left.slope * yl + r.left.offset) * static_cast<float>(s);
      const float xr = (r.right.slope * yl + r.right.offset) * static_cast<float>(s);
      for (int x = 0; x < w; x++)
         if (static_cast<float>(x) >= xl && static_cast<float>(x) <= xr && !isHole(x, y))
         {
            uint8_t* p = &rgba[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = p[1] = p[2] = 200;
            p[3] = 255;
         }
   }
   return rgba;
}

void CheckRails(const std::optional<Rails>& found)
{
   REQUIRE(found.has_value());
   CHECK(abs(found->left.slope - rails.left.slope) < 0.01f);
   CHECK(abs(found->left.offset - rails.left.offset) < 1.f);
   CHECK(abs(found->right.slope - rails.right.slope) < 0.01f);
   CHECK(abs(found->right.offset - rails.right.offset) < 1.f);
}

}

TEST_CASE("Embedded fit beside rail")
{
   SUBCASE("top corners with margin")
   {
      CheckRect(FitBesideRail(rails, Corner::TopLeft, ar169, 8, 1728, 1084, 0), 8, 8, 487, 274);
      CheckRect(FitBesideRail(rails, Corner::TopRight, ar169, 8, 1728, 1084, 0), 1233, 8, 487, 274);
   }

   SUBCASE("no margin")
   {
      CheckRect(FitBesideRail(rails, Corner::TopLeft, ar169, 0, 1728, 1084, 0), 0, 0, 503, 283);
      CheckRect(FitBesideRail(rails, Corner::TopRight, ar169, 0, 1728, 1084, 0), 1225, 0, 503, 283);
   }

   SUBCASE("inward slanting rail binds at the top corner")
   {
      const Rails inward { { 0.1f, 500.f }, { -0.1f, 1228.f } };
      CheckRect(FitBesideRail(inward, Corner::TopLeft, ar169, 8, 1728, 1084, 0), 8, 8, 484, 272);
      CheckRect(FitBesideRail(inward, Corner::TopRight, ar169, 8, 1728, 1084, 0), 1236, 8, 484, 272);
   }

   SUBCASE("no room beside the rail")
   {
      const Rails edge { { 0.f, 16.f }, { 0.f, 1712.f } };
      CHECK_FALSE(FitBesideRail(edge, Corner::TopLeft, ar169, 8, 1728, 1084, 0).has_value());
      CHECK_FALSE(FitBesideRail(edge, Corner::TopRight, ar169, 8, 1728, 1084, 0).has_value());
   }

   SUBCASE("window under the minimum size")
   {
      const Rails justEnough { { 0.f, 177.8f }, { 0.f, 1550.f } };
      const Rails tooSmall { { 0.f, 175.f }, { 0.f, 1553.f } };
      CheckRect(FitBesideRail(justEnough, Corner::TopLeft, ar169, 0, 1728, 1084, 0), 0, 0, 177, 100);
      CHECK_FALSE(FitBesideRail(tooSmall, Corner::TopLeft, ar169, 0, 1728, 1084, 0).has_value());
      CHECK_FALSE(FitBesideRail(tooSmall, Corner::TopRight, ar169, 0, 1728, 1084, 0).has_value());
   }
   SUBCASE("rail on the window edge leaves a window too small to keep")
   {
      // Big Guns right rail: the table edge was not found, the rail runs along the window edge
      const Rails edge { { 0.506f, -150.f }, { 0.024f, 1719.7f } };
      CHECK_FALSE(FitBesideRail(edge, Corner::TopRight, ar169, 0, 1728, 1084, 0).has_value());
      CHECK_FALSE(FitBesideRail(edge, Corner::TopLeft, ar169, 0, 1728, 1084, 0).has_value());
   }
   SUBCASE("clamped to the window height and width")
   {
      const Rails wide { { 0.f, 1000.f }, { 0.f, 1100.f } };
      CheckRect(FitBesideRail(wide, Corner::TopLeft, ar169, 8, 1728, 300, 0), 8, 8, 504, 284);
      CheckRect(FitBesideRail(wide, Corner::TopLeft, 2.f, 8, 400, 2000, 0), 8, 8, 384, 192);
   }

   SUBCASE("quarter turned table")
   {
      // The 1728 x 1084 player view in a 1084 x 1728 window turned 90 degrees clockwise: player top left is the window top right
      CheckRect(FitBesideRail(rails, Corner::TopLeft, ar169, 8, 1084, 1728, 90), 802, 8, 274, 487);
   }
}

TEST_CASE("Embedded fit find rails")
{
   SUBCASE("Retina scale")
   {
      const vector<uint8_t> mask = MakeMask(2);
      const std::optional<Rails> found = FindRails(mask.data(), 1728 * 2, 1084 * 2, 1728, 1084, 0);
      CheckRails(found);
      REQUIRE(found.has_value());
      CheckRect(FitBesideRail(*found, Corner::TopLeft, ar169, 8, 1728, 1084, 0), 8, 8, 487, 274, 1);
      CheckRect(FitBesideRail(*found, Corner::TopRight, ar169, 8, 1728, 1084, 0), 1233, 8, 487, 274, 1);
   }

   SUBCASE("unit scale")
   {
      const vector<uint8_t> mask = MakeMask(1);
      CheckRails(FindRails(mask.data(), 1728, 1084, 1728, 1084, 0));
   }

   SUBCASE("no table")
   {
      const vector<uint8_t> black(static_cast<size_t>(1728) * 1084 * 4, 0);
      CHECK_FALSE(FindRails(black.data(), 1728, 1084, 1728, 1084, 0).has_value());
   }
   SUBCASE("extra models reaching the window sides")
   {
      // Big Guns: castle walls beside the cabinet fill the image out to the window edges
      const Rails walls { { 0.506f, -150.f }, { 0.024f, 1720.f } };
      const vector<uint8_t> mask = MakeMask(1, walls);
      CHECK_FALSE(FindRails(mask.data(), 1728, 1084, 1728, 1084, 0).has_value());
   }
}
TEST_CASE("Embedded fit usable rails")
{
   SUBCASE("table seen in perspective")
   {
      CHECK(AreRailsUsable(rails, 1728, 1084, 0));
      CHECK(AreRailsUsable({ { -0.5f, 487.f }, { 0.5f, 1060.f } }, 1728, 1084, 0));
      CHECK(AreRailsUsable({ { 0.f, 400.f }, { 0.f, 1300.f } }, 1728, 1084, 0)); // Straight sides
   }
   SUBCASE("slightly inward slanting rails are kept")
   {
      CHECK(AreRailsUsable({ { 0.1f, 500.f }, { -0.1f, 1228.f } }, 1728, 1084, 0));
      CHECK(AreRailsUsable({ { -0.372f, 486.f }, { -0.236f, 1326.f } }, 1728, 1084, 0)); // Alive (Brunswick 1978)
   }
   SUBCASE("steeply inward slanting rails")
   {
      CHECK_FALSE(AreRailsUsable({ { 0.3f, 300.f }, { -0.1f, 1300.f } }, 1728, 1084, 0));
      CHECK_FALSE(AreRailsUsable({ { -0.1f, 500.f }, { -0.3f, 1400.f } }, 1728, 1084, 0));
   }
   SUBCASE("rails on the window edges")
   {
      CHECK_FALSE(AreRailsUsable({ { 0.f, 16.f }, { 0.f, 1200.f } }, 1728, 1084, 0)); // Left
      CHECK_FALSE(AreRailsUsable({ { 0.f, 500.f }, { 0.f, 1712.f } }, 1728, 1084, 0)); // Right
      CHECK_FALSE(AreRailsUsable({ { 0.2f, -150.f }, { 0.024f, 1719.7f } }, 1728, 1084, 0)); // Big Guns, left outside at the top
      CHECK(AreRailsUsable({ { 0.f, 17.f }, { 0.f, 1710.f } }, 1728, 1084, 0));
   }
   SUBCASE("rails reaching the window edge only below the top")
   {
      CHECK_FALSE(AreRailsUsable({ { 0.f, 300.f }, { 0.8f, 1300.f } }, 1728, 1084, 0)); // 1733 at mid height
      CHECK(AreRailsUsable({ { 0.f, 300.f }, { 0.3f, 1300.f } }, 1728, 1084, 0));
   }
   SUBCASE("crossing rails")
   {
      CHECK_FALSE(AreRailsUsable({ { 0.f, 900.f }, { 0.f, 800.f } }, 1728, 1084, 0));
      CHECK_FALSE(AreRailsUsable({ { 0.25f, 530.f }, { 0.f, 650.f } }, 1728, 1084, 0)); // Left passes the right rail at mid height only
   }
   SUBCASE("quarter turned window")
   {
      // A 1084 x 1728 window turned 90 degrees is 1728 x 1084 in player space, the right rail below is at 1571 at mid height (542)
      const Rails turned { { -0.2f, 300.f }, { 0.5f, 1300.f } };
      CHECK(AreRailsUsable(turned, 1084, 1728, 90));
      CHECK_FALSE(AreRailsUsable(turned, 1084, 1728, 0));
   }
}

TEST_CASE("Embedded fit table footprint")
{
   // Zodiac (Williams 1971) table rect and part boxes
   const auto inFootprint = [](const Matrix3D& m, const Vertex3Ds& boxMin, const Vertex3Ds& boxMax)
   { return IsInTableFootprint(m, boxMin, boxMax, 0.f, 0.f, 945.f, 1598.f); };
   const Matrix3D identity = Matrix3D::MatrixIdentity();

   SUBCASE("cabinet parts are kept")
   {
      CHECK(inFootprint(identity, Vertex3Ds(-191.f, -360.f, 267.f), Vertex3Ds(1132.f, 202.f, 1473.f))); // head
      CHECK(inFootprint(identity, Vertex3Ds(231.f, -1013.f, 1174.f), Vertex3Ds(256.f, -872.f, 1315.f))); // backglass reel
   }

   SUBCASE("room parts are left out")
   {
      CHECK_FALSE(inFootprint(identity, Vertex3Ds(-4403.f, -2234.f, -1977.f), Vertex3Ds(5347.f, 6587.f, -1426.f))); // floor
      CHECK_FALSE(inFootprint(identity, Vertex3Ds(2457.f, 725.f, 207.f), Vertex3Ds(3073.f, 1437.f, 1449.f))); // wall poster
   }

   SUBCASE("height is ignored")
   {
      CHECK(inFootprint(identity, Vertex3Ds(0.f, 0.f, -5000.f), Vertex3Ds(945.f, 1598.f, 5000.f)));
   }

   SUBCASE("box is transformed to playfield space")
   {
      const Vertex3Ds boxMin(0.f, 0.f, 0.f), boxMax(2500.f, 20.f, 10.f);
      CHECK_FALSE(inFootprint(Matrix3D::MatrixTranslate(472.f, 0.f, 0.f), boxMin, boxMax));
      CHECK(inFootprint(Matrix3D::MatrixRotateZ(ANGTORAD(90.f)) * Matrix3D::MatrixTranslate(472.f, 0.f, 0.f), boxMin, boxMax));
   }

   SUBCASE("empty box is kept")
   {
      CHECK(inFootprint(identity, Vertex3Ds(FLT_MAX, FLT_MAX, FLT_MAX), Vertex3Ds(-FLT_MAX, -FLT_MAX, -FLT_MAX)));
   }
}
