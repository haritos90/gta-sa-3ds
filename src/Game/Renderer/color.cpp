#include "color.h"

// libGTASA's DWARF names the parameters red/green/blue/alpha, after the members
// they set, and its rows put each store at the `=` of `this->red = red;`
// (columns 12/14/13/14 after one tab): the members are reached through
// `this->`.
CRGBA::CRGBA(UInt8 red, UInt8 green, UInt8 blue, UInt8 alpha) {
  this->red = red;
  this->green = green;
  this->blue = blue;
  this->alpha = alpha;
}
