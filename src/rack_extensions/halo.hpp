// Extensions to the VCV Rack helper functions.
// Copyright 2020 Christian Kauten
//
// Author: Christian Kauten (arhythmetic.units@gmail.com)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//

#pragma once

#include <rack.hpp>

#include <cstddef>

// LED centers in panel pixels, relative to the top left of the Rogan P2 halo.
// The index follows the knob sweep from minimum to maximum.
static const std::size_t NUM_HALO_POINTS_ROGAN_P2 = 15;

inline rack::Vec halo_point_rogan_p2(const float& x, const float& y, const unsigned& i) {
    static constexpr struct { float x; float y; } points[NUM_HALO_POINTS_ROGAN_P2] = {
        {1.9,  38.7},
        {0,    30.9},
        {0.2,  23  },
        {2.5,  15.3},
        {7,    8.7 },
        {13,   3.7 },
        {20.4, 0.75},
        {28,   0   },
        {35.9, 1.1 },
        {43.2, 4.5 },
        {49.2, 9.8 },
        {53.6, 16.6},
        {55.8, 24.4},
        {55.6, 32.3},
        {53.1, 40  }
    };
    return rack::Vec(x + points[i].x, y + points[i].y);
}
