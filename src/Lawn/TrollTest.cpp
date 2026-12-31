#include "TrollTest.h"

#ifdef PVZP_TROLL_TESTS

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "Board.h"
#include "Challenge.h"
#include "Coin.h"
#include "GridItem.h"
#include "LawnMower.h"
#include "Plant.h"
#include "Projectile.h"
#include "Zombie.h"
#include "System/PlayerInfo.h"
#include "System/ProfileMgr.h"
#include "Widget/TitleScreen.h"
#include "Widget/GameButton.h"
#include "Widget/SeedChooserScreen.h"
#include "CursorObject.h"
#include "Cutscene.h"
#include "SeedPacket.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../SexyAppFramework/graphics/Font.h"
#include "../SexyAppFramework/graphics/Graphics.h"
#include "../SexyAppFramework/graphics/MemoryImage.h"
#include "../SexyAppFramework/Common.h"
#include "../SexyAppFramework/graphics/GLInterface.h"
#include "../SexyAppFramework/graphics/GLPlatform.h"
#include "../SexyAppFramework/FileSystem.h"
#include <memory>
#include "../SexyAppFramework/imagelib/ImageLib.h"
#include "../SexyAppFramework/widget/WidgetManager.h"

namespace
{

std::string	gScenario;
std::string	gShotFile;
uint32_t	gSeed = 12345;
bool		gRunning = false;
double		gWatch = 0.0;		// > 0: show the test in the window at this many times normal speed
std::string	gProgress;			// "12/54", shown while watching

struct TestError : std::runtime_error { using std::runtime_error::runtime_error; };
struct LevelLost : TestError { using TestError::TestError; };

// Safe handles: the game frees dead objects, so keep IDs and fail cleanly if one is gone.
struct PlantRef
{
	Board*			mBoard = nullptr;
	unsigned int	mId = 0;
	int				mSeed = -1;
	Plant*			TryGet() const { return mBoard->mPlants.DataArrayTryToGet(mId); }
	bool			Alive() const { Plant* p = TryGet(); return p && !p->mDead; }
	Plant*			operator->() const
	{
		if (!Alive()) throw TestError(std::format("plant (seed type {}) is gone unexpectedly", mSeed));
		return TryGet();
	}
};

struct ZombieRef
{
	Board*			mBoard = nullptr;
	unsigned int	mId = 0;
	int				mType = -1;
	Zombie*			TryGet() const { return mBoard->mZombies.DataArrayTryToGet(mId); }
	bool			Alive() const { Zombie* z = TryGet(); return z && !z->IsDeadOrDying() && z->mHasHead; }
	Zombie*			operator->() const
	{
		Zombie* z = TryGet();
		if (!z || z->mDead) throw TestError(std::format("zombie (type {}) is gone unexpectedly", mType));
		return z;
	}
	int				Total() const { Zombie* z = operator->(); return z->mBodyHealth + z->mHelmHealth + z->mShieldHealth; }
};

enum Stage { DAY = 8, NIGHT = 12, POOL = 22, FOG = 32, ROOF = 42 }; // adventure levels without special rules

class Test
{
public:
	LawnApp*	mApp;
	Board*		mBoard = nullptr;
	int			mFails = 0;
	int			mChecks = 0;
	bool		mWaves = false;
	bool		mSawDave = false;
	bool		mKeepSafe = false;	// remove zombies about to reach the house
	int			mDrawEvery = 0;
	int			mTicks = 0;
	bool		mNatural = false;	// leave waves, sun and scenes to the game
	double		mSpeedScale = 1.0;	// watching: play long scenarios faster
	std::vector<std::pair<bool, std::string>> mShown;
	uint64_t	mNextTick = 0;
	uint64_t	mLastFrame = 0;

	explicit Test(LawnApp* theApp) : mApp(theApp) {}

	void Start(Stage theStage)
	{
		mApp->mPlayerInfo->mLevel = theStage;
		mApp->mPlayerInfo->mFinishedAdventure = 1;
		mApp->mGameMode = GameMode::GAMEMODE_ADVENTURE;
		mApp->mAppRandSeed = static_cast<int>(gSeed);
		Sexy::SRand(gSeed);
		mApp->MakeNewBoard();
		mBoard = mApp->mBoard;
		mBoard->InitLevel();
		mApp->mBoardResult = BoardResult::BOARDRESULT_NONE;
		mApp->StartPlaying();
		for (LawnMower* aMower : mBoard->mLawnMowers)
			aMower->Die();
		for (GridItem* anItem : mBoard->mGridItems)
			anItem->GridItemDie();
		mBoard->mSunMoney = 1000;
		Run(210); // lets the fog roll in
	}

	void Tick()
	{
		if (mNatural)
		{
			mApp->UpdateFrames();
			mTicks++;
			Watch();
			return;
		}
		if (!mWaves)
			mBoard->mZombieCountDown = mBoard->mZombieCountDownStart = 1000000;
		mBoard->mSunCountDown = 1000000;
		if (mKeepSafe)
		{
			for (Zombie* z : mBoard->mZombies)
				if (!z->mDead && !z->mMindControlled && z->mZombieType != ZombieType::ZOMBIE_BOSS &&
					z->mPosX < (z->mZombieType == ZombieType::ZOMBIE_DANCER ? 0.0f : -40.0f)) // dancers call a backup 100 pixels ahead
					z->DieNoLoot();
		}
		mApp->UpdateFrames();
		mTicks++;
		if (mApp->mBoard != mBoard)
			throw TestError("the game left the level");
		if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
		{
			Zombie* aFirst = nullptr;
			for (Zombie* z : mBoard->mZombies)
				if (!z->mDead && !z->mMindControlled && z->mZombieType != ZombieType::ZOMBIE_BOSS && (!aFirst || z->mPosX < aFirst->mPosX))
					aFirst = z;
			throw TestError(std::format("the level is no longer being played (scene {}); nearest the house: {}", static_cast<int>(mApp->mGameScene),
				aFirst ? std::format("zombie type {}, lane {}, x {}, age {}, phase {}, height {}, speed-up {}", static_cast<int>(aFirst->mZombieType), aFirst->mRow + 1,
					aFirst->mPosX, aFirst->mZombieAge, static_cast<int>(aFirst->mZombiePhase), static_cast<int>(aFirst->mZombieHeight), aFirst->GetSpeedUpFactor()) : "nobody"));
		}
		if (mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF)
			mSawDave = true;
		if (gWatch > 0)
			Watch();
		else if (mDrawEvery && mTicks % mDrawEvery == 0)
			Draw(false);
	}

	// Watching: keep to the wanted speed, and draw about 60 times a second whatever that is
	void Watch()
	{
		if (gWatch <= 0)
			return;
		uint64_t aNow = SDL_GetTicksNS();
		mNextTick = std::max(mNextTick + static_cast<uint64_t>(1e7 / (gWatch * mSpeedScale)), aNow > 100000000 ? aNow - 100000000 : 0);
		if (aNow - mLastFrame >= 16000000)
		{
			DrawWatched();
			mLastFrame = aNow;
		}
		aNow = SDL_GetTicksNS();
		if (mNextTick > aNow + 1000000)
			SDL_DelayNS(mNextTick - aNow);
	}

	void DrawWatched()
	{
		SDL_Event anEvent;
		while (SDL_PollEvent(&anEvent))
		{
			if (anEvent.type == SDL_EVENT_QUIT || anEvent.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
			{
				std::printf("FAIL %s: window closed before the test ended\n", gScenario.c_str());
				std::fflush(nullptr);
				std::_Exit(3);
			}
			if (anEvent.type == SDL_EVENT_WINDOW_RESIZED || anEvent.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
			{
				mApp->mGLInterface->UpdateViewport();
				mApp->mWidgetManager->Resize(mApp->mScreenBounds, mApp->mGLInterface->mPresentationRect);
			}
		}
		mApp->mWidgetManager->MarkAllDirty();
		mApp->mWidgetManager->DrawScreen();
		DrawCaption();
		mApp->mGLInterface->Redraw(nullptr);
	}

	// The test's name and its latest checks, at the bottom of the window
	void DrawCaption()
	{
		Sexy::Graphics g(mApp->mWidgetManager->mImage);
		int aLines = static_cast<int>(std::min<size_t>(mShown.size(), 5));
		int aTop = 600 - 26 - 17 * aLines;
		g.SetColor(Sexy::Color(0, 0, 0, 170));
		g.FillRect(0, aTop, 800, 600 - aTop);
		g.SetFont(Sexy::FONT_BRIANNETOD16);
		g.SetColor(Sexy::Color(255, 230, 90));
		g.DrawString(std::format("Test {}: {}   ({:g}x speed)", gProgress, gScenario, gWatch * mSpeedScale), 8, aTop + 18);
		g.SetFont(Sexy::FONT_BRIANNETOD12);
		for (int i = 0; i < aLines; i++)
		{
			const auto& [aOk, aText] = mShown[mShown.size() - aLines + i];
			g.SetColor(aOk ? Sexy::Color(130, 255, 130) : Sexy::Color(255, 90, 90));
			g.DrawString((aOk ? "PASS  " : "FAIL  ") + aText, 8, aTop + 36 + 17 * i);
		}
	}

	// Watching: leave the outcome on screen for a moment
	void Hold(int theMs)
	{
		if (gWatch <= 0 || !mApp->mBoard)
			return;
		for (uint64_t aEnd = SDL_GetTicks() + theMs; SDL_GetTicks() < aEnd; SDL_Delay(16))
			DrawWatched();
	}

	// A real mouse click, in 800x600 window coordinates
	void Click(int x, int y)
	{
		mApp->mWidgetManager->MouseMove(x, y);
		Tick();
		Tick();
		mApp->mWidgetManager->MouseDown(x, y, 1);
		mApp->mWidgetManager->MouseUp(x, y, 1);
		Tick();
	}

	// Runs game ticks. If something (Crazy Dave) pauses the level, clicks until it goes on.
	void Run(int theTicks)
	{
		int aStuck = 0;
		while (theTicks > 0)
		{
			uint32_t aBefore = mBoard->mMainCounter;
			Tick();
			if (mBoard->mMainCounter != aBefore)
			{
				theTicks--;
				aStuck = 0;
			}
			else if (++aStuck % 100 == 0)
			{
				mBoard->MouseDown(790, 590, 1);
				mBoard->MouseUp(790, 590, 1);
				if (aStuck > 6000)
					throw TestError("the level is paused and does not continue after clicking");
			}
		}
	}

	// Runs until the condition holds; returns ticks taken, or -1 if it never did.
	int Until(int theMax, const std::function<bool()>& theCondition)
	{
		for (int i = 0; i <= theMax; i++)
		{
			if (theCondition())
				return i;
			Run(1);
		}
		return -1;
	}

	bool Check(bool theOk, const std::string& theWhat)
	{
		mChecks++;
		mShown.emplace_back(theOk, theWhat);
		if (theOk)
			std::printf("  ok %s: %s\n", gScenario.c_str(), theWhat.c_str());
		else
		{
			mFails++;
			std::printf("FAIL %s: %s\n", gScenario.c_str(), theWhat.c_str());
		}
		return theOk;
	}

	void Between(double theValue, double theLow, double theHigh, const std::string& theWhat)
	{
		Check(theValue >= theLow && theValue <= theHigh, std::format("{}: got {:g}, wanted {:g} to {:g}", theWhat, theValue, theLow, theHigh));
	}

	void Equal(int theValue, int theWanted, const std::string& theWhat)
	{
		Check(theValue == theWanted, std::format("{}: got {}, wanted {}", theWhat, theValue, theWanted));
	}

	PlantRef Put(int theCol, int theRow, SeedType theSeed)
	{
		Plant* p = mBoard->AddPlant(theCol, theRow, theSeed);
		return { mBoard, mBoard->mPlants.DataArrayGetID(p), theSeed };
	}

	// theSpeed 0 = the zombie stands still
	ZombieRef Zom(ZombieType theType, int theRow, float theX, float theSpeed = 0.0f)
	{
		Zombie* z = mBoard->AddZombieInRow(theType, theRow, 0);
		if (!z) throw TestError("AddZombieInRow failed");
		ZombieRef r = Ref(z);
		z->mPosX = theX;
		z->mX = static_cast<int>(theX);
		SetSpeed(r, theSpeed);
		return r;
	}

	ZombieRef Ref(Zombie* z) { return { mBoard, mBoard->mZombies.DataArrayGetID(z), z->mZombieType }; }

	static void SetSpeed(const ZombieRef& z, float theSpeed)
	{
		z->mVelX = theSpeed;
		z->UpdateAnimSpeed();
	}

	static void Tough(const ZombieRef& z) { z->mBodyHealth = z->mBodyMaxHealth = 1000000; }

	int CountZombies(ZombieType theType, int theRow = -1)
	{
		int n = 0;
		for (Zombie* z : mBoard->mZombies)
			if (!z->IsDeadOrDying() && z->mZombieType == theType && (theRow < 0 || z->mRow == theRow))
				n++;
		return n;
	}

	int CountAllZombies()
	{
		int n = 0;
		for (Zombie* z : mBoard->mZombies)
			if (!z->IsDeadOrDying())
				n++;
		return n;
	}

	int CountGargs() { return CountZombies(ZombieType::ZOMBIE_GARGANTUAR) + CountZombies(ZombieType::ZOMBIE_REDEYE_GARGANTUAR); }

	int CountPlants()
	{
		int n = 0;
		for (Plant* p : mBoard->mPlants)
			if (!p->mDead)
				n++;
		return n;
	}

	// Sun in the bank plus sun lying on the lawn
	int TotalSun()
	{
		int n = mBoard->mSunMoney;
		for (Coin* c : mBoard->mCoins)
			if (!c->mDead)
				n += c->GetSunValue();
		return n;
	}

	// Runs and counts each projectile once, by type
	std::map<int, int> CountShots(int theTicks, std::set<int>* theAngles = nullptr)
	{
		std::set<unsigned int> aSeen;
		std::map<int, int> aCount;
		for (int i = 0; i < theTicks; i++)
		{
			Run(1);
			for (Projectile* p : mBoard->mProjectiles)
			{
				if (p->mDead || !aSeen.insert(mBoard->mProjectiles.DataArrayGetID(p)).second)
					continue;
				aCount[p->mProjectileType]++;
				if (theAngles)
					theAngles->insert(static_cast<int>(std::lround(std::atan2(p->mVelY, p->mVelX) * 180.0 / 3.14159265 / 10.0)));
			}
		}
		return aCount;
	}

	void Draw(bool theSave)
	{
		mBoard->MarkDirty();
		mApp->mWidgetManager->DrawScreen();
		if (gWatch > 0)
			DrawCaption();
		if (theSave)
		{
			mApp->mGLInterface->UpdateViewport(); // flushes the pending triangles
			GLint v[4];
			glGetIntegerv(GL_VIEWPORT, v);
			int w = v[2], h = v[3];
			std::vector<uint32_t> aPixels(static_cast<size_t>(w) * h);
			glReadPixels(v[0], v[1], w, h, GL_RGBA, GL_UNSIGNED_BYTE, aPixels.data());
			ImageLib::Image anImage;
			anImage.mWidth = w;
			anImage.mHeight = h;
			anImage.mBits = std::make_unique<uint32_t[]>(static_cast<size_t>(w) * h);
			uint32_t* aBits = anImage.GetBits();
			for (int y = 0; y < h; y++)
				for (int x = 0; x < w; x++)
				{
					uint32_t c = aPixels[static_cast<size_t>(h - 1 - y) * w + x];
					aBits[y * w + x] = 0xFF000000u | ((c & 0xFFu) << 16) | (c & 0xFF00u) | ((c >> 16) & 0xFFu);
				}
			if (!ImageLib::WritePNGImage(gShotFile, &anImage))
				std::printf("note: could not write %s\n", gShotFile.c_str());
		}
		mApp->mGLInterface->Redraw(nullptr);
	}
};

constexpr float ColX(int theCol) { return 40.0f + 80.0f * theCol; }
constexpr int WALLNUT_HEALTH = 4000;

// ---------------------------------------------------------------- stats and controls

void TestStats(Test& t)
{
	t.Start(DAY);
	struct Stat { SeedType mSeed; int mCost, mRefresh; };
	static const Stat kStats[] = {
		{ SEED_PEASHOOTER, 100, 750 }, { SEED_SUNFLOWER, 50, 750 }, { SEED_CHERRYBOMB, 300, 5000 }, { SEED_WALLNUT, 25, 3000 },
		{ SEED_POTATOMINE, 50, 3000 }, { SEED_SNOWPEA, 150, 750 }, { SEED_CHOMPER, 250, 750 }, { SEED_REPEATER, 25, 750 },
		{ SEED_PUFFSHROOM, 0, 750 }, { SEED_SUNSHROOM, 25, 2250 }, { SEED_FUMESHROOM, 75, 750 }, { SEED_GRAVEBUSTER, 300, 750 },
		{ SEED_HYPNOSHROOM, 75, 3000 }, { SEED_SCAREDYSHROOM, 25, 750 }, { SEED_ICESHROOM, 75, 5000 }, { SEED_DOOMSHROOM, 125, 5000 },
		{ SEED_LILYPAD, 5, 375 }, { SEED_SQUASH, 75, 3000 }, { SEED_THREEPEATER, 325, 750 }, { SEED_TANGLEKELP, 25, 3000 },
		{ SEED_JALAPENO, 125, 5000 }, { SEED_SPIKEWEED, 100, 750 }, { SEED_TORCHWOOD, 175, 750 }, { SEED_TALLNUT, 125, 1500 },
		{ SEED_SEASHROOM, 0, 3000 }, { SEED_PLANTERN, 25, 3000 }, { SEED_CACTUS, 125, 750 }, { SEED_BLOVER, 50, 750 },
		{ SEED_SPLITPEA, 125, 750 }, { SEED_STARFRUIT, 125, 750 }, { SEED_PUMPKINSHELL, 350, 3000 }, { SEED_MAGNETSHROOM, 100, 750 },
		{ SEED_CABBAGEPULT, 100, 750 }, { SEED_FLOWERPOT, 5, 375 }, { SEED_KERNELPULT, 100, 750 }, { SEED_INSTANT_COFFEE, 75, 750 },
		{ SEED_GARLIC, 10, 750 }, { SEED_UMBRELLA, 100, 750 }, { SEED_MARIGOLD, 25, 3000 }, { SEED_MELONPULT, 600, 750 },
		{ SEED_GATLINGPEA, 250, 5000 }, { SEED_TWINSUNFLOWER, 150, 5000 }, { SEED_GLOOMSHROOM, 150, 5000 }, { SEED_CATTAIL, 225, 5000 },
		{ SEED_WINTERMELON, 200, 5000 }, { SEED_GOLD_MAGNET, 50, 5000 }, { SEED_SPIKEROCK, 125, 5000 }, { SEED_COBCANNON, 500, 5000 },
	};
	for (const Stat& s : kStats)
	{
		std::string aName = Plant::GetNameString(s.mSeed);
		t.Equal(Plant::GetCost(s.mSeed), s.mCost, aName + " cost");
		t.Equal(Plant::GetRefreshTime(s.mSeed), s.mRefresh, aName + " recharge");
	}
}

void TestSunflower(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(1, 2, SEED_SUNFLOWER);
	t.Equal(p->mPlantHealth, 300, "sunflower health");
	int aSun = t.TotalSun();
	int aFirst = t.Until(1300, [&] { return t.TotalSun() != aSun; });
	t.Between(aFirst, 200, 1300, "ticks to the first sun");
	t.Equal(t.TotalSun() - aSun, 25, "sun made");
	aSun = t.TotalSun();
	int aLast = 0, aMade = 0;
	for (int i = 1; i <= 6000; i++)
	{
		t.Run(1);
		// sun left on the lawn disappears, so only count increases
		int aNow = t.TotalSun();
		if (aNow > aSun)
		{
			aMade++;
			if (aLast)
				t.Between(i - aLast, 2300, 2550, "ticks between suns");
			aLast = i;
		}
		aSun = aNow;
	}
	t.Between(aMade, 2, 3, "suns in 60 more seconds");
	t.Check(p.Alive(), "sunflower should stay");
}

void TestPeashooter(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(1, 2, SEED_PEASHOOTER);
	t.Equal(p->mPlantHealth, 300, "peashooter health");
	auto aIdle = t.CountShots(400);
	t.Check(aIdle.empty(), "peashooter should not fire without zombies");
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, 600);
	ZombieRef o = t.Zom(ZOMBIE_NORMAL, 3, 600);
	t.Tough(z);
	auto aShots = t.CountShots(1500);
	t.Between(aShots[PROJECTILE_PEA], 9, 12, "peas in 15 seconds");
	t.Equal(static_cast<int>(aShots.size()), 1, "kinds of projectile fired");
	int aDamage = 1000000 - z->mBodyHealth;
	t.Check(aDamage >= 140 && aDamage % 20 == 0, std::format("peas do 20 damage each (total {})", aDamage));
	t.Equal(o->mBodyHealth, 270, "zombie in the next lane");
	t.Check(z->mChilledCounter == 0 && z->GetSpeedUpFactor() == 1.0f, "a plain pea should not change zombie speed");
}

// ---------------------------------------------------------------- explosions

void TestCherry(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(4, 2, SEED_CHERRYBOMB);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 1, ColX(5));
	int n = t.Until(2500, [&] { return !p.Alive(); });
	t.Between(n, 1950, 2050, "ticks until the cherry bomb blows up");
	t.Run(5);
	t.Check(!z.Alive(), "the explosion should kill a nearby zombie");
}

void TestDoom(Test& t)
{
	t.Start(NIGHT);
	std::vector<PlantRef> aPlants;
	for (int aRow = 0; aRow < 5; aRow++)
	{
		aPlants.push_back(t.Put(0, aRow, SEED_WALLNUT));
		aPlants.push_back(t.Put(7, aRow, SEED_SUNFLOWER));
	}
	aPlants.push_back(t.Put(7, 0, SEED_PUMPKINSHELL));
	std::vector<ZombieRef> aZombies;
	for (int aRow = 0; aRow < 5; aRow++)
		aZombies.push_back(t.Zom(ZOMBIE_PAIL, aRow, 640));
	aZombies.push_back(t.Zom(ZOMBIE_GARGANTUAR, 4, 740));
	PlantRef d = t.Put(3, 2, SEED_DOOMSHROOM);
	int n = t.Until(1000, [&] { return !d.Alive(); });
	t.Check(n >= 0, "the doom-shroom should go off");
	t.Run(20);
	t.Equal(static_cast<int>(std::ranges::count_if(aPlants, [](auto& p) { return p.Alive(); })), 0, "plants left after the blast");
	t.Equal(static_cast<int>(std::ranges::count_if(aZombies, [](auto& z) { return z.Alive(); })), 0, "old zombies left after the blast");
	for (int aRow = 0; aRow < 5; aRow++)
		t.Equal(t.CountZombies(ZOMBIE_FOOTBALL, aRow), 1, std::format("football zombies in lane {}", aRow + 1));
	t.Equal(t.CountAllZombies(), 5, "zombies on the lawn after the blast");
}

void TestJalapeno(Test& t)
{
	t.Start(DAY);
	std::vector<PlantRef> aLane;
	for (int aCol : { 0, 2, 6, 8 })
		aLane.push_back(t.Put(aCol, 2, SEED_SUNFLOWER));
	aLane.push_back(t.Put(2, 2, SEED_PUMPKINSHELL));
	PlantRef aOther = t.Put(4, 1, SEED_SUNFLOWER);
	ZombieRef z = t.Zom(ZOMBIE_PAIL, 2, 700);
	ZombieRef o = t.Zom(ZOMBIE_NORMAL, 3, 700);
	PlantRef j = t.Put(4, 2, SEED_JALAPENO);
	t.Check(t.Until(1000, [&] { return !j.Alive(); }) >= 0, "the jalapeno should go off");
	t.Run(20);
	t.Equal(static_cast<int>(std::ranges::count_if(aLane, [](auto& p) { return p.Alive(); })), 0, "plants left in the jalapeno's lane");
	t.Check(aOther.Alive(), "a plant in another lane should survive");
	t.Check(!z.Alive(), "a zombie in the lane should burn");
	t.Check(o.Alive(), "a zombie in another lane should survive");
}

void TestMagnet(Test& t)
{
	t.Start(NIGHT);
	PlantRef m = t.Put(4, 2, SEED_MAGNETSHROOM);
	t.Run(600);
	t.Check(m.Alive(), "the magnet-shroom should stay while there is nothing to grab");
	PlantRef a = t.Put(3, 2, SEED_SUNFLOWER);
	PlantRef b = t.Put(4, 3, SEED_SUNFLOWER);
	PlantRef f = t.Put(0, 0, SEED_SUNFLOWER);
	ZombieRef z = t.Zom(ZOMBIE_PAIL, 2, ColX(5));
	ZombieRef aNear = t.Zom(ZOMBIE_NORMAL, 1, ColX(4));
	ZombieRef aFar = t.Zom(ZOMBIE_NORMAL, 4, 760);
	bool aTook = false;
	int n = t.Until(1000, [&] { if (Zombie* p = z.TryGet()) aTook |= p->mHelmType == HELMTYPE_NONE; return !m.Alive(); });
	t.Check(aTook, "the magnet-shroom should take the bucket");
	t.Check(n >= 0, "the magnet-shroom should explode after grabbing");
	t.Run(5);
	t.Check(!a.Alive() && !b.Alive(), "plants next to it should die");
	t.Check(f.Alive(), "a plant far away should survive");
	t.Check(!z.Alive() && !aNear.Alive(), "zombies next to it should die");
	t.Check(aFar.Alive(), "a zombie far away should survive");
}

// ---------------------------------------------------------------- nuts and garlic

// Ticks a normal zombie needs to eat the plant, or -1
int EatTime(Test& t, PlantRef p, int theMax)
{
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, p->mRow, p->mX + 40.0f, 0.3f);
	int n = t.Until(theMax, [&] { return !p.Alive(); });
	if (z.TryGet() && !z->mDead)
		z->DieNoLoot();
	return n;
}

void TestWallnut(Test& t)
{
	t.Start(DAY);
	PlantRef a = t.Put(4, 1, SEED_WALLNUT);
	int n = EatTime(t, a, 1400);
	t.Check(n >= 0, "a sprouting wall-nut should be eaten easily");
	PlantRef b = t.Put(4, 3, SEED_WALLNUT);
	t.Run(1400);
	t.Check(b->mPlantHealth < WALLNUT_HEALTH, std::format("the wall-nut should still be sprouting after 14 seconds (health {})", b->mPlantHealth));
	t.Run(500);
	t.Equal(b->mPlantHealth, WALLNUT_HEALTH, "health of a grown wall-nut");
	n = EatTime(t, b, 6000);
	t.Between(n, 3500, 4600, "ticks to eat a grown wall-nut");
}

void TestTallnut(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(4, 2, SEED_TALLNUT);
	t.Run(2000);
	t.Between(p->mPlantHealth, 1, WALLNUT_HEALTH - 1, "tall-nut health (less than a wall-nut)");
	t.Between(EatTime(t, p, 9000), 300, 3500, "ticks to eat a tall-nut");
}

void TestPumpkin(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(4, 2, SEED_PUMPKINSHELL);
	t.Run(10);
	t.Equal(p->mPlantHealth, 8000, "pumpkin health");
	t.Equal(p->mPlantMaxHealth, 8000, "pumpkin maximum health");
	t.Between(EatTime(t, p, 12000), 7000, 9200, "ticks to eat a pumpkin");
}

void TestSquash(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(4, 2, SEED_SQUASH);
	t.Run(2000);
	t.Between(p->mPlantHealth, 3000, 8000, "squash health (like a wall-nut)");
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(4) + 60, 0.3f);
	int aHealth = p->mPlantHealth;
	t.Run(1000);
	t.Check(z.Alive() && z->mBodyHealth == 270, "the squash should not hurt the zombie");
	t.Check(p.Alive() && p->mPlantHealth < aHealth, "the zombie should be chewing on the squash");
	t.Between(t.Until(6000, [&] { return !p.Alive(); }), 1500, 5000, "more ticks to finish eating the squash");
}

void TestPotato(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(4, 2, SEED_POTATOMINE);
	t.Run(2000);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(4) + 100, 0.3f);
	int n = t.Until(3000, [&] { return !z.Alive() || z->mRow != 2; });
	t.Check(n >= 0, "the zombie should change lane at the potato mine");
	if (t.Check(z.Alive(), "the potato mine should not kill the zombie"))
	{
		t.Equal(std::abs(z->mRow - 2), 1, "lanes moved");
		t.Equal(z->mBodyHealth, 270, "zombie health after the potato mine");
		t.Run(300);
		t.Check(z.Alive() && z->mRow != 2, "the zombie should stay in its new lane");
	}
}

void TestGarlic(Test& t)
{
	t.Start(DAY);
	PlantRef g = t.Put(4, 2, SEED_GARLIC);
	std::vector<ZombieRef> z;
	z.push_back(t.Zom(ZOMBIE_NORMAL, 2, ColX(4) + 60, 0.3f));
	for (int aRow = 0; aRow < 5; aRow++)
		z.push_back(t.Zom(aRow == 1 ? ZOMBIE_PAIL : ZOMBIE_NORMAL, aRow, 650, 0.2f));
	int n = t.Until(1500, [&] { return std::ranges::all_of(z, [](auto& x) { return x->mRow == 2; }) && (g.Alive() ? g->mPlantHealth : 0) < 400; });
	t.Check(n >= 0, "all zombies should move to the garlic's lane after a bite");
	int aBad = 0;
	t.Run(400); // they slide over at 1 pixel per tick, up to 200 pixels
	for (auto& x : z)
		if (x.Alive() && std::abs(x->mPosY - x->GetPosYBasedOnRow(x->mRow)) > 25.0f)
			aBad++;
	t.Equal(aBad, 0, "zombies not standing in the lane they are in");
}

void TestGarlicPool(Test& t)
{
	t.Start(POOL);
	PlantRef g = t.Put(4, 1, SEED_GARLIC);
	std::vector<ZombieRef> z;
	z.push_back(t.Zom(ZOMBIE_NORMAL, 1, ColX(4) + 60, 0.3f));
	z.push_back(t.Zom(ZOMBIE_NORMAL, 0, 650, 0.2f));
	z.push_back(t.Zom(ZOMBIE_NORMAL, 5, 650, 0.2f));
	ZombieRef d = t.Zom(ZOMBIE_NORMAL, 2, 660, 0.2f);
	ZombieRef s = t.Zom(ZOMBIE_SNORKEL, 3, 700, 0.3f);
	t.Check(t.Until(1500, [&] { return std::ranges::all_of(z, [](auto& x) { return x->mRow == 1; }); }) >= 0, "land zombies should move to the garlic's lane");
	t.Run(1000);
	for (auto& x : { d, s })
		if (x.Alive() && x->mInPool)
			t.Check(t.mBoard->mPlantRow[x->mRow] == PLANTROW_POOL, "a swimming zombie ended up on a land lane");
}

// ---------------------------------------------------------------- shooters

void TestSnowPea(Test& t)
{
	t.Start(DAY);
	t.Put(0, 2, SEED_SNOWPEA);
	ZombieRef z = t.Zom(ZOMBIE_PAIL, 2, 700, 0.3f);
	ZombieRef c = t.Zom(ZOMBIE_PAIL, 4, 700, 0.3f);
	t.Tough(z);
	int aHealth = z.Total();
	t.Check(t.Until(1500, [&] { return z.Total() < aHealth; }) >= 0, "the snow pea should hit the zombie");
	t.Run(2);
	t.Between(z->GetSpeedUpFactor(), 1.45, 1.55, "zombie speed factor after a snow pea hit");
	t.Equal(z->mChilledCounter, 0, "chill after a snow pea hit");
	float a = z->mPosX, b = c->mPosX;
	t.Run(800);
	t.Between((a - z->mPosX) / (b - c->mPosX), 1.3, 1.7, "distance walked compared with an untouched zombie");
}

void TestRepeater(Test& t)
{
	t.Start(DAY);
	PlantRef r = t.Put(6, 2, SEED_REPEATER);
	t.Run(1);
	t.Equal(t.CountGargs(), 1, "gargantuars after planting one repeater");
	for (Zombie* z : t.mBoard->mZombies)
		if (!z->mDead)
		{
			t.Equal(z->mRow, 2, "the gargantuar's lane");
			t.Between(z->mPosX, r->mX - 20, r->mX + 20, "where it stands (the repeater's own tile)");
		}
	t.Check(t.Until(500, [&] { return !r.Alive() || r->mSquished; }) >= 0, "the gargantuar should flatten the repeater");
	t.Put(6, 4, SEED_REPEATER);
	t.Run(5);
	t.Equal(t.CountGargs(), 2, "gargantuars after planting two repeaters");
	t.Run(300);
	t.Equal(t.CountGargs(), 2, "gargantuars should only come from planting");
}

void TestRepeaterPool(Test& t)
{
	t.Start(POOL);
	t.Put(5, 2, SEED_LILYPAD);
	PlantRef r = t.Put(5, 2, SEED_REPEATER);
	t.Run(5);
	t.Equal(t.CountGargs(), 1, "gargantuars after planting a repeater in the pool");
	for (Zombie* z : t.mBoard->mZombies)
		if (!z->mDead)
		{
			t.Equal(z->mRow, 2, "the gargantuar's lane");
			t.Between(z->mPosX, r->mX - 20, r->mX + 20, "where it stands (the repeater's own tile)");
			t.Check(z->mInPool, "it should be in the water");
		}
	t.Check(t.Until(500, [&] { return !r.Alive() || r->mSquished; }) >= 0, "the gargantuar should flatten the repeater");
}

// Gargantuars, their imps and football zombies in the pool
void TestGargantuarPool(Test& t)
{
	t.Start(POOL);
	Board* b = t.mBoard;
	b->mCurrentWave = 6;
	t.Check(b->RowCanHaveZombieType(2, ZOMBIE_GARGANTUAR) && b->RowCanHaveZombieType(3, ZOMBIE_REDEYE_GARGANTUAR), "waves may send gargantuars down pool lanes");
	t.Check(!b->RowCanHaveZombieType(2, ZOMBIE_FOOTBALL), "waves should not send football zombies down pool lanes");
	b->mCurrentWave = 0;
	t.Put(4, 2, SEED_LILYPAD);
	PlantRef p = t.Put(4, 2, SEED_SUNFLOWER);
	ZombieRef g = t.Zom(ZOMBIE_GARGANTUAR, 2, 780, 0.3f);
	ZombieRef f = t.Zom(ZOMBIE_FOOTBALL, 3, 780, 0.6f);
	t.Check(t.Until(3000, [&] { return g->mInPool; }) >= 0, "the gargantuar should walk into the water");
	t.Run(60);
	t.Between(g->mAltitude, -41, -39, "how deep it stands");
	g->TakeDamage(1600, 0U); // below half health it throws its imp
	t.Check(t.Until(600, [&] { return t.CountZombies(ZOMBIE_IMP, 2) == 1; }) >= 0, "it should throw its imp down the pool lane");
	ZombieRef i;
	for (Zombie* z : b->mZombies)
		if (!z->mDead && z->mZombieType == ZOMBIE_IMP)
			i = t.Ref(z);
	t.Check(t.Until(600, [&] { return i->mInPool && i->mZombiePhase == PHASE_ZOMBIE_NORMAL; }) >= 0, "the imp should land and swim");
	i->DieNoLoot();
	t.Check(t.Until(4000, [&] { return !p.Alive() || p->mSquished; }) >= 0, "the gargantuar should smash the plant on the lily pad");
	t.Check(f->mInPool || f->mPosX < 0, "the football zombie should swim");
	f->DieNoLoot();
	ZombieRef k = t.Zom(ZOMBIE_REDEYE_GARGANTUAR, 3, 640, 0.3f);
	t.Run(100);
	t.Put(5, 3, SEED_TANGLEKELP);
	t.Check(t.Until(3000, [&] { return k->mPosX > 700; }) >= 0, "tangle kelp should send a gargantuar back");
	t.Check(t.Until(3000, [&] { return k->mInPool; }) >= 0, "and it should come into the water again");
	t.Put(6, 2, SEED_LILYPAD);
	k->DieNoLoot();
	ZombieRef h = t.Zom(ZOMBIE_GARGANTUAR, 3, 560, 0.0f);
	t.Put(4, 3, SEED_SEASHROOM)->SetSleeping(false);
	t.Check(t.Until(1000, [&] { return !h.Alive(); }) >= 0, "a sea-shroom should kill a swimming gargantuar");
}

void TestThreepeater(Test& t)
{
	t.Start(DAY);
	t.Put(5, 2, SEED_THREEPEATER);
	std::vector<ZombieRef> aBehind, aFront;
	for (int aRow = 1; aRow <= 3; aRow++)
	{
		aBehind.push_back(t.Zom(ZOMBIE_NORMAL, aRow, 80));
		aFront.push_back(t.Zom(ZOMBIE_NORMAL, aRow, 700));
		t.Tough(aBehind.back());
		t.Tough(aFront.back());
	}
	auto aShots = t.CountShots(1200);
	t.Check(aShots[PROJECTILE_PEA] >= 9, std::format("threepeater peas fired: {}", aShots[PROJECTILE_PEA]));
	for (int i = 0; i < 3; i++)
	{
		t.Check(aBehind[i]->mBodyHealth < 1000000, std::format("zombie behind in lane {} should be hit", i + 2));
		t.Check(aFront[i]->mBodyHealth == 1000000, std::format("zombie in front in lane {} should not be hit", i + 2));
	}
}

void TestSplitPea(Test& t)
{
	t.Start(DAY);
	t.Put(4, 2, SEED_SPLITPEA);
	std::vector<ZombieRef> z = { t.Zom(ZOMBIE_NORMAL, 2, ColX(5) + 20), t.Zom(ZOMBIE_NORMAL, 2, ColX(6)), t.Zom(ZOMBIE_NORMAL, 2, ColX(2)), t.Zom(ZOMBIE_NORMAL, 2, ColX(1)) };
	for (auto& x : z)
		t.Tough(x);
	auto aShots = t.CountShots(1200);
	static const char* kNames[] = { "front, near", "front, far", "behind, near", "behind, far" };
	for (int i = 0; i < 4; i++)
		t.Check(z[i]->mBodyHealth < 1000000, std::format("the fume should pass through and hit the zombie {}", kNames[i]));
	t.Equal(aShots[PROJECTILE_PEA], 0, "peas fired by the split pea");
}

void TestFume(Test& t)
{
	t.Start(NIGHT);
	t.Put(2, 2, SEED_FUMESHROOM);
	ZombieRef a = t.Zom(ZOMBIE_NORMAL, 2, ColX(4));
	ZombieRef b = t.Zom(ZOMBIE_NORMAL, 2, ColX(5));
	t.Tough(a);
	t.Tough(b);
	auto aShots = t.CountShots(1200);
	t.Check(aShots[PROJECTILE_PEA] >= 6, std::format("the fume-shroom should shoot peas (fired {})", aShots[PROJECTILE_PEA]));
	int aDamage = 1000000 - a->mBodyHealth;
	t.Check(aDamage > 0 && aDamage % 20 == 0 && aDamage <= 20 * std::max(aShots[PROJECTILE_PEA], 0), std::format("damage to the first zombie should be 20 a pea (total {})", aDamage));
	t.Equal(b->mBodyHealth, 1000000, "peas should stop at the first zombie; health of the second");
}

void TestStarfruit(Test& t)
{
	t.Start(DAY);
	t.Put(4, 2, SEED_STARFRUIT);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(1));
	ZombieRef y = t.Zom(ZOMBIE_NORMAL, 0, ColX(4));
	t.Tough(z);
	t.Tough(y);
	std::set<int> aAngles;
	auto aShots = t.CountShots(3000, &aAngles);
	t.Check(aShots[PROJECTILE_STAR] >= 60, std::format("stars fired in 30 seconds: {}", aShots[PROJECTILE_STAR]));
	t.Check(aAngles.size() >= 20, std::format("star directions should be random (saw {} of 36 ten-degree steps)", aAngles.size()));
}

void TestCabbage(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(1, 2, SEED_CABBAGEPULT);
	t.Equal(p->mLaunchRate, 450, "cabbage-pult launch rate");
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, 600);
	t.Tough(z);
	auto aShots = t.CountShots(9000);
	t.Between(aShots[PROJECTILE_CABBAGE], 19, 21, "cabbages in 90 seconds");
	t.Check(z->mBodyHealth < 1000000, "cabbages should hit");
}

void TestKernel(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(1, 2, SEED_KERNELPULT);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, 600);
	t.Tough(z);
	t.Equal(p->mLaunchRate, 600, "kernel-pult launch rate");
	int n = t.Until(3000, [&] { return z->mButteredCounter > 0; });
	t.Check(n >= 0, "butter should land on the zombie");
	int aStun = t.Until(600, [&] { return z->mButteredCounter == 0; });
	t.Between(aStun, 95, 105, "ticks the butter lasts");
	auto aShots = t.CountShots(9000);
	t.Equal(aShots[PROJECTILE_KERNEL], 0, "plain kernels fired");
	t.Between(aShots[PROJECTILE_BUTTER], 14, 16, "butters in 90 seconds");
}

void TestMelon(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(0, 2, SEED_MELONPULT);
	t.Equal(p->mLaunchRate, 6000, "melon-pult launch rate");
	ZombieRef a = t.Zom(ZOMBIE_NORMAL, 2, 500);
	ZombieRef r = t.Zom(ZOMBIE_REDEYE_GARGANTUAR, 4, 700);
	ZombieRef n = t.Zom(ZOMBIE_DOOR, 4, 690);
	ZombieRef b = t.Zom(ZOMBIE_FOOTBALL, 0, 600);
	int aNear = n.Total(), aFull = b.Total();
	int aPartial = 0;
	int aFirst = t.Until(1300, [&] { if (r.Alive() && r.Total() < 6000) aPartial++; return !r.Alive(); });
	t.Check(aFirst >= 0, "the first melon should kill the red-eyed gargantuar two lanes away");
	t.Equal(aPartial, 0, "ticks it was hurt but not dead (should be one hit)");
	t.Check(n.Alive() && n.Total() < aNear, "a zombie next to it should only be hurt");
	t.Check(b.Alive() && b.Total() == aFull && a.Alive() && a->mBodyHealth == 270, "zombies elsewhere should be ignored");
	int aSecond = t.Until(6500, [&] { return !b.Alive(); });
	t.Between(aSecond, 5700, 6300, "ticks until the second melon kills the football zombie through its helmet");
	t.Check(a.Alive(), "the weak zombie in the melon-pult's own lane should still be ignored");
}

// Melons do nothing at all to Dr. Zomboss
void TestMelonBoss(Test& t)
{
	t.Start(DAY);
	t.Put(0, 0, SEED_MARIGOLD);
	t.Run(5);
	t.Equal(t.CountZombies(ZOMBIE_BOSS), 1, "Dr. Zomboss on the lawn");
	t.mKeepSafe = true;
	bool aLoaded = false;
	unsigned int aMelon = 0;
	int n = t.Until(20000, [&] {
		// his RV and his zombies would get the melon-pult sooner or later
		if (!t.mBoard->GetTopPlantAt(0, 2, TOPPLANT_ONLY_NORMAL_POSITION) && t.mBoard->CanPlantAt(0, 2, SEED_MELONPULT) == PLANTING_OK)
			t.Put(0, 2, SEED_MELONPULT);
		Zombie* z = t.mBoard->GetBossZombie();
		// he only lowers his head for some 16 seconds: have a melon ready, whatever the last one was spent on
		if (z && z->mZombiePhase == PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT && !aLoaded)
			if (Plant* m = t.mBoard->GetTopPlantAt(0, 2, TOPPLANT_ONLY_NORMAL_POSITION); m && m->mSeedType == SEED_MELONPULT)
			{
				m->mLaunchCounter = 1;
				aLoaded = true;
			}
		if (z && z->mZombiePhase == PHASE_BOSS_IDLE)
			aLoaded = false;
		for (Projectile* q : t.mBoard->mProjectiles)
			if (z && !q->mDead && q->mProjectileType == PROJECTILE_MELON && t.mBoard->ZombieTryToGet(q->mTargetZombieID) == z)
				aMelon = t.mBoard->mProjectiles.DataArrayGetID(q);
		Projectile* q = aMelon ? t.mBoard->mProjectiles.DataArrayTryToGet(aMelon) : nullptr;
		return !z || (aMelon && (!q || q->mDead)); // it has landed
	});
	t.Check(n >= 0 && aMelon, "a melon should be thrown at Dr. Zomboss once he lowers his head");
	t.Run(300);
	Zombie* z = t.mBoard->GetBossZombie();
	if (t.Check(z && !z->IsDeadOrDying(), "he should survive it"))
		t.Equal(z->mBodyMaxHealth - z->mBodyHealth, 0, "damage of one melon to him");
}

void TestCactus(Test& t)
{
	t.Start(DAY);
	PlantRef aBehind = t.Put(0, 2, SEED_SUNFLOWER);
	PlantRef c = t.Put(2, 2, SEED_CACTUS);
	PlantRef a = t.Put(4, 2, SEED_SUNFLOWER);
	PlantRef o = t.Put(4, 1, SEED_SUNFLOWER);
	t.Run(500);
	t.Check(a.Alive(), "nothing should happen before the cactus fires");
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, 700);
	t.Tough(z);
	t.Run(800);
	t.Check(!a.Alive(), "a plant in front of the cactus should be removed by the spikes");
	t.Check(c.Alive() && aBehind.Alive() && o.Alive(), "the cactus, the plant behind it and other lanes should be untouched");
	t.Check(z->mBodyHealth < 1000000, "the spikes should still hit the zombie");
}

void TestTorchwood(Test& t)
{
	t.Start(DAY);
	t.Put(1, 2, SEED_PEASHOOTER);
	t.Put(3, 2, SEED_TORCHWOOD);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, 650);
	t.Tough(z);
	bool aSnow = false, aFire = false;
	int n = t.Until(1500, [&] {
		for (Projectile* p : t.mBoard->mProjectiles)
			if (!p->mDead)
			{
				aSnow |= p->mProjectileType == PROJECTILE_SNOWPEA;
				aFire |= p->mProjectileType == PROJECTILE_FIREBALL;
			}
		return z->mBodyHealth < 1000000 && z->mChilledCounter > 0;
	});
	t.Check(aSnow && !aFire, std::format("the torchwood should make snow peas, not fire (snow {}, fire {})", aSnow, aFire));
	t.Check(n >= 0, "the zombie should be slowed");
	t.Between(z->GetSpeedUpFactor(), 1.0, 1.0, "speed factor after a torchwood pea");
}

// ---------------------------------------------------------------- mushrooms

void TestPuff(Test& t)
{
	t.Start(NIGHT);
	t.Put(2, 1, SEED_PUFFSHROOM);
	t.Run(300);
	bool aTip = t.mSawDave || t.mBoard->mDaveTipState != 0;
	t.Check(aTip, "Crazy Dave should say something about the puff-shroom");
	std::vector<ZombieRef> z = { t.Zom(ZOMBIE_NORMAL, 1, ColX(4)), t.Zom(ZOMBIE_FOOTBALL, 1, ColX(4) + 20) };
	std::vector<int> aHealth;
	for (auto& x : z)
		aHealth.push_back(x.Total());
	t.Run(1500);
	for (size_t i = 0; i < z.size(); i++)
		t.Check(z[i].Alive() && z[i].Total() == aHealth[i], std::format("the puff-shroom should not hurt zombie type {}", z[i].mType));

	t.Put(2, 3, SEED_PUFFSHROOM);
	t.Put(2, 4, SEED_PUFFSHROOM);
	ZombieRef g = t.Zom(ZOMBIE_GARGANTUAR, 3, ColX(4));
	ZombieRef r = t.Zom(ZOMBIE_REDEYE_GARGANTUAR, 4, ColX(4));
	int aFull = g.Total(), aPartial = 0;
	int n = t.Until(1000, [&] { if (g.Alive() && g.Total() < aFull) aPartial++; return !g.Alive() && !r.Alive(); });
	t.Check(n >= 0, "gargantuars should die to the puff-shroom");
	t.Equal(aPartial, 0, "ticks a gargantuar was hurt but not dead (should be one hit)");
}

void TestSeaShroom(Test& t)
{
	t.Start(POOL);
	PlantRef p = t.Put(2, 2, SEED_SEASHROOM);
	p->SetSleeping(false);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(4));
	t.Run(100);
	Test::SetSpeed(z, 0); // it picks a new speed after getting into the water
	int aHealth = z.Total();
	t.Run(1500);
	t.Check(z.Alive() && z.Total() == aHealth, "the sea-shroom should not hurt a normal zombie");
	t.Check(p.Alive(), "the sea-shroom should still be there");
	z->DieNoLoot();
	ZombieRef g = t.Zom(ZOMBIE_GARGANTUAR, 2, ColX(4));
	t.Check(t.Until(1000, [&] { return !g.Alive(); }) >= 0, "a gargantuar should die to the sea-shroom");
}

void TestSunShroom(Test& t)
{
	t.Start(NIGHT);
	int aSun = t.TotalSun(), aMost = aSun;
	PlantRef p = t.Put(2, 2, SEED_SUNSHROOM);
	int n = t.Until(500, [&] { aMost = std::max(aMost, t.TotalSun()); return !p.Alive(); });
	t.Check(n >= 0, "the sun-shroom should disappear");
	t.Run(5);
	aMost = std::max(aMost, t.TotalSun());
	t.Equal(aMost - aSun, 75, "sun given by the sun-shroom");
}

void TestSunShroomDay(Test& t)
{
	t.Start(DAY);
	int aSun = t.TotalSun();
	PlantRef p = t.Put(2, 2, SEED_SUNSHROOM);
	t.Run(500);
	// The spec does not say what happens by day: either it sleeps, or it pays out and leaves.
	int aGain = t.TotalSun() - aSun;
	t.Check(p.Alive() ? aGain == 0 : aGain <= 75, std::format("by day: alive {}, sun gained {}", p.Alive(), aGain));
}

void TestHypno(Test& t)
{
	t.Start(NIGHT);
	t.Put(5, 2, SEED_HYPNOSHROOM);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(5) + 60, 0.3f);
	t.Tough(z);
	t.Check(t.Until(1500, [&] { return z->mMindControlled; }) >= 0, "the zombie should be hypnotised");
	int n = t.Until(3000, [&] { return !z->mMindControlled; });
	t.Between(n, 480, 520, "ticks the hypnosis lasts");
	if (n < 0)
		return;
	t.Run(5);
	t.Between(z->GetSpeedUpFactor(), 2.95, 3.05, "speed factor after the hypnosis");
	float x = z->mPosX;
	t.Run(200);
	t.Between(x - z->mPosX, 60, 400, "distance walked towards the house in 2 seconds at triple speed");
	Test::SetSpeed(z, 0);
	t.Run(3000);
	t.Between(z->GetSpeedUpFactor(), 2.95, 3.05, "the speed-up should be permanent");
}

void TestScaredy(Test& t)
{
	t.Start(NIGHT);
	PlantRef p = t.Put(2, 2, SEED_SCAREDYSHROOM);
	ZombieRef f = t.Zom(ZOMBIE_NORMAL, 2, 760);
	t.Tough(f);
	t.Run(400);
	t.Check(p->mState == STATE_READY, "a zombie far away should not scare it");
	t.Check(f->mBodyHealth < 1000000, "it should shoot a zombie far away");
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, p->mX + 150 - 36); // 150 away; the normal limit is 120
	t.Tough(z);
	t.Run(300);
	t.Check(p->mState == STATE_SCAREDYSHROOM_LOWERING || p->mState == STATE_SCAREDYSHROOM_SCARED, "a zombie 150 away should scare it (the normal range is 120)");
	z->DieNoLoot();
	t.Run(600);
	t.Check(p->mState == STATE_READY, "it should come back up when the zombie is gone");
}

void TestIce(Test& t)
{
	t.Start(NIGHT);
	PlantRef p = t.Put(0, 1, SEED_PEASHOOTER);
	PlantRef s = t.Put(0, 4, SEED_SUNFLOWER);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 1, 700, 0.3f);
	ZombieRef y = t.Zom(ZOMBIE_PAIL, 3, 600, 0.3f);
	t.Tough(z);
	PlantRef ice = t.Put(4, 2, SEED_ICESHROOM);
	t.Check(t.Until(1000, [&] { return !ice.Alive(); }) >= 0, "the ice-shroom should go off");
	t.Run(250); // peas already in the air
	float x1 = z->mPosX, x2 = y->mPosX;
	int aHealth = z->mBodyHealth, aSun = t.TotalSun();
	bool aMoreSun = false;
	std::map<int, int> aShots;
	int aZombies = t.CountAllZombies();
	for (int i = 0; i < 28; i++)
	{
		for (auto& [k, n] : t.CountShots(100))
			aShots[k] += n;
		aMoreSun |= t.TotalSun() > aSun;
		if (i == 10)
		{
			t.mWaves = true;
			t.mBoard->mZombieCountDown = 3;
			t.Run(5);
			t.mWaves = false;
			t.Check(t.CountAllZombies() > aZombies, "new zombies should still come while everything is frozen");
			for (Zombie* aNew : t.mBoard->mZombies) // or they would stop the peas later
				if (!aNew->mDead && aNew != z.TryGet() && aNew != y.TryGet())
					aNew->DieNoLoot();
		}
	}
	t.Run(2700); // about 58 seconds after the freeze
	t.Between(std::abs(z->mPosX - x1) + std::abs(y->mPosX - x2), 0, 1, "distance frozen zombies walked");
	t.Equal(aShots[PROJECTILE_PEA], 0, "peas fired while frozen");
	t.Equal(z->mBodyHealth, aHealth, "zombie health while everything is frozen");
	t.Check(!aMoreSun, "a frozen sunflower should not make sun");
	t.Check(p.Alive() && s.Alive(), "plants should survive the freeze");
	int aThawedPeas = t.CountShots(900)[PROJECTILE_PEA];
	t.Check(z->mPosX < x1 - 2 && y->mPosX < x2 - 2, "zombies should walk again after a minute");
	t.Check(aThawedPeas > 0, "plants should shoot again after a minute");
	t.Check(z->mBodyHealth < aHealth, "peas should hurt the zombie again after a minute");
}

void TestCoffee(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(1, 2, SEED_FUMESHROOM);
	t.Check(p->mIsAsleep, "a fume-shroom should sleep by day");
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(4));
	t.Tough(z);
	t.Run(50);
	t.Put(1, 2, SEED_INSTANT_COFFEE);
	t.Check(t.Until(1000, [&] { return !p->mIsAsleep; }) >= 0, "coffee should wake the plant");
	int aShots = 0, aTicks = 0, aLast = 0;
	int n = t.Until(4000, [&] {
		if (p->mShootingCounter > aLast && aTicks < 1500) aShots++;
		aLast = p->mShootingCounter;
		aTicks++;
		return p->mIsAsleep;
	});
	t.Between(aShots, 17, 23, "shots in the first 15 seconds at double speed");
	t.Between(n, 2850, 3150, "ticks until the plant falls asleep again");
	if (n < 0)
		return;
	t.Run(200);
	int aHealth = z->mBodyHealth;
	t.Run(1000);
	t.Equal(z->mBodyHealth, aHealth, "zombie health once the plant is asleep again");
}

// ---------------------------------------------------------------- field plants

void TestChomper(Test& t)
{
	t.Start(DAY);
	PlantRef p = t.Put(2, 2, SEED_CHOMPER);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(3), 0.0f);
	t.Check(t.Until(1000, [&] { return !z.Alive(); }) >= 0, "the chomper should eat the zombie");
	int n = t.Until(6000, [&] { return p->mState == STATE_READY; });
	t.Between(n, 2100, 2500, "ticks until the chomper can bite again");
}

void TestGraveBuster(Test& t)
{
	t.Start(NIGHT);
	t.mBoard->mEnableGraveStones = true;
	t.mBoard->AddAGraveStone(6, 2);
	PlantRef p = t.Put(6, 2, SEED_GRAVEBUSTER);
	t.Check(t.Until(1500, [&] { return !p.Alive(); }) >= 0, "the grave buster should finish");
	t.Check(t.mBoard->GetGraveStoneAt(6, 2) == nullptr, "the grave should be gone");
}

void TestLilyPad(Test& t)
{
	t.Start(POOL);
	for (int i = 0; i < 100; i++)
	{
		PlantRef p = t.Put(i % 9, 2, SEED_LILYPAD);
		t.Run(1);
		p->Die();
		t.Run(1);
	}
	t.Equal(t.CountGargs(), 0, "gargantuars from 100 lily pads");
}

void TestFlowerPot(Test& t)
{
	t.Start(ROOF);
	int aGargs = 0;
	for (int i = 0; i < 3000; i++)
	{
		PlantRef p = t.Put(i % 9, i % 5, SEED_FLOWERPOT);
		t.Run(1);
		for (Zombie* z : t.mBoard->mZombies)
			if (!z->mDead)
			{
				aGargs += z->mZombieType == ZOMBIE_GARGANTUAR || z->mZombieType == ZOMBIE_REDEYE_GARGANTUAR;
				z->DieNoLoot();
			}
		if (p.Alive())
			p->Die();
	}
	t.Between(aGargs, 12, 52, "gargantuars from 3000 flower pots at 1%"); // 30 expected, +-4 standard deviations at worst
}

void TestKelp(Test& t)
{
	t.Start(POOL);
	PlantRef k = t.Put(4, 2, SEED_TANGLEKELP);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(6), 0.3f);
	int aHealth = z.Total();
	t.Check(t.Until(3000, [&] { return !k.Alive(); }) >= 0, "the tangle kelp should grab the zombie and be used up");
	t.Run(20);
	if (!t.Check(z.Alive(), "the zombie should survive the tangle kelp"))
		return;
	t.Between(z->mPosX, 730, 830, "zombie position after the tangle kelp");
	t.Equal(z->mRow, 2, "zombie lane after the tangle kelp");
	t.Equal(z.Total(), aHealth, "zombie health after the tangle kelp");
	float x = z->mPosX;
	t.Run(1500);
	t.Check(z.Alive() && z->mPosX < x - 50, "the zombie should walk in again");
	t.Check(z->mInPool, "the zombie should swim again");
	PlantRef k2 = t.Put(4, 2, SEED_TANGLEKELP);
	t.Check(t.Until(3000, [&] { return !k2.Alive(); }) >= 0, "a second tangle kelp should be able to grab the same zombie");
}

void TestSpikeweed(Test& t)
{
	t.Start(DAY);
	t.Put(5, 2, SEED_SPIKEWEED);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, ColX(6), 0.3f);
	t.Tough(z);
	t.Check(t.Until(1500, [&] { return z->GetSpeedUpFactor() > 1.0f; }) >= 0, "the spikeweed should speed the zombie up");
	t.Between(z->GetSpeedUpFactor(), 1.45, 1.55, "speed factor on the spikeweed");
	z->mPosX = 780; // off the spikes
	z->mX = 780;
	Test::SetSpeed(z, 0);
	t.Run(5);
	int n = t.Until(1000, [&] { return z->GetSpeedUpFactor() == 1.0f; });
	t.Between(n, 250, 310, "ticks the speed-up lasts after leaving the spikes");
}

void TestPlantern(Test& t)
{
	t.Start(FOG);
	t.Until(5000, [&] { return t.mBoard->mFogBlownCountDown == 0; });
	t.Put(7, 1, SEED_PLANTERN);
	t.Run(600);
	auto& f = t.mBoard->mGridCelFog;
	t.Between(f[7][1], 0, 20, "fog on the plantern's own tile");
	for (auto [x, y] : { std::pair{ 6, 1 }, { 8, 1 }, { 7, 0 }, { 7, 2 }, { 8, 2 }, { 6, 0 } })
		t.Between(f[x][y], 200, 255, std::format("fog on tile {},{} next to the plantern", x + 1, y + 1));
}

void TestBlover(Test& t)
{
	t.Start(FOG);
	Board* b = t.mBoard;
	t.Until(5000, [&] { return b->mFogBlownCountDown == 0; });
	t.Run(300);
	auto aFoggy = [&] { return b->mFogOffset < 80.0f && b->mGridCelFog[8][2] > 180; };
	t.Check(aFoggy(), "the fog should be there first");
	ZombieRef z = t.Zom(ZOMBIE_BALLOON, 1, 600, 0.3f);
	ZombieRef n = t.Zom(ZOMBIE_NORMAL, 4, 700);
	PlantRef p = t.Put(1, 1, SEED_BLOVER);
	int a = t.Until(600, [&] { return !aFoggy(); });
	t.Check(a >= 0, "the blover should blow the fog away");
	int aBack = t.Until(6000, [&] { return aFoggy(); });
	t.Between(aBack, 300, 750, "ticks until the fog is back");
	t.Check(!z.Alive(), "the balloon zombie should be blown away");
	t.Check(n.Alive(), "a normal zombie should not be blown away");
	t.Check(!p.Alive(), "the blover should be used up");
}

void TestUmbrella(Test& t)
{
	t.Start(ROOF);
	t.mBoard->mEnableGraveStones = false;
	std::vector<PlantRef> aPlants;
	auto aPot = [&](int c, int r, SeedType s) { t.mBoard->NewPlant(c, r, SEED_FLOWERPOT); PlantRef p = t.Put(c, r, s); aPlants.push_back(p); return p; };
	aPot(1, 2, SEED_UMBRELLA);
	PlantRef aTarget = aPot(0, 2, SEED_SUNFLOWER);
	for (int aRow : { 0, 4 })
		for (int aCol : { 3, 4 })
			aPot(aCol, aRow, SEED_SUNFLOWER);
	auto aLost = [&] {
		int n = 0;
		for (Plant* p : t.mBoard->mPlants) if (!p->mDead) n += p->mPlantMaxHealth - p->mPlantHealth;
		for (auto& p : aPlants) if (!p.Alive()) n += 300;
		return n;
	};
	ZombieRef z = t.Zom(ZOMBIE_CATAPULT, 2, 640);
	int aBalls = 0;
	bool aSeen = false;
	int n = t.Until(5000, [&] {
		bool aNow = false;
		for (Projectile* p : t.mBoard->mProjectiles) aNow |= !p->mDead && p->mProjectileType == PROJECTILE_BASKETBALL;
		if (aNow && !aSeen) aBalls++;
		aSeen = aNow;
		return aLost() > 0;
	});
	t.Check(aBalls > 0, "the catapult should throw basketballs");
	t.Check(n >= 0, "a repelled basketball should land on a random plant");
}

void TestUmbrellaBungee(Test& t)
{
	t.Start(DAY);
	PlantRef u = t.Put(4, 2, SEED_UMBRELLA);
	PlantRef s = t.Put(5, 2, SEED_PEASHOOTER);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 0, 700);
	z->DieNoLoot();
	Zombie* b = t.mBoard->AddZombieInRow(ZOMBIE_BUNGEE, 2, 0);
	ZombieRef r = t.Ref(b);
	t.Check(t.Until(3000, [&] { Zombie* p = r.TryGet(); return !p || p->mDead; }) >= 0, "the bungee zombie should leave");
	t.Check(u.Alive() && s.Alive(), "the umbrella leaf should save the plants from the bungee zombie");
}

void TestMarigold(Test& t)
{
	t.Start(DAY);
	PlantRef aFar = t.Put(0, 0, SEED_WALLNUT);
	t.Put(2, 2, SEED_MARIGOLD);
	t.Run(5);
	t.Equal(t.CountZombies(ZOMBIE_BOSS), 1, "Dr. Zomboss after planting a marigold");
	t.mKeepSafe = true;
	t.mDrawEvery = 200;
	t.Run(12000);
	t.Check(t.CountZombies(ZOMBIE_BOSS) <= 1, "no more bosses should appear by themselves");
	for (Zombie* z : t.mBoard->mZombies)
		if (z->mZombieType == ZOMBIE_BOSS && !z->mDead)
		{
			z->TakeDamage(1000000, 0U);
			break;
		}
	t.Run(3000);
	t.Equal(t.CountZombies(ZOMBIE_BOSS), 0, "bosses after killing it");
	t.Check(!t.mBoard->mLevelAwardSpawned, "killing the boss should not end a normal level early");
}

// ---------------------------------------------------------------- saving

void TestSave(Test& t)
{
	t.Start(NIGHT);
	PlantRef p = t.Put(1, 1, SEED_PEASHOOTER);
	PlantRef f = t.Put(1, 3, SEED_FUMESHROOM);
	t.Put(2, 3, SEED_WALLNUT);
	ZombieRef z = t.Zom(ZOMBIE_PAIL, 1, 600, 0.3f);
	ZombieRef y = t.Zom(ZOMBIE_NORMAL, 3, 650, 0.3f);
	t.Run(300);
	Projectile* q = t.mBoard->AddProjectile(300, 200, 0, 4, PROJECTILE_BASKETBALL);
	unsigned int aQ = t.mBoard->mProjectiles.DataArrayGetID(q);
	q->mSourceCol = 3;
	q->mRicochet = true;
	f->mOverclockCounter = 1234;
	z->ApplySpeedUp(3.0f, -1);
	y->ApplySpeedUp(1.5f, 250);
	y->mHypnoCounter = 321;
	t.mBoard->mPlantFreezeCounter = 77;
	t.mBoard->mDaveTipState = -1; // already shown (saving while Dave is up ends the tip)
	Board* b = t.mBoard;
	struct Snap { int mPlants, mZombies, mSun, mPH, mZH; float mZX; uint32_t mMain; } s =
		{ t.CountPlants(), t.CountAllZombies(), b->mSunMoney, p->mPlantHealth, z.Total(), z->mPosX, b->mMainCounter };

	std::string aFile = Sexy::GetAppDataPath("userdata/trolltest.v4");
	b->SaveGame(aFile);
	t.mApp->MakeNewBoard();
	b = t.mBoard = t.mApp->mBoard;
	if (!t.Check(b->LoadGame(aFile), "the saved game should load"))
		return;
	p.mBoard = f.mBoard = z.mBoard = y.mBoard = b;
	t.Equal(t.CountPlants(), s.mPlants, "plants after loading");
	t.Equal(t.CountAllZombies(), s.mZombies, "zombies after loading");
	t.Equal(b->mSunMoney, s.mSun, "sun after loading");
	t.Equal(static_cast<int>(b->mMainCounter), static_cast<int>(s.mMain), "level time after loading");
	t.Equal(p->mPlantHealth, s.mPH, "plant health after loading");
	t.Equal(z.Total(), s.mZH, "zombie health after loading");
	t.Between(z->mPosX, s.mZX - 0.01, s.mZX + 0.01, "zombie position after loading");
	t.Equal(f->mOverclockCounter, 1234, "coffee time left");
	t.Equal(z->mSpeedUpCounter, -1, "permanent speed-up");
	t.Between(z->GetSpeedUpFactor(), 3, 3, "permanent speed factor");
	t.Equal(y->mSpeedUpCounter, 250, "timed speed-up");
	t.Between(y->GetSpeedUpFactor(), 1.5, 1.5, "timed speed factor");
	t.Equal(y->mHypnoCounter, 321, "hypnosis time left");
	t.Equal(b->mPlantFreezeCounter, 77, "plant freeze time left");
	t.Equal(b->mDaveTipState, -1, "Crazy Dave tip state");
	q = b->mProjectiles.DataArrayTryToGet(aQ);
	if (t.Check(q != nullptr, "projectile after loading"))
	{
		t.Equal(q->mSourceCol, 3, "projectile source column");
		t.Check(q->mRicochet, "projectile ricochet flag");
	}
	t.mApp->mGameScene = GameScenes::SCENE_PLAYING;
	t.mKeepSafe = true;
	t.Run(1500);
}

// Crazy Dave explains the puff-shrooms once per player, whatever the level
void TestDaveOnce(Test& t)
{
	t.Start(NIGHT);
	t.Put(2, 1, SEED_PUFFSHROOM);
	t.Run(1000);
	t.Check(t.mSawDave, "Crazy Dave should explain the first puff-shroom");
	t.Check(t.mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF, "he should leave by himself");
	t.mSawDave = false;
	t.Put(2, 2, SEED_PUFFSHROOM);
	t.Run(300);
	t.Check(!t.mSawDave, "he should not come back in the same level");
	t.Start(NIGHT);
	t.Put(2, 1, SEED_PUFFSHROOM);
	t.Run(300);
	t.Check(!t.mSawDave, "he should not come back in a new level");
	int aCoins = t.mApp->mPlayerInfo->mCoins;
	t.mApp->mPlayerInfo->mSeenPuffTip = 0;
	t.mApp->mPlayerInfo->LoadDetails();
	t.Check(t.mApp->mPlayerInfo->mSeenPuffTip == 1, "the saved profile should remember it");
	t.Equal(t.mApp->mPlayerInfo->mCoins, aCoins, "coins in the saved profile");

	// a profile from before the tip was remembered is one byte shorter
	PlayerInfo* i = t.mApp->mPlayerInfo;
	i->mCoins = 123;
	i->mZombatarCreatedBefore = 1;
	i->SaveDetails();
	std::filesystem::path aFile = Sexy::GetAppDataPath(std::format("userdata/user{}.dat", i->mId));
	std::filesystem::resize_file(aFile, std::filesystem::file_size(aFile) - 1);
	i->mCoins = 0;
	i->LoadDetails();
	t.Check(i->mCoins == 123 && i->mZombatarCreatedBefore == 1 && i->mSeenPuffTip == 0, "an older profile should still load completely");
}

// Mowers clear the first tile only, then vanish
void TestLawnMower(Test& t)
{
	for (Stage aStage : { DAY, POOL, ROOF })
	{
		t.mApp->mPlayerInfo->mPurchases[STORE_ITEM_POOL_CLEANER] = 1;
		t.Start(aStage);
		int aRow = 2;
		const char* aName = aStage == DAY ? "lawn mower" : aStage == POOL ? "pool cleaner" : "roof cleaner";
		LawnMower* m = t.mBoard->mLawnMowers.DataArrayAlloc();
		m->LawnMowerInitialize(aRow);
		m->mPosX = -21.0f;
		unsigned int aId = t.mBoard->mLawnMowers.DataArrayGetID(m);
		auto aGone = [&] { LawnMower* p = t.mBoard->mLawnMowers.DataArrayTryToGet(aId); return !p || p->mDead; };
		PlantRef p = t.Put(2, aRow, aStage == POOL ? SEED_LILYPAD : aStage == ROOF ? SEED_FLOWERPOT : SEED_WALLNUT);
		ZombieRef aFar = t.Zom(ZOMBIE_NORMAL, aRow, ColX(3));
		t.Run(100);
		t.Check(!aGone(), std::format("the {} should wait for a zombie", aName));
		ZombieRef aFirst = t.Zom(ZOMBIE_NORMAL, aRow, -20);
		ZombieRef aSecond = t.Zom(ZOMBIE_PAIL, aRow, 25);
		ZombieRef aBehind = t.Zom(ZOMBIE_NORMAL, aRow, 180);
		aFar->DieNoLoot();
		t.mKeepSafe = true;
		t.Check(t.Until(200, aGone) >= 0, std::format("the {} should vanish after the first tile", aName));
		t.Run(100);
		t.Check(!aFirst.Alive() && !aSecond.Alive(), std::format("the {} should clear the first tile", aName));
		t.Check(aBehind.Alive(), std::format("the {} should not reach a zombie further on", aName));
		t.mKeepSafe = false;
	}
}

// Shoveling with the mouse leaves a crater that blocks planting for a while
void TestShovel(Test& t)
{
	for (Stage aStage : { DAY, POOL, ROOF })
	{
		t.Start(aStage);
		Board* b = t.mBoard;
		const char* aName = aStage == DAY ? "grass" : aStage == POOL ? "pool" : "roof";
		if (aStage != DAY)
			t.Put(3, 2, aStage == POOL ? SEED_LILYPAD : SEED_FLOWERPOT);
		PlantRef p = t.Put(3, 2, SEED_PEASHOOTER);
		t.Run(10);
		b->MouseDownWithTool(p->mX + 40, p->mY + 40, 1, CursorType::CURSOR_TYPE_SHOVEL);
		t.Run(2);
		t.Check(!p.Alive(), std::format("{}: the shovel should remove the plant", aName));
		t.Check(b->GetCraterAt(3, 2) != nullptr, std::format("{}: a crater should be left", aName));
		t.Check(b->GetTopPlantAt(3, 2, TOPPLANT_ANY) == nullptr, std::format("{}: nothing should be left on the tile", aName));
		t.Check(b->CanPlantAt(3, 2, SEED_PEASHOOTER) == PLANTING_NOT_ON_CRATER, std::format("{}: nothing can be planted in it", aName));
		t.Check(b->CanPlantAt(4, 2, aStage == POOL ? SEED_LILYPAD : aStage == ROOF ? SEED_FLOWERPOT : SEED_PEASHOOTER) == PLANTING_OK, std::format("{}: the next tile is still fine", aName));
	}
	t.Start(DAY);
	t.Run(10);
	t.mBoard->MouseDownWithTool(400, 300, 1, CursorType::CURSOR_TYPE_SHOVEL);
	int n = 0;
	for (GridItem* g : t.mBoard->mGridItems)
		n += !g->mDead;
	t.Equal(n, 0, "craters after digging where nothing grows");
	PlantRef p = t.Put(5, 1, SEED_WALLNUT);
	t.mBoard->MouseDownWithTool(p->mX + 40, p->mY + 40, 1, CursorType::CURSOR_TYPE_SHOVEL);
	t.Run(17900);
	t.Check(t.mBoard->GetCraterAt(5, 1) != nullptr, "the crater should last three minutes");
	t.Run(200);
	t.Check(t.mBoard->GetCraterAt(5, 1) == nullptr, "and then disappear");
}

// Doom-shroom in a level with a pool: football zombies in the water too
void TestDoomPool(Test& t)
{
	t.Start(POOL);
	std::vector<PlantRef> aPlants = { t.Put(1, 0, SEED_SUNFLOWER), t.Put(1, 5, SEED_WALLNUT), t.Put(6, 2, SEED_LILYPAD), t.Put(6, 3, SEED_LILYPAD) };
	aPlants.push_back(t.Put(6, 2, SEED_PEASHOOTER));
	std::vector<ZombieRef> aZombies;
	for (int aRow = 0; aRow < 6; aRow++)
		aZombies.push_back(t.Zom(ZOMBIE_NORMAL, aRow, 640));
	PlantRef d = t.Put(3, 1, SEED_DOOMSHROOM);
	d->SetSleeping(false);
	t.Check(t.Until(1000, [&] { return !d.Alive(); }) >= 0, "the doom-shroom should go off");
	t.Run(20);
	t.Equal(static_cast<int>(std::ranges::count_if(aPlants, [](auto& p) { return p.Alive(); })), 0, "plants left after the blast");
	t.Equal(static_cast<int>(std::ranges::count_if(aZombies, [](auto& z) { return z.Alive(); })), 0, "old zombies left after the blast");
	for (int aRow = 0; aRow < 6; aRow++)
	{
		bool aPool = t.mBoard->mPlantRow[aRow] == PLANTROW_POOL;
		t.Equal(t.CountZombies(ZOMBIE_FOOTBALL, aRow), 1, std::format("football zombies in {} lane {}", aPool ? "pool" : "land", aRow + 1));
	}
	t.mKeepSafe = true;
	int aSwum = 0;
	t.Until(1500, [&] {
		int n = 0;
		for (Zombie* z : t.mBoard->mZombies)
			n += !z->mDead && z->mZombieType == ZOMBIE_FOOTBALL && z->mInPool;
		aSwum = std::max(aSwum, n);
		return aSwum == 2;
	});
	t.Equal(aSwum, 2, "football zombies swimming");
}

// Snow peas speed zombies up, unless they went through a torchwood
void TestSnowPeaTorchwood(Test& t)
{
	t.Start(DAY);
	t.Put(1, 2, SEED_SNOWPEA);
	t.Put(3, 2, SEED_TORCHWOOD);
	ZombieRef z = t.Zom(ZOMBIE_NORMAL, 2, 650, 0.3f);
	t.Put(1, 4, SEED_SNOWPEA);
	ZombieRef y = t.Zom(ZOMBIE_NORMAL, 4, 650, 0.3f);
	t.Tough(z);
	t.Tough(y);
	t.Check(t.Until(1500, [&] { return z->mBodyHealth < 1000000 && y->mBodyHealth < 1000000; }) >= 0, "both snow peas should hit");
	t.Run(2);
	t.Check(z->mChilledCounter > 0, "through the torchwood: the zombie should be slowed");
	t.Between(z->GetSpeedUpFactor(), 1.0, 1.0, "through the torchwood: speed factor");
	t.Equal(y->mChilledCounter, 0, "without a torchwood: chill");
	t.Between(y->GetSpeedUpFactor(), 1.45, 1.55, "without a torchwood: speed factor");
}

void PlayFullLevel(Test& t)
{
	LawnApp* a = t.mApp;
	a->mPlayerInfo->mLevel = 8;
	a->mPlayerInfo->mFinishedAdventure = 0;
	t.mNatural = true;
	t.mSpeedScale = 2.0;
	a->PreNewGame(GameMode::GAMEMODE_ADVENTURE, false);
	Board* b = t.mBoard = a->mBoard;

	auto aWait = [&](int theMax, const std::function<bool()>& theDone) {
		for (int i = 0; i < theMax; i++)
		{
			if (theDone())
				return true;
			t.Tick();
		}
		return theDone();
	};
	if (!t.Check(aWait(4000, [&] { return b->mCutScene->mSeedChoosing; }), "the seed choice should open"))
		return;
	aWait(50, [] { return false; });
	SeedChooserScreen* s = a->mSeedChooserScreen.get();
	int aBank = b->mSeedBank->mNumPackets;
	const SeedType aWanted[] = { SEED_SUNFLOWER, SEED_PEASHOOTER, SEED_WALLNUT, SEED_CHERRYBOMB, SEED_POTATOMINE, SEED_CHOMPER, SEED_SNOWPEA };
	for (int i = 0; i < aBank && i < static_cast<int>(std::size(aWanted)); i++)
	{
		ChosenSeed& c = s->mChosenSeeds[aWanted[i]];
		t.Click(s->mX + c.mX + 25, s->mY + c.mY + 35);
		aWait(40, [] { return false; });
	}
	t.Equal(s->mSeedsInBank, aBank, "seed packets picked by clicking");
	t.Click(s->mX + s->mStartButton->mX + s->mStartButton->mWidth / 2, s->mY + s->mStartButton->mY + s->mStartButton->mHeight / 2);
	if (!t.Check(aWait(3000, [&] { return a->mGameScene == GameScenes::SCENE_PLAYING; }), "the level should start after clicking the start button"))
		return;

	int aPlanted = 0, aSunPicked = 0, aFlowers = 0;
	bool aChecked = false;
	auto aCount = [&](int theRow, SeedType theSeed) {
		int n = 0;
		for (Plant* p : b->mPlants)
			n += !p->mDead && p->mRow == theRow && p->mSeedType == theSeed;
		return n;
	};
	// Buys and plants with two clicks. False if it was not possible right now.
	auto aPlant = [&](SeedType theSeed, int theCol, int theRow) {
		SeedPacket* k = nullptr;
		for (int i = 0; i < aBank; i++)
			if (b->mSeedBank->mSeedPackets[i].mPacketType == theSeed)
				k = &b->mSeedBank->mSeedPackets[i];
		int aCost = Plant::GetCost(theSeed, SEED_NONE);
		if (!k || !k->mActive || b->mSunMoney < aCost || b->CanPlantAt(theCol, theRow, theSeed) != PLANTING_OK)
			return false;
		int aBefore = b->mSunMoney;
		t.Click(b->mX + b->mSeedBank->mX + k->mX + k->mOffsetX + 25, b->mY + b->mSeedBank->mY + k->mY + 35);
		t.Click(b->mX + b->GridToPixelX(theCol, theRow) + 40, b->mY + b->GridToPixelY(theCol, theRow) + 40);
		if (!b->GetTopPlantAt(theCol, theRow, TOPPLANT_ONLY_NORMAL_POSITION))
			return false;
		aPlanted++;
		if (!aChecked)
		{
			aChecked = true;
			t.Equal(aBefore - b->mSunMoney, aCost, "sun paid for the first plant");
			t.Check(!k->mActive && k->mRefreshing, "its seed packet should be recharging");
		}
		return true;
	};
	auto aStep = [&] {
		for (Coin* c : b->mCoins)
			if (!c->mDead && !c->mIsBeingCollected && (c->IsSun() || c->IsMoney() || c->mType == COIN_FINAL_SEED_PACKET || c->IsLevelAward()))
			{
				aSunPicked += c->IsSun();
				t.Click(b->mX + static_cast<int>(c->mPosX) + c->mWidth / 2, b->mY + static_cast<int>(c->mPosY) + c->mHeight / 2);
				return;
			}
		// lanes with zombies first
		for (Zombie* z : b->mZombies)
		{
			if (z->IsDeadOrDying() || z->mRow < 0 || z->mRow > 4)
				continue;
			int n = aCount(z->mRow, SEED_PEASHOOTER);
			if (n < 2)
			{
				for (int c = 2; c < 5; c++)
					if (aPlant(SEED_PEASHOOTER, c, z->mRow))
						return;
				if (n == 0)
					return; // save up
			}
			if (!aCount(z->mRow, SEED_WALLNUT) && aPlant(SEED_WALLNUT, 5, z->mRow))
				return;
		}
		aFlowers = 0;
		for (int y = 0; y < 5; y++)
			aFlowers += aCount(y, SEED_SUNFLOWER);
		for (int x = 0; x < 2 && aFlowers < 8; x++)
			for (int y : { 2, 1, 3, 0, 4 })
				if (aPlant(SEED_SUNFLOWER, x, y))
					return;
		if (aFlowers >= 5)
			for (int x = 2; x < 5; x++)
				for (int y : { 2, 1, 3, 0, 4 })
					if (aPlant(SEED_PEASHOOTER, x, y))
						return;
	};
	bool aWon = false, aPrize = false;
	int i = 0;
	for (; i < 60000 && !aWon; i++)
	{
		t.Tick();
		aWon = a->mPlayerInfo->mLevel == 9;
		if (aWon || a->mBoard != b)
			break;
		if (a->mGameScene != GameScenes::SCENE_PLAYING)
			throw LevelLost(std::format("lost the level (scene {}) after wave {} of {}", static_cast<int>(a->mGameScene), b->mCurrentWave, b->mNumWaves));
		aPrize |= b->mLevelAwardSpawned;
		if (i % 15 == 0)
			aStep();
	}
	t.mBoard = a->mBoard;
	t.Check(aPrize, "the level prize should drop after the last wave");
	t.Check(aSunPicked > 0 && aPlanted >= 10, std::format("sun picked up and plants bought by clicking ({} sun, {} plants)", aSunPicked, aPlanted));
	t.Check(aWon, "the player should move on to the next level");
}

// A whole level the way a new player plays it: seed choice, sun, planting and the prize, all with mouse clicks.
// This simple player loses about one game in seven since mowers clear a single tile, so it gets a few tries.
void TestFullLevel(Test& t)
{
	t.mApp->mAppRandSeed = static_cast<int>(gSeed);
	Sexy::SRand(gSeed);
	for (int aTry = 1; ; aTry++)
	{
		try
		{
			PlayFullLevel(t);
			return;
		}
		catch (const LevelLost& e)
		{
			if (aTry == 5)
				throw;
			std::printf("note: full_level try %d: %s\n", aTry, e.what());
		}
	}
}

// ---------------------------------------------------------------- soak

void Soak(Test& t, Stage theStage)
{
	t.Start(theStage);
	t.mKeepSafe = true;
	t.mSpeedScale = 2.5;
	t.mDrawEvery = 100;
	Board* b = t.mBoard;
	t.mApp->mEasyPlantingCheat = true; // allow the upgrade plants without their base plant
	int aRows = b->StageHas6Rows() ? 6 : 5;
	std::set<int> aPlaced;
	int aBosses = 0;

	auto aTryPut = [&](SeedType s) {
		for (int i = 0; i < 40; i++)
		{
			int x = Sexy::Rand(9), y = Sexy::Rand(aRows);
			if (s == SEED_GRAVEBUSTER && b->CanAddGraveStoneAt(x, y) && !b->GetTopPlantAt(x, y, TOPPLANT_ANY))
				b->AddAGraveStone(x, y);
			if (b->IsPoolSquare(x, y) && s != SEED_LILYPAD && b->CanPlantAt(x, y, SEED_LILYPAD) == PLANTING_OK && !Plant::IsAquatic(s))
				b->AddPlant(x, y, SEED_LILYPAD);
			if (b->StageHasRoof() && s != SEED_FLOWERPOT && b->CanPlantAt(x, y, SEED_FLOWERPOT) == PLANTING_OK)
				b->AddPlant(x, y, SEED_FLOWERPOT);
			if (b->CanPlantAt(x, y, s) != PLANTING_OK)
				continue;
			// planting from a seed packet removes the plant that is being upgraded
			auto aClear = [&](int theX, PlantPriority theWhich) { if (Plant* p = b->GetTopPlantAt(theX, y, theWhich)) p->Die(); };
			if (!Plant::IsFlying(s) && s != SEED_PUMPKINSHELL && s != SEED_LILYPAD && s != SEED_FLOWERPOT)
				aClear(x, TOPPLANT_ONLY_NORMAL_POSITION);
			if (s == SEED_COBCANNON)
				aClear(x + 1, TOPPLANT_ONLY_NORMAL_POSITION);
			if (s == SEED_CATTAIL)
				aClear(x, TOPPLANT_ONLY_UNDER_PLANT);
			b->AddPlant(x, y, s);
			aPlaced.insert(s);
			return;
		}
	};
	auto aAddZombie = [&] {
		ZombieType aType = static_cast<ZombieType>(Sexy::Rand(NUM_ZOMBIE_TYPES));
		if (aType == ZOMBIE_BOSS || aType == ZOMBIE_DUCKY_TUBE || t.CountAllZombies() > 60)
			return;
		for (int i = 0; i < 12; i++)
		{
			int y = Sexy::Rand(aRows);
			if (b->RowCanHaveZombieType(y, aType))
			{
				b->AddZombieInRow(aType, y, 0);
				return;
			}
		}
	};

	int aNext = 0;
	for (int i = 0; i < 20000; i++)
	{
		if (i % 60 == 0)
		{
			SeedType s = static_cast<SeedType>(aNext++ % static_cast<int>(SEED_IMITATER));
			// every boss brings its own zombies; two over the whole run are enough
			if (s != SEED_MARIGOLD || aBosses++ < 2)
				aTryPut(s);
		}
		if (i % 150 == 0)
			aAddZombie();
		t.Run(1);
	}
	std::string aMissing;
	for (int s = 0; s < SEED_IMITATER; s++)
		if (!aPlaced.count(s) && !(b->StageHasRoof() && (s == SEED_SPIKEWEED || s == SEED_SPIKEROCK || s == SEED_GRAVEBUSTER)) &&
			!(!b->StageHasPool() && Plant::IsAquatic(static_cast<SeedType>(s))) &&
			!(b->StageIsNight() && s == SEED_INSTANT_COFFEE)) // nothing sleeps at night
			aMissing += " " + Plant::GetNameString(static_cast<SeedType>(s));
	t.Check(aMissing.empty(), "these plants were never placed:" + aMissing);
}

struct Scenario { const char* mName; void (*mRun)(Test&); };
const Scenario kScenarios[] = {
	{ "stats", TestStats }, { "control_sunflower", TestSunflower }, { "control_peashooter", TestPeashooter },
	{ "cherry_bomb", TestCherry }, { "doom_shroom", TestDoom }, { "jalapeno", TestJalapeno }, { "magnet_shroom", TestMagnet },
	{ "wall_nut", TestWallnut }, { "tall_nut", TestTallnut }, { "pumpkin", TestPumpkin }, { "squash", TestSquash },
	{ "potato_mine", TestPotato }, { "garlic", TestGarlic }, { "garlic_pool", TestGarlicPool },
	{ "snow_pea", TestSnowPea }, { "repeater", TestRepeater }, { "repeater_pool", TestRepeaterPool }, { "gargantuar_pool", TestGargantuarPool }, { "threepeater", TestThreepeater },
	{ "split_pea", TestSplitPea }, { "fume_shroom", TestFume }, { "starfruit", TestStarfruit }, { "cabbage_pult", TestCabbage },
	{ "kernel_pult", TestKernel }, { "melon_pult", TestMelon }, { "melon_boss", TestMelonBoss }, { "cactus", TestCactus }, { "torchwood", TestTorchwood },
	{ "puff_shroom", TestPuff }, { "sea_shroom", TestSeaShroom }, { "sun_shroom", TestSunShroom }, { "sun_shroom_day", TestSunShroomDay },
	{ "hypno_shroom", TestHypno }, { "scaredy_shroom", TestScaredy }, { "ice_shroom", TestIce }, { "coffee_bean", TestCoffee },
	{ "chomper", TestChomper }, { "grave_buster", TestGraveBuster }, { "lily_pad", TestLilyPad }, { "flower_pot", TestFlowerPot },
	{ "tangle_kelp", TestKelp }, { "spikeweed", TestSpikeweed }, { "plantern", TestPlantern }, { "blover", TestBlover },
	{ "umbrella_leaf", TestUmbrella }, { "umbrella_bungee", TestUmbrellaBungee }, { "marigold", TestMarigold },
	{ "dave_once", TestDaveOnce }, { "lawn_mower", TestLawnMower }, { "shovel_crater", TestShovel },
	{ "doom_shroom_pool", TestDoomPool }, { "snow_pea_torchwood", TestSnowPeaTorchwood },
	{ "save_load", TestSave }, { "full_level", TestFullLevel },
	{ "soak_day", [](Test& t) { Soak(t, DAY); } }, { "soak_night", [](Test& t) { Soak(t, NIGHT); } },
	{ "soak_pool", [](Test& t) { Soak(t, POOL); } }, { "soak_fog", [](Test& t) { Soak(t, FOG); } },
	{ "soak_roof", [](Test& t) { Soak(t, ROOF); } },
};

const Scenario* FindScenario(std::string_view theName)
{
	for (const Scenario& s : kScenarios)
		if (theName == s.mName)
			return &s;
	return nullptr;
}

[[noreturn]] void Quit(int theCode)
{
	std::fflush(nullptr);
	std::_Exit(theCode);
}

} // namespace

bool TrollTestParam(std::string_view theName, std::string_view theValue)
{
	if (theName == "-trolltest")
	{
		if (theValue == "list")
		{
			for (const Scenario& s : kScenarios)
				std::printf("%s\n", s.mName);
			Quit(0);
		}
		gScenario = theValue;
		if (!FindScenario(gScenario))
		{
			std::printf("FAIL %s: no such scenario (try -trolltest list)\n", gScenario.c_str());
			Quit(2);
		}
		return true;
	}
	if (theName == "-trollwatch")
	{
		std::from_chars(theValue.data(), theValue.data() + theValue.size(), gWatch);
		return true;
	}
	if (theName == "-trollprogress")
	{
		gProgress = theValue;
		return true;
	}
	if (theName == "-trollshot")
	{
		gShotFile = theValue;
		return true;
	}
	if (theName == "-trollseed")
	{
		std::from_chars(theValue.data(), theValue.data() + theValue.size(), gSeed);
		return true;
	}
	return false;
}

void TrollTestFrame(LawnApp* theApp)
{
	// mLoaded is set on the main thread once the loading thread is done
	if (gScenario.empty() || gRunning || !theApp->mLoaded || !theApp->mTitleScreen)
		return;
	gRunning = true;

	Test t(theApp);
	try
	{
		theApp->mWidgetManager->RemoveWidget(theApp->mTitleScreen.get());
		theApp->SafeDeleteWidget(theApp->mTitleScreen.release());
		if (theApp->mPlayerInfo == nullptr)
			theApp->mPlayerInfo = theApp->mProfileMgr->AddProfile("TrollTest");
		FindScenario(gScenario)->mRun(t);
	}
	catch (const std::exception& e)
	{
		t.Check(false, std::format("stopped at tick {}: {}", t.mTicks, e.what()));
	}
	t.Hold(1500);
	if (!gShotFile.empty() && theApp->mBoard)
		t.Draw(true);
	if (t.mFails == 0)
		std::printf("PASS %s (%d checks, %d ticks)\n", gScenario.c_str(), t.mChecks, t.mTicks);
	Quit(t.mFails ? 1 : 0);
}

#endif
