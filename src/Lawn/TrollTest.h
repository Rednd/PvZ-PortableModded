#ifndef PVZP_LAWN_TROLLTEST_H
#define PVZP_LAWN_TROLLTEST_H

// Automated in-game checks for the troll mod. Only built with -DTROLL_TESTS=ON.
//   -trolltest <scenario>   run one scenario off the real game code, print PASS/FAIL, exit 0/1
//   -trolltest list         print scenario names
//   -trollshot <file.png>   also save the final frame of the board
//   -trollseed <number>     random seed (default 12345)
//   -trollwatch <speed>     show the test in the window at this many times normal speed, with its checks
//   -trollprogress <text>   shown in front of the test's name while watching

#ifdef PVZP_TROLL_TESTS

#include <string_view>

class LawnApp;

bool TrollTestParam(std::string_view theName, std::string_view theValue);
void TrollTestFrame(LawnApp* theApp);

#endif

#endif
