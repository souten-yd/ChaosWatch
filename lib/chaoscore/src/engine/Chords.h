// ChaosWatch - chord helpers shared by the app, the engine and the host tests.
//  * guitarShape(): fret numbers for 6 strings (E A D G B E, -1 = not played) of a major / minor /
//    dominant-7 chord on any root - open voicings where a classic one exists, otherwise the movable
//    E-shape or A-shape barre chord (whichever sits lower on the neck).
//  * the 8 chord chips of the GUITAR screen are derived from the current key / scale family.
#pragma once
#include <stdint.h>
#include <string.h>

namespace cw {

enum ChordQuality : uint8_t { CQ_MAJ = 0, CQ_MIN = 1, CQ_DOM7 = 2 };
constexpr int kNumChordChips = 8;

struct ChordSpec { int8_t rootOff; uint8_t quality; };  // semitones above the key, quality

inline void guitarShape(int rootPc, int quality, int8_t out[6]) {
  struct Open { int8_t pc, q; int8_t f[6]; };
  static const Open kOpen[] = {
      {0, CQ_MAJ, {-1, 3, 2, 0, 1, 0}},   {7, CQ_MAJ, {3, 2, 0, 0, 0, 3}},   {2, CQ_MAJ, {-1, -1, 0, 2, 3, 2}},
      {9, CQ_MAJ, {-1, 0, 2, 2, 2, 0}},   {4, CQ_MAJ, {0, 2, 2, 1, 0, 0}},   {9, CQ_MIN, {-1, 0, 2, 2, 1, 0}},
      {4, CQ_MIN, {0, 2, 2, 0, 0, 0}},    {2, CQ_MIN, {-1, -1, 0, 2, 3, 1}}, {4, CQ_DOM7, {0, 2, 0, 1, 0, 0}},
      {9, CQ_DOM7, {-1, 0, 2, 0, 2, 0}},  {2, CQ_DOM7, {-1, -1, 0, 2, 1, 2}}, {7, CQ_DOM7, {3, 2, 0, 0, 0, 1}},
      {0, CQ_DOM7, {-1, 3, 2, 3, 1, 0}},  {11, CQ_DOM7, {-1, 2, 1, 2, 0, 2}},
  };
  rootPc = ((rootPc % 12) + 12) % 12;
  for (const Open& o : kOpen)
    if (o.pc == rootPc && o.q == quality) { memcpy(out, o.f, 6); return; }
  static const int8_t eS[3][6] = {{0, 2, 2, 1, 0, 0}, {0, 2, 2, 0, 0, 0}, {0, 2, 0, 1, 0, 0}};
  static const int8_t aS[3][6] = {{-1, 0, 2, 2, 2, 0}, {-1, 0, 2, 2, 1, 0}, {-1, 0, 2, 0, 2, 0}};
  int q = quality < 0 || quality > 2 ? 0 : quality;
  int fE = (rootPc - 4 + 12) % 12, fA = (rootPc - 9 + 12) % 12;
  bool useA = fA < fE;
  int f = useA ? fA : fE;
  const int8_t* sh = useA ? aS[q] : eS[q];
  for (int i = 0; i < 6; ++i) out[i] = sh[i] < 0 ? (int8_t)-1 : (int8_t)(sh[i] + f);
}

// 8 chips in the order they are drawn (2 rows of 4).
inline void chordChips(bool minorKey, ChordSpec out[kNumChordChips]) {
  static const ChordSpec maj[kNumChordChips] = {{0, CQ_MAJ}, {5, CQ_MAJ}, {7, CQ_MAJ}, {9, CQ_MIN},
                                                {2, CQ_MIN}, {4, CQ_MIN}, {7, CQ_DOM7}, {10, CQ_MAJ}};
  static const ChordSpec min[kNumChordChips] = {{0, CQ_MIN}, {5, CQ_MIN}, {7, CQ_MIN}, {8, CQ_MAJ},
                                                {10, CQ_MAJ}, {3, CQ_MAJ}, {7, CQ_DOM7}, {0, CQ_MAJ}};
  memcpy(out, minorKey ? min : maj, sizeof(ChordSpec) * kNumChordChips);
}

}  // namespace cw
