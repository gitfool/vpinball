// license:GPLv3+

#pragma once

#include "math/matrix.h"

// Pure geometry of the "Fit beside table" action of the embedded Backglass and ScoreView display settings: find the table rails
// in an image of the table alone, then fit a corner anchored window of a given aspect ratio in the free area beside them.
// Player space is the playfield window as seen by the player (the table may be turned in the window by quarter turns).
namespace VPX::InGameUI::EmbeddedFit
{

enum class Corner
{
   TopLeft = 0,
   TopRight = 1
}; // As seen by the player

struct Line
{
   float slope = 0.f, offset = 0.f;
}; // x = slope * y + offset, in player space, in logical units

struct Rails
{
   Line left, right;
};

struct Rect
{
   int x = 0, y = 0, w = 0, h = 0;
};

// rgba: RGBA8 rows, top row first, pixelW x pixelH being the playfield window in pixels; a pixel is part of the table when max(r,g,b) > 6.
// containerW/H: playfield window logical size; rotation: clockwise degrees (0/90/180/270) of the table in the window.
std::optional<Rails> FindRails(const uint8_t* rgba, int pixelW, int pixelH, int containerW, int containerH, int rotation);

// Whether rails found in an image can be the sides of the table: they must stay clear of the window sides (a rail on the window edge
// means the table edge was not found, for instance extra models around the table reaching the edge), not cross, and not close in
// steeply going down. FindRails returns no rails when this is false.
bool AreRailsUsable(const Rails& rails, int containerW, int containerH, int rotation);
// aspect: width / height as seen by the player; margin: kept from the window edges and from the rail, in logical units.
// Returns the rect in playfield window logical units, or nullopt when there is no room beside the rail (or only for a window under 100 units high).
std::optional<Rect> FitBesideRail(const Rails& rails, Corner corner, float aspect, int margin, int containerW, int containerH, int rotation);

// Whether a part belongs to the table image the rails are found in: its box, transformed to playfield space by toPlayfield and seen
// from above (height ignored), fits in the playfield rect (left, top, right, bottom) grown by 0.75 of the table width and length.
// Cabinet parts (head, legs, backglass reels) measured within 0.63 of the table size, room parts (walls, floor, posters) from
// about 1.05. An empty box is kept.
bool IsInTableFootprint(const Matrix3D& toPlayfield, const Vertex3Ds& boxMin, const Vertex3Ds& boxMax, float left, float top, float right, float bottom);

}
