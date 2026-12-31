#ifndef __TROLL_H__
#define __TROLL_H__

class Board;
class Plant;

// Troll mod: called by Board::AddPlant right after a plant is placed.
void TrollPlantPlaced(Board* theBoard, Plant* thePlant);
// Troll mod: a zombie bit a garlic, so every zombie that can comes to the garlic's lane.
void TrollGarlicBitten(Board* theBoard, Plant* theGarlic);

#endif
