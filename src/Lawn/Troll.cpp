#include "Troll.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "../LawnApp.h"

static constexpr int DAVE_TIP_TIME = 600;
// Dave's own drawing code strips {NO_CLICK} and leaves out "click to continue".
static const char* const DAVE_TIP_TEXT =
	"{NO_CLICK}Puff-shrooms only work on GARGANTUARS! One puff and they're toast! "
	"Everybody else just gets tickled! Why? Because I'm CRAAAZY!";

static void StartDaveTip(Board* theBoard)
{
	LawnApp* aApp = theBoard->mApp;
	if (theBoard->mDaveTipState != 0 || aApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF ||
		theBoard->mBoardFadeOutCounter >= 0 || theBoard->mNextSurvivalStageCounter > 0)
		return;

	aApp->CrazyDaveEnter();
	theBoard->mDaveTipState = DAVE_TIP_TIME;
}

bool TrollDaveTipShowing(const Board* theBoard)
{
	return theBoard && theBoard->mDaveTipState > 0;
}

void TrollEndDaveTip(Board* theBoard)
{
	if (!TrollDaveTipShowing(theBoard))
		return;

	theBoard->mApp->CrazyDaveDie();
	theBoard->mDaveTipState = -1;
}

void TrollUpdateDaveTip(Board* theBoard)
{
	if (!TrollDaveTipShowing(theBoard))
		return;

	LawnApp* aApp = theBoard->mApp;
	// The level is ending: get out of the way of the end sequence, which may bring in Dave itself.
	if (aApp->mGameScene != GameScenes::SCENE_PLAYING || theBoard->mBoardFadeOutCounter >= 0 || theBoard->mNextSurvivalStageCounter > 0)
	{
		TrollEndDaveTip(theBoard);
		return;
	}

	aApp->UpdateCrazyDave();
	if (aApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF)
	{
		theBoard->mDaveTipState = -1;
		return;
	}

	if (theBoard->mDaveTipState > 1)
	{
		theBoard->mDaveTipState--;
		if (theBoard->mDaveTipState == 1)
		{
			aApp->CrazyDaveLeave();
		}
		else if (aApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_IDLING && aApp->mCrazyDaveMessageText.empty())
		{
			aApp->CrazyDaveTalkMessage(DAVE_TIP_TEXT);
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
	case SeedType::SEED_PUFFSHROOM:
	case SeedType::SEED_SEASHROOM:
		StartDaveTip(theBoard);
		break;
	default:
		break;
	}
}
