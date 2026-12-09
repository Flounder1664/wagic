#ifndef _TESTSUITE_AI_H_
#define _TESTSUITE_AI_H_

#ifdef TESTSUITE

#define MAX_TESTSUITE_ACTIONS 100
#define MAX_TESTUITE_CARDS 100

#include "Threading.h"
#include "AIPlayerBaka.h"


class TestSuiteActions
{
public:
    int nbitems;
    string actions[MAX_TESTSUITE_ACTIONS];
    void add(string action);
    TestSuiteActions();
    void cleanup();
};


class TestSuiteGame;
class TestSuite;
class TestSuiteAI;
class TestSuiteState
{
public:
    GamePhase phase;
    void parsePlayerState(int playerId, string s);
    TestSuiteState();
    ~TestSuiteState();

    vector<TestSuiteAI*> players;
    void cleanup(TestSuiteGame* tsGame);
};

class TestSuiteGame
{
    friend class TestSuiteAI;
    friend class TestSuite;
protected:
    string filename;
    int summoningSickness;
    bool forceAbility;
    bool groupedTypeMenu;
    bool opening; //"opening": run the real opening (mulligan, Leylines, reveals) before turn 0
    //"triggerorder" / "triggerorder auto": order simultaneous triggers like a real game (APNAP, and
    //for "triggerorder" the order menu for player 1, answered with "choice N"). Off by default, so
    //tests written before it keep the old order.
    int triggerOrder;
    GameType gameType;
    unsigned int seed;
    int aiMaxCalls;
    TestSuiteState endState;
    TestSuiteState initState;
    TestSuiteActions actions;
    float timerLimit;
    bool isOK;
    int currentAction;
    //Set by the [DO] verb "human": the script is over and a person is playing seat 1.
    bool humanControl;
    //Set by the [DO] verb "aichooses": from here on the scripted players' reveal windows are
    //answered by the AI's own pick, as a computer opponent's are.
    bool aiChooses;
    //Failures found while running [DO] (a "menu! <label>" whose label was not offered) or
    //while loading (a zone line naming a card that does not exist), reported with the
    //[ASSERT] results.
    vector<string> doErrors;
    //The [DO] line being retried (goto, eot, a held interrupt offer) and how many Act turns it has
    //waited. A goto that can never reach its phase (a menu left open) used to retry for ever and
    //hang the whole suite; past a limit the test now ends and fails instead.
    int stallAction;
    int stallCount;
    GameObserver* observer;

    static boost::mutex mMutex;
    virtual void handleResults(bool wasAI, int error);
    TestSuite* testsuite;
    bool load();

public:
    virtual ~TestSuiteGame();
    TestSuiteGame(TestSuite* testsuite);
    TestSuiteGame(TestSuite* testsuite, string _filename);
    void ResetManapools();
    void initGame();
    void assertGame();
    MTGPlayerCards * buildDeck(Player* player, int playerId);
    GameType getGameType() { return gameType; };
    string getNextAction();
    Interruptible * getActionByMTGId(int mtgid);
    static int Log(const char * text);
    void setObserver(GameObserver* anObserver) {observer = anObserver; };
};

class TestSuite : public TestSuiteGame
{
private:
    int currentfile;
    int nbfiles;
    //Was string files[1024]. _tests.txt reached 1025 entries and the 1025th write ran off
    //the end of the array, corrupting the object and segfaulting in the constructor - a
    //silent cap on how many tests the suite could ever hold.
    vector<string> files;
    //A queue with a hand-played scenario in it must run on the main thread only: a worker
    //would take the next scenario and sit in it headless for ever.
    bool hasScenario;

    void cleanup();
    vector<boost::thread*> mWorkerThread;
    Rules* mRules;

    bool mProcessing;
    int startTime, endTime;
    static void ThreadProc(void* inParam);
    string getNextFile() {
        boost::mutex::scoped_lock lock(mMutex);
        if (currentfile >= nbfiles) return "";
        currentfile++;
        return files[currentfile - 1];
    };
    void pregameTests();

public:
    int getElapsedTime() {return endTime-startTime;};
    //Wait for all worker threads to finish their in-flight tests. MUST be
    //called before reading the result counters or tearing down: the file
    //list running dry on the main thread does not mean the suite is done,
    //and exiting with live workers used to discard their results (or
    //corrupt teardown - random "end of suite" segfaults).
    void joinWorkers();
    //This used to be a second `unsigned int seed` SHADOWING the inherited
    //TestSuiteGame::seed. TestSuiteGame::load() parses the test file's
    //"seed" directive into the base member, while GameStateDuel reads it
    //through a TestSuite* - the shadow meant the directive never worked
    //and AI chance gates rolled real rand() per run (flaky AI tests).
    using TestSuiteGame::seed;
    int nbFailed, nbTests, nbAIFailed, nbAITests;
    TestSuite(const char * filename);
    ~TestSuite();
    void initGame(GameObserver* g);
    int loadNext();
    string getCurrentFile() { return filename; }
    //Step back one file so the next loadNext() loads the current one again: the
    //"Restart scenario" menu entry, for retrying a hand-played board without relaunching.
    void rewindCurrent() {
        boost::mutex::scoped_lock lock(mMutex);
        if (currentfile > 0) currentfile--;
    };
    void setRules(Rules* rules) {
      mRules = rules;
    };
    void handleResults(bool wasAI, int error);
    // run the test suite in turbo mode without UI, 
    // returns the amount of failed tests (AI or not), so 0 if everything went fine.
    int run();
};

class TestSuiteAI:public AIPlayerBaka
{
private:
    MTGCardInstance * getCard(string action);
    bool openForcedTriggerMenu(Targetable * clicked);
    bool castPastFlipSideMenu(MTGCardInstance * clicked);
    Targetable * clickTarget(const string& action);
    void checkZoneLineNames(const string& s);
    float timer;
    TestSuiteGame * suite;

public:
    //[ASSERT]-only: expected number of tapped battlefield cards (-1 = don't check)
    int expectedTappedInPlay;
    //[ASSERT]-only: hiddenonbattlefield:<n> - how many of this player's battlefield cards the
    //battlefield layout leaves out (GuiPlay::HidesCard: an augment card combined with its host).
    //-1 = don't check.
    int expectedHiddenInPlay;
    //[ASSERT]-only: expected speed (-1 = don't check). In [INIT], speed: seeds speedCount.
    int expectedSpeed;
    //[ASSERT]-only: expected energy (-1 = don't check). In [INIT], energy: seeds energyCount.
    int expectedEnergy;

    //[ASSERT]-only: per-card expectations on the battlefield.
    //  pt:<name-or-id>=<P>/<T>       power/toughness of a card in play
    //  counter:<name-or-id>=<Name>[:<n>]  a named counter, optionally with a count
    //Both exist because the harness could otherwise only assert WHICH cards are in a zone.
    //Anything about a card's state had to be inferred from whether it survived a burn
    //spell, which is indirect, needs a damage source chosen to straddle the exact value
    //being measured, and silently passes when the effect under test does nothing.
    //  type:<name-or-id>=<type>[,-<type>...]  each type (or keyword ability) must be present,
    //                                    a leading '-' requires it to be ABSENT
    std::vector<std::string> expectedPT;
    std::vector<std::string> expectedCounters;
    std::vector<std::string> expectedTypes;
    //  face:<name-or-id>=<id>         the database id of the face a card in play shows
    //                                    (which printing a double-faced card turned into, wagic#46)
    std::vector<std::string> expectedFaces;
    //inplay:<aura>@<card>: (aura, enchanted card), each a name or an id. Seeded attached in
    //[INIT], checked in [ASSERT].
    std::vector<std::pair<std::string, std::string> > attachments;
    //commander:<card>[,<card>]: in [INIT] marks those battlefield cards as this player's
    //commander ("if you control your commander", Ancestral Communion).
    std::vector<std::string> commanders;

    TestSuiteAI(TestSuiteGame *tsGame, int playerId);
    virtual int Act(float dt);
    //Once a scenario has handed this seat to a person ([DO] human) it must stop answering
    //"yes" here. Everything that asks isAI() then treated John as a computer: the reveal
    //window answered for him and always chose "put back" (Stinging Vitriol never discarded),
    //cards with an aicode= line ran that instead of their real ability, and a plain cast
    //auto-kicked. One answer here instead of a special case at each of those places.
    virtual int isAI() { return playMode == MODE_HUMAN ? 0 : 1; }
    //The seat a scenario did not hand to John plays as an ordinary AI (see Act), so it picks
    //for itself too - otherwise its reveal window waited on John's keys (Unidentified Hovership).
    virtual bool choosesForItself();
    virtual int displayStack();
    bool parseLine(const string& s);
    bool summoningSickness() {return (suite->summoningSickness == 1); }
    //A test line "groupedtypemenu" gives the scripted players the grouped type menu a person sees.
    virtual bool wantsGroupedTypeMenu() { return !isAI() || suite->groupedTypeMenu; }
};

#endif
#endif
