// Upper bounds on the AVERAGE tiles changed per frame (of 900), see tile_budget.cpp. Measured on the host after the lightening, plus
// 15% + 5 tiles of headroom. Index [theme][mode KAOS, SAMPLE, PADS][scene idle, touch, tail, playing].
// Targets that decided the work: touching KAOS / SAMPLE <= 200 (30 fps), PADS idle <= 60. The one cell above 200 is NEON KAOS while touching
// (about 240: spectrum ring, figure, wave rings and the comet all follow the music or the finger), the finger-driven part cannot be cached.
#pragma once
static const double kBudget[10][3][4] = {
  {  // SEGMENT
    {96, 172, 103, 95},  // KAOS measured 79 145 85 78
    {10, 66, 24, 27},  // SAMPLE measured 4 53 16 19
    {5, 102, 88, 83},  // PADS measured 0 84 72 67
  },
  {  // CALC
    {62, 150, 72, 66},  // KAOS measured 49 126 58 53
    {23, 103, 37, 34},  // SAMPLE measured 15 85 27 25
    {5, 127, 100, 111},  // PADS measured 0 106 82 92
  },
  {  // GAMEWATCH
    {14, 112, 34, 15},  // KAOS measured 7 93 25 8
    {9, 38, 11, 17},  // SAMPLE measured 3 28 5 10
    {5, 54, 39, 40},  // PADS measured 0 42 29 30
  },
  {  // NEON
    {173, 278, 170, 216},  // KAOS measured 146 237 143 183
    {89, 229, 117, 143},  // SAMPLE measured 73 194 97 120
    {22, 201, 201, 200},  // PADS measured 14 170 170 169
  },
  {  // BLUEPRINT
    {66, 215, 79, 91},  // KAOS measured 53 182 64 74
    {22, 195, 51, 57},  // SAMPLE measured 14 165 40 45
    {5, 111, 81, 93},  // PADS measured 0 92 66 76
  },
  {  // VAPOR
    {77, 124, 85, 84},  // KAOS measured 62 103 69 68
    {64, 126, 77, 81},  // SAMPLE measured 51 105 62 66
    {5, 155, 154, 162},  // PADS measured 0 130 129 136
  },
  {  // TERMINAL
    {42, 155, 47, 48},  // KAOS measured 32 130 36 37
    {47, 175, 65, 66},  // SAMPLE measured 36 147 52 53
    {26, 58, 46, 41},  // PADS measured 18 46 35 31
  },
  {  // PAPER
    {48, 100, 48, 48},  // KAOS measured 37 82 37 37
    {43, 108, 56, 61},  // SAMPLE measured 33 89 44 48
    {41, 130, 114, 119},  // PADS measured 31 108 94 99
  },
  {  // AURORA
    {126, 199, 132, 149},  // KAOS measured 105 168 110 125
    {137, 219, 149, 169},  // SAMPLE measured 114 186 125 142
    {27, 76, 66, 71},  // PADS measured 19 61 53 57
  },
  {  // CANDY
    {65, 123, 71, 72},  // KAOS measured 52 102 57 58
    {49, 122, 62, 71},  // SAMPLE measured 38 101 49 57
    {20, 89, 71, 76},  // PADS measured 13 73 57 61
  },
};
