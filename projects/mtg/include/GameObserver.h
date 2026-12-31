#ifndef _GAMEOBSERVER_H_
#define _GAMEOBSERVER_H_

#include "Player.h"
#include "MTGAbility.h"
#include "DuelLayers.h"
#include "MTGCardInstance.h"
#include "PlayGuiObject.h"
#include "TargetChooser.h"
#include "PhaseRing.h"
#include "ReplacementEffects.h"
#include "GuiStatic.h"
#include "DuelFacts.h"
#include <queue>
#include <time.h>
#ifdef NETWORK_SUPPORT
#include "JNetwork.h"
#endif //NETWORK_SUPPORT

class MTGGamePhase;
class MTGAbility;
class MTGCardInstance;
struct CardGui;
class Player;
class TargetChooser;
class Rules;
class TestSuiteGame;
class Trash;
class DeckManager;
using namespace std;

class GameObserver{
 protected:
  unsigned int mSeed;
  GameType mGameType;
  MTGCardInstance * cardWaitingForTargets;
  queue<WEvent *> eventsQueue;
  // used when we're running to log actions
  list<string> actionsList;
  // used when we're loading to know what to load
  list<string> loadingList;
  list<string>::iterator loadingite;
  RandomGenerator randomGenerator;
  WResourceManager* mResourceManager;
  JGE* mJGE;
  DeckManager* mDeckManager;
  Player * gameOver;
  GamePhase mCurrentGamePhase;

  int untap(MTGCardInstance * card);
  bool WaitForExtraPayment(MTGCardInstance* card);
  void cleanup();
  string startupGameSerialized;
  bool parseLine(const string& s);
  virtual void logAction(const string& s);
  bool processAction(const string& s);
  bool processActions(bool undo
                    #ifdef TESTSUITE
                    , TestSuiteGame* testgame
                    #endif
                      );
  friend ostream& operator<<(ostream&, const GameObserver&);
  bool mLoading;
  void nextGamePhase();
 public:
  static int sAlive; //how many duels exist now
  DuelFacts facts; //for the challenges (upstream #1210)
 protected:
  void shuffleLibrary(Player* p);
  Player* createPlayer(const string& playerMode
                  #ifdef TESTSUITE
                  , TestSuiteGame* testgame
                  #endif //TESTSUITE
                    );

 public:
  int currentPlayerId;
  CombatStep combatStep;
  int dealing; //counts the times damage is dealt together (combat), negative in between
  int turn;
  int resolveCount; //bumped once per Update (frame) - lets "@discarded ... oneormore" group the cards one effect discards
  int shieldsDown; //the turn in which damage can't be prevented (Skullcrack), -1: none
  int forceShuffleLibraries();
  int targetListIsSet(MTGCardInstance * card);
  PhaseRing * phaseRing;
  vector<list<Phase*> >gameTurn;
  int cancelCurrentAction();
  bool chooseNoTarget(); //the answer "none" to "up to one target"
  ExtraCosts * mExtraPayment;
  int oldGamePhase;
  TargetChooser * targetChooser;
  CardDisplay * OpenedDisplay;
  GuiGameZone * guiOpenDisplay;
  DuelLayers * mLayers;
  ReplacementEffects *replacementEffects;
  vector<Player *> players; //created outside
  time_t startedAt;
  Rules * mRules;
  MTGCardInstance* ExtraRules;
  //The opening (CR 103): before turn 0's untap each player in turn order, starting player first,
  //keeps or mulligans, bottoms cards, then takes opening-hand actions (Leylines, Chancellor
  //reveals). Real games only; tests and story mode start mid-game and skip it.
  bool openingActive;      //the game is held in the opening
  bool hadOpening;         //this game started with an opening (turn 0 then skips its draw)
  int openingIndex;        //0 = the starting player's opening, 1 = the other player's
  int startingPlayerId;
  void startOpening();
  void driveOpening();
  void openingMenu(Player * p);
  Player * openingPlayer();
  bool inOpening(Player * p, int stage);
  MTGAbility * openingMenuShown; //the opening menu on screen, until it closes
  bool isStartingPlayer(Player * p) { return p && players.size() > (size_t)startingPlayerId && players[startingPlayerId] == p; }
  Trash* mTrash;

  GameType gameType() const { return mGameType; };
  TargetChooser * getCurrentTargetChooser();
  void stackObjectClicked(Interruptible * action);

  int cardClickLog(bool log, Player* clickedPlayer, MTGGameZone* zone, MTGCardInstance*backup, size_t index, int toReturn);
  int cardClick(MTGCardInstance * card, MTGAbility *ability);
  int cardClick(MTGCardInstance * card, int abilityType);
  int cardClick(MTGCardInstance * card,Targetable * _object = NULL, bool log = true);
  GamePhase getCurrentGamePhase();
  void setCurrentGamePhase(GamePhase phase) { mCurrentGamePhase = phase; };
  const string& getCurrentGamePhaseName();
  const string& getNextGamePhaseName();
  void nextCombatStep();
  void userRequestNextGamePhase(bool allowInterrupt = true, bool log = true);
  bool stopsHere();
  void cleanupPhase();
  void nextPlayer();

#ifdef TESTSUITE
  void loadTestSuitePlayer(int playerId, TestSuiteGame* testSuite);
#endif //TESTSUITE
  void loadPlayer(int playerId, PlayerType playerType = PLAYER_TYPE_HUMAN, int decknb=0, bool premadeDeck=false);
  virtual void loadPlayer(int playerId, Player* player);

  Player * currentPlayer;
  Player * currentActionPlayer;
  Player * isInterrupting;
  Player * opponent();
  Player * nextTurnsPlayer();
  Player * currentlyActing();
  GameObserver(WResourceManager* output = 0, JGE* input = 0);
  virtual ~GameObserver();
  void gameStateBasedEffects();
  void enchantmentStatus();
  void Affinity();
  bool AffinityNeedsUpdate;
  void addObserver(MTGAbility * observer);
  bool removeObserver(ActionElement * observer);
  void startGame(GameType, Rules * rules);
  void untapPhase();
  //"up to N target ..." / "any number of target ...": may be cast with no targets
  bool mayHaveNoTargets(MTGCardInstance * card);
  MTGCardInstance * isCardWaiting(){ return cardWaitingForTargets; }
  int isInPlay(MTGCardInstance *  card);
  int isInGrave(MTGCardInstance *  card);
  int isInExile(MTGCardInstance *  card);
  int isInCommandZone(MTGCardInstance *  card);
  int isInHand(MTGCardInstance *  card);
  int isInLibrary(MTGCardInstance *  card);
  int isInStack(MTGCardInstance *  card);
  virtual void Update(float dt);
  void Render();
  void ButtonPressed(PlayGuiObject*);
  int getPlayersNumber() {return players.size();};

  int receiveEvent(WEvent * event);
  //Feeds the per-turn history counters on Player (leftBattlefieldThisTurn and friends).
  void countTurnHistory(WEvent * event);
  bool connectRule;
  bool LPWeffect;

  void logAction(Player* player, const string& s="");
  void logAction(int playerId, const string& s="") {
      logAction(players[playerId], s);
  };
  void logAction(MTGCardInstance* card, MTGGameZone* zone, size_t index, int result);
  bool load(const string& s, bool undo = false, int controlledPlayerIndex = 0
#ifdef TESTSUITE
            , TestSuiteGame* testgame = 0
#endif
          );
  bool undo();
  bool isLoading(){ return mLoading; };
  void Mulligan(Player* player = NULL);
  Player * playerChoosingMulliganCards();
  //The computer starts, and the player has not said yet whether the first hand is kept: the computer waits for that
  bool openingHandPending;
  bool isOpeningHandAsked();
  void serumMulligan(Player* player = NULL);
  Player* getPlayer(size_t index) { return players[index];};
  bool isStarted() { return (mLayers!=NULL);};
  RandomGenerator* getRandomGenerator() { return &randomGenerator; };
  //Reseed this game's randomness (test suite "seed" directive). The ctor
  //seeds from time(0), so a test's fixed seed must be re-applied after
  //construction to make the run deterministic.
  void resetSeed(unsigned int seed) { mSeed = seed; randomGenerator.setSeed(seed); };
  //Never returns NULL - see GameObserver.cpp. CardGui alone dereferences this 20 times without
  //checking, and a game whose own manager is NULL used to take the whole render path down.
  WResourceManager* getResourceManager();
  CardSelectorBase* getCardSelector() { return mLayers->getCardSelector();};
  bool operator==(const GameObserver& aGame);
  JGE* getInput(){return mJGE;};
  DeckManager* getDeckManager(){ return mDeckManager; };
  void dumpAssert(bool val);
  void resetStartupGame();
  void setLoser(Player* aPlayer) {
      gameOver = aPlayer;
  };

  bool didWin(Player* aPlayer = 0) const {
      if(!gameOver) {
          // nobody won
          return false;
      } else if(!aPlayer) {
          // somebody won and we don't care who
          return true;
      } else if(gameOver == aPlayer) {
          // aPlayer lost
          return false;
      } else {
          // aPlayer won
          return true;
      }
  };

  DuelLayers *getView() { return mLayers; };

};

#ifdef NETWORK_SUPPORT
class NetworkGameObserver : public GameObserver
{
protected:
    JNetwork* mpNetworkSession;
    bool mSynchronized;
    bool mForwardAction;
    virtual void logAction(const string& s);
public:
    // no serverIp means a server is being instantiated, otherwise a client
    NetworkGameObserver(JNetwork* pNetwork, WResourceManager* output = 0, JGE* input = 0);
    virtual ~NetworkGameObserver();
    virtual void loadPlayer(int playerId, Player* player);
    virtual void Update(float dt);
    void synchronize();
    static void loadPlayer(void*pThis, stringstream& in, stringstream& out);
    static void sendAction(void*pThis, stringstream& in, stringstream& out);
    static void synchronize(void*pThis, stringstream& in, stringstream& out);
    static void checkSynchro(void*pxThis, stringstream& in, stringstream& out);
    static void ignoreResponse(void*, stringstream&, stringstream&){};
    static void disconnect(void*pxThis, stringstream& in, stringstream& out);
};
#endif


#endif
