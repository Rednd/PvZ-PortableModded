#ifndef __TROLL_H__
#define __TROLL_H__

class Board;
class Plant;

// Troll mod: called by Board::AddPlant right after a plant is placed.
void TrollPlantPlaced(Board* theBoard, Plant* thePlant);
// Troll mod: a zombie bit a garlic, so every zombie that can comes to the garlic's lane.
void TrollGarlicBitten(Board* theBoard, Plant* theGarlic);

// Crazy Dave's puff-shroom tip, shown while play goes on. mDaveTipState: 0 = not given yet, >0 = ticks left on screen, -1 = given.
bool TrollDaveTipShowing(const Board* theBoard);
void TrollUpdateDaveTip(Board* theBoard);
void TrollEndDaveTip(Board* theBoard);

// Call after the shovel has removed a plant: leaves a crater there
void TrollPlantShoveled(Board* theBoard, int theCol, int theRow);

#endif
