#ifndef __TROLL_H__
#define __TROLL_H__

class Board;
class Plant;

// Troll mod: called by Board::AddPlant right after a plant is placed.
void TrollPlantPlaced(Board* theBoard, Plant* thePlant);

// Crazy Dave's puff-shroom tip, shown while play goes on. mDaveTipState: 0 = not given yet, >0 = ticks left on screen, -1 = given.
bool TrollDaveTipShowing(const Board* theBoard);
void TrollUpdateDaveTip(Board* theBoard);
void TrollEndDaveTip(Board* theBoard);

#endif
