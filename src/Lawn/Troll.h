#ifndef __TROLL_H__
#define __TROLL_H__

class Board;
class Plant;

// Troll mod: called by Board::AddPlant right after a plant is placed.
void TrollPlantPlaced(Board* theBoard, Plant* thePlant);

#endif
