#include "Troll.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "../LawnApp.h"

// Sends a Gargantuar in from the right, in theRow or else the nearest row it can walk in (they can't swim).
static void TrollSpawnGargantuar(Board* theBoard, int theRow)
{
	for (int aDistance = 0; aDistance < MAX_GRID_SIZE_Y; aDistance++)
	{
		for (int aRow : { theRow - aDistance, theRow + aDistance })
		{
			if (theBoard->RowCanHaveZombies(aRow) && theBoard->mPlantRow[aRow] != PlantRowType::PLANTROW_POOL)
			{
				theBoard->AddZombieInRow(ZombieType::ZOMBIE_GARGANTUAR, aRow, theBoard->mCurrentWave);  // does nothing if the board is full
				return;
			}
		}
	}
}

void TrollPlantPlaced(Board* theBoard, Plant* thePlant)
{
	LawnApp* aApp = theBoard->mApp;

	// Only for plants placed during real play: not intros, the Zen Garden, or I, Zombie setups.
	if (aApp->mGameScene != GameScenes::SCENE_PLAYING || !thePlant->IsInPlay() || aApp->IsIZombieLevel())
		return;

	switch (thePlant->mSeedType)
	{
	case SeedType::SEED_REPEATER:
		TrollSpawnGargantuar(theBoard, thePlant->mRow);
		break;
	default:
		break;
	}
}
