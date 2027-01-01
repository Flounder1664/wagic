#include "PrecompiledHeader.h"

#include "TestSuiteAI.h"
#include "MTGDraft.h"
#include "MTGAbility.h"
#include "AllAbilities.h"
#include "MTGRules.h"
#include "ActionLayer.h"
#include "SimpleMenu.h"
#include "SimpleButton.h"
#include <algorithm>
#include <new>
#include <typeinfo>
#include <sstream>
#include "GuiCombat.h"
#include "GuiPlay.h"
#include "Rules.h"
#include "GameObserver.h"
#include "GameStateShop.h"
#include "MTGPack.h"
#include "MTGDeck.h"
#include "Translate.h"
#ifdef QT_CONFIG
#include <QThread>
#endif

using std::string;

#ifdef TESTSUITE

// number of frames between 2 actions.
// SLOW_TEST defines the speed of the very first test. It is intentionally slow so that when you debug one specific test, you get to see what happens on the screen
// FAST_TEST is for other tests, any value below 3 is known to have bad side effects.
// Higher values == slower. Lower values == faster
#define SLOW_TEST 40
#define FAST_TEST 6
//How many times one [DO] line may be retried before the test is failed as stuck (see Act)
#define STALL_LIMIT 1000

// NULL is sent in place of a MTGDeck since there is no way to create a MTGDeck without a proper deck file.
// TestSuiteAI will be responsible for managing its own deck state.
TestSuiteAI::TestSuiteAI(TestSuiteGame *tsGame, int playerId) :
    AIPlayerBaka(tsGame->observer, "testsuite", "testsuite", "baka.jpg", NULL)
{
    SAFE_DELETE(game); //game might have been set in the parent with default values
    game = tsGame->buildDeck(this, playerId);
    game->setOwner(this);

    suite = tsGame;
    timer = 0;
    expectedTappedInPlay = -1;
    expectedHiddenInPlay = -1;
    expectedSpeed = -1;
    expectedEnergy = -1;
    playMode = MODE_TEST_SUITE;
    this->deckName = "Test Suite AI";
    this->comboHint = NULL;
}

bool TestSuiteAI::parseLine(const string& s)
{
    //test-suite-only assertion keys
    static const string kTapped = "tappedinplay:";
    if (s.compare(0, kTapped.size(), kTapped) == 0)
    {
        expectedTappedInPlay = atoi(s.c_str() + kTapped.size());
        return true;
    }
    static const string kHidden = "hiddenonbattlefield:";
    if (s.compare(0, kHidden.size(), kHidden) == 0)
    {
        expectedHiddenInPlay = atoi(s.c_str() + kHidden.size());
        return true;
    }
    static const string kPT = "pt:";
    if (s.compare(0, kPT.size(), kPT) == 0)
    {
        expectedPT.push_back(s.substr(kPT.size()));
        return true;
    }
    static const string kCounter = "counter:";
    if (s.compare(0, kCounter.size(), kCounter) == 0)
    {
        expectedCounters.push_back(s.substr(kCounter.size()));
        return true;
    }
    static const string kFace = "face:";
    if (s.compare(0, kFace.size(), kFace) == 0)
    {
        expectedFaces.push_back(s.substr(kFace.size()));
        return true;
    }
    static const string kType = "type:";
    if (s.compare(0, kType.size(), kType) == 0)
    {
        expectedTypes.push_back(s.substr(kType.size()));
        return true;
    }
    //speed:<0-4> - in [PLAYER] of [INIT] it seeds the speed track, in [ASSERT] it is checked.
    //Max speed takes four turns of an opponent losing life, which no test can drive, so
    //without this every "Max speed -" ability was untestable.
    static const string kSpeed = "speed:";
    if (s.compare(0, kSpeed.size(), kSpeed) == 0)
    {
        speedCount = expectedSpeed = atoi(s.c_str() + kSpeed.size());
        return true;
    }
    //energy:<n> - like speed: seeds energyCount in [INIT], checks it in [ASSERT].
    static const string kEnergy = "energy:";
    if (s.compare(0, kEnergy.size(), kEnergy) == 0)
    {
        energyCount = expectedEnergy = atoi(s.c_str() + kEnergy.size());
        return true;
    }
    static const string kCommander = "commander:";
    if (s.compare(0, kCommander.size(), kCommander) == 0)
    {
        vector<string> items = split(s.substr(kCommander.size()), ',');
        commanders.insert(commanders.end(), items.begin(), items.end());
        return true;
    }
    //inplay:<aura>@<card> - in [INIT] the Aura is seeded already attached to that card (wagic#37);
    //in [ASSERT] the attachment is checked. The "@<card>" part is stripped before the zone line
    //goes to the ordinary parser, which knows nothing of it.
    static const string kInPlay = "inplay:";
    if (s.compare(0, kInPlay.size(), kInPlay) == 0 && s.find('@') != string::npos)
    {
        string rebuilt = kInPlay;
        vector<string> items = split(s.substr(kInPlay.size()), ',');
        for (size_t i = 0; i < items.size(); i++)
        {
            string item = items[i];
            size_t at = item.find('@');
            if (at != string::npos)
            {
                attachments.push_back(make_pair(item.substr(0, at), item.substr(at + 1)));
                item = item.substr(0, at);
            }
            rebuilt += (i ? "," : "") + item;
        }
        checkZoneLineNames(rebuilt);
        return AIPlayerBaka::parseLine(rebuilt);
    }
    checkZoneLineNames(s);
    return AIPlayerBaka::parseLine(s);
}

//MTGGameZone::parseLine drops a name it cannot resolve with only a DebugTrace. In [ASSERT]
//that leaves the expected zone one card short, and when the card is missing from the game
//for the same reason (it is not in the collection), both sides agree and the test passes:
//commandzone:City's Blessing stayed green while RIX/_cards.dat had lost the card's [card]
//opener, so the marker never existed. Every name in a zone line must resolve.
void TestSuiteAI::checkZoneLineNames(const string& s)
{
    static const char * kZones[] = { "graveyard", "library", "hand", "inplay", "battlefield",
                                     "removedfromgame", "exile", "command", "commandzone", "sideboard" };
    size_t limiter = s.find("=");
    if (limiter == string::npos) limiter = s.find(":");
    if (limiter == string::npos) return;
    string area = s.substr(0, limiter);
    bool isZone = false;
    for (size_t z = 0; z < sizeof(kZones) / sizeof(kZones[0]); z++)
        if (area == kZones[z]) isZone = true;
    if (!isZone) return;

    vector<string> items = split(s.substr(limiter + 1), ',');
    for (size_t i = 0; i < items.size(); i++)
    {
        string name = trim(items[i]);
        if (name.empty() || Rules::getMTGId(name)) continue; //"*" resolves to -1
        suite->doErrors.push_back(area + ": no card called '" + name
                                  + "' (not in the collection, or a comma in its name - use the id)");
    }
}

MTGCardInstance * TestSuiteAI::getCard(string action)
{
    int mtgid = Rules::getMTGId(action);
    if (mtgid)
    {
        MTGCardInstance * byId = Rules::getCardByMTGId(observer, mtgid);
        if (byId)
            return byId;
        //Fall through to the name scan: a token NAME can resolve to the
        //token model registered in the collection, whose id no live
        //instance carries (each token instance has its own generated id).
    }

    //This mostly handles tokens
    std::transform(action.begin(), action.end(), action.begin(), ::tolower);
    for (int i = 0; i < 2; i++)
    {
        Player * p = observer->players[i];
        //reveal included so tests can click cards revealed by effects like
        //Alrund's end-step type choice; stack so a spell can be picked as a target
        //that is chosen while another spell resolves (Repulsive Mutation)
        MTGGameZone * zones[] = { p->game->library, p->game->hand, p->game->inPlay, p->game->graveyard, p->game->commandzone, p->game->sideboard, p->game->removedFromGame, p->game->reveal, p->game->stack };
        for (int j = 0; j < 9; j++)
        {
            MTGGameZone * zone = zones[j];
            for (int k = 0; k < zone->nb_cards; k++)
            {
                MTGCardInstance * card = zone->cards[k];
                if (!card) return NULL;
                string name = card->getLCName();
                if (name.compare(action) == 0) return card;
            }
        }
    }
    DebugTrace("TESTUISTEAI: Can't find card:" << action.c_str());
    //Dump what IS there: a failed lookup is usually a typo'd name or a
    //zone that never got populated, and seeing the actual board answers
    //both in one read.
    for (int i = 0; i < 2; i++)
    {
        Player * p = observer->players[i];
        MTGGameZone * zones[] = { p->game->library, p->game->hand, p->game->inPlay, p->game->graveyard, p->game->commandzone, p->game->sideboard, p->game->removedFromGame, p->game->reveal, p->game->stack };
        const char * zoneNames[] = { "library", "hand", "inPlay", "graveyard", "command", "sideboard", "exile", "reveal", "stack" };
        for (int j = 0; j < 9; j++)
            for (int k = 0; k < zones[j]->nb_cards; k++)
                if (zones[j]->cards[k])
                    DebugTrace("TESTUISTEAI: p" << i << " " << zoneNames[j] << "[" << k << "] '" << zones[j]->cards[k]->getLCName() << "' mtgid=" << zones[j]->cards[k]->getMTGId());
    }
    return NULL;
}

//What a [DO] click line names, read the same way the click branches below read it.
Targetable * TestSuiteAI::clickTarget(const string& action)
{
    if (action.find("p1") != string::npos)
        return observer->players[0];
    if (action.find("p2") != string::npos)
        return observer->players[1];
    return getCard(action);
}

//True while a forced, single-entry trigger menu is open: a must MayAbility asking the player
//to start its targeting step. There is nothing to decide in it - the GUI shows it with no
//Cancel - so a test's target click may open it implicitly. A "may" (it has a Cancel entry), a
//modal "choice" menu or a menu of several abilities still needs an explicit "choice N".
//Only when the click names a legal target of that trigger: a seeded card's enters-trigger can
//leave such a menu open at setup (Magmatic Galleon), and a click meant to cast a spell from hand
//must not be taken as the menu pick. Nor while some targeting step is already live (a spell
//choosing its target, a proliferate pick): the click belongs to that.
bool TestSuiteAI::openForcedTriggerMenu(Targetable * clicked)
{
    if (!clicked || observer->getCurrentTargetChooser())
        return false;
    //nor while a cost is being paid: the click is its payment (a craft's exile, beside a seeded card's open
    //enters menu - lci_jadeheart_attendant_life)
    if (observer->mExtraPayment)
        return false;
    ActionLayer * al = observer->mLayers->actionLayer();
    if (!al->menuObject || !al->abilitiesMenu || al->abilitiesMenu->isMultipleChoice || !al->checkCantCancel())
        return false;
    if (al->abilitiesMenu->mObjects.size() != 1)
        return false;
    int controlid = al->abilitiesMenu->mObjects[0]->GetId();
    if (controlid < 0 || controlid >= (int) al->mObjects.size())
        return false;
    MayAbility * may = dynamic_cast<MayAbility *>(al->mObjects[controlid]);
    TargetAbility * ta = may ? dynamic_cast<TargetAbility *>(may->ability) : NULL;
    return ta && ta->getActionTc() && ta->getActionTc()->canTarget(clicked);
}

//After a click on a card with backside= in hand: its anyzone={0}:doubleside(backside) line reacts
//there too, so the click opens "Cast Card Normally / Flip Side / Cancel" instead of casting, and a
//test that just named the card saw nothing reach the stack - wagic#47 row 6. Pick the cast entry,
//unless the next [DO] line answers the menu itself. Only that exact menu: any other entry (kicker,
//an alternative cost, a second activated ability) means there is a real choice to make.
bool TestSuiteAI::castPastFlipSideMenu(MTGCardInstance * clicked)
{
    ActionLayer * al = observer->mLayers->actionLayer();
    if (!clicked || al->menuObject != clicked || !al->abilitiesMenu || al->abilitiesMenu->isMultipleChoice)
        return false;
    if (suite->currentAction < suite->actions.nbitems)
    {
        const string& next = suite->actions.actions[suite->currentAction];
        if (next.compare(0, 7, "choice ") == 0 || next.compare(0, 5, "menu ") == 0 || next.compare(0, 6, "menu! ") == 0)
            return false;
    }
    int castIndex = -1;
    bool flipSide = false;
    for (size_t i = 0; i < al->abilitiesMenu->mObjects.size(); i++)
    {
        int controlid = al->abilitiesMenu->mObjects[i]->GetId();
        if (controlid == kCancelMenuID)
            continue;
        if (controlid < 0 || controlid >= (int) al->mObjects.size())
            return false;
        MTGAbility * a = dynamic_cast<MTGAbility *>(al->mObjects[controlid]);
        if (a && typeid(*a) == typeid(MTGPutInPlayRule) && castIndex < 0)
        {
            castIndex = (int) i;
            continue;
        }
        GenericActivatedAbility * ga = dynamic_cast<GenericActivatedAbility *>(a);
        if (ga && dynamic_cast<AATurnSide *>(ga->ability))
        {
            flipSide = true;
            continue;
        }
        return false;
    }
    if (castIndex < 0 || !flipSide)
        return false;
    DebugTrace("TESTSUITE casting past the Flip Side menu: " << clicked->name);
    al->doReactTo(castIndex);
    return true;
}

//A zone-line card spec (a name, lowercased by the loader, or a numeric id) against a live card.
static bool specMatches(MTGCardInstance * c, const string& spec)
{
    int mtgid = Rules::getMTGId(spec);
    return mtgid ? c->getMTGId() == mtgid : c->getLCName() == spec;
}

//The inplay:<aura>@<card> entry naming this seeded card, if any.
static const pair<string, string> * attachSpecFor(TestSuiteAI * state, MTGCardInstance * card)
{
    for (size_t a = 0; a < state->attachments.size(); a++)
        if (specMatches(card, state->attachments[a].first))
            return &state->attachments[a];
    return NULL;
}

Interruptible * TestSuiteGame::getActionByMTGId(int mtgid)
{
    ActionStack * as = observer->mLayers->stackLayer();
    Interruptible * action = NULL;
    while ((action = as->getNext(action, 0, 0, 1)))
    {
        if (action->state == NOT_RESOLVED && action->source && action->source->getMTGId() == mtgid)
        {
            return action;
        }
    }
    return NULL;
}

bool TestSuiteAI::choosesForItself()
{
    if (playMode == MODE_AI)
        return true;
    return playMode == MODE_TEST_SUITE && (suite->humanControl || suite->aiChooses);
}

int TestSuiteAI::displayStack()
{
    if (playMode == MODE_AI) return 0;
    return 1;
}

int TestSuiteAI::Act(float)
{
    observer->setLoser(NULL); // Prevent draw rule from losing the game

    //Last bits of initialization require to be done here, after the first "update" call of the game

    if (suite->currentAction == 0)
    {
        for (int i = 0; i < 2; ++ i)
            observer->players[i]->getManaPool()->copy(suite->initState.players[i]->getManaPool());
    }

    if (playMode == MODE_AI && suite->aiMaxCalls)
    {
        float static counter = 1.0f;
        suite->aiMaxCalls--;
        suite->timerLimit = SLOW_TEST; //TODO Remove this limitation when AI is not using a stupid timer anymore...
        AIPlayerBaka::Act(counter++);//dt);
    }
    if (playMode == MODE_HUMAN)
    {
        observer->mLayers->CheckUserInput(0);
        suite->currentAction++; //hack to avoid repeating the initialization of manapool
        return 1;
    }

    //A scenario has handed seat 1 to a person. The OTHER seat is still this scripted
    //player, and the first time it had to act (declare blockers, take its turn) it found
    //the script empty, ended the "test" and the game exited - which looked like a crash at
    //the end of combat (John, crew scenario). It plays as an ordinary AI from here on.
    if (suite->humanControl)
    {
        float static humanOpponentCounter = 1.0f;
        return AIPlayerBaka::Act(humanOpponentCounter++);
    }

    timer += 1;
    if (timer < suite->timerLimit) return 1;
    timer = 0;

    string action = suite->getNextAction();
//    observer->mLayers->stackLayer()->Dump();
    DebugTrace("TESTSUITE command: " << action);

    if (observer->mLayers->stackLayer()->askIfWishesToInterrupt == this)
    {
        if (action.compare("no") != 0 && action.compare("yes") != 0)
        {
            observer->mLayers->stackLayer()->cancelInterruptOffer();
            suite->currentAction--;
            return 1;
        }
    }

    //A line that keeps being retried - a goto or eot whose phase never comes, typically because a
    //menu or target prompt the script never answered holds the game in place - used to retry for
    //ever, and the whole suite hung on that one test (Season's Beatings, 2026-11-26). A goto across
    //a whole turn retries a few dozen times; past STALL_LIMIT the test ends and fails, naming what
    //is still open.
    if (action != "" && suite->currentAction == suite->stallAction)
    {
        if (++suite->stallCount > STALL_LIMIT)
        {
            ActionLayer * al = observer->mLayers->actionLayer();
            MTGCardInstance * menuCard = dynamic_cast<MTGCardInstance *>(al->menuObject);
            TargetChooser * tc = observer->getCurrentTargetChooser();
            stringstream why;
            why << "[DO] line " << suite->currentAction << " '" << action << "' never completed";
            if (al->menuObject)
                why << "; a menu is still open on " << (menuCard ? menuCard->name : string("a non-card"));
            if (tc)
                why << "; a target prompt is still open for " << (tc->source ? tc->source->name : string("?"));
            suite->doErrors.push_back(why.str());
            DebugTrace("TESTSUITE stalled: " << why.str());
            suite->currentAction = suite->actions.nbitems;
            action = "";
        }
    }
    else
    {
        suite->stallAction = suite->currentAction;
        suite->stallCount = 0;
    }

    if (action == "")
    {
        //end of game
        suite->assertGame();
        observer->setLoser(observer->players[0]);
        DebugTrace("================================    END OF TEST   =======================\n");
        return 1;
    }

    if (action.compare("eot") == 0)
    {
        if (observer->getCurrentGamePhase() != MTG_PHASE_CLEANUP) suite->currentAction--;
        observer->userRequestNextGamePhase();
    }
    else if (action.compare("automana") == 0)
    {
        for (int i = 0; i < 2; ++i)
            observer->players[i]->testAutoMana = true;
    }
    else if (action.compare("human") == 0)
    {
        DebugTrace("TESTSUITE You have control");
        playMode = MODE_HUMAN;
        suite->humanControl = true;
        return 1;
    }
    else if (action.compare("aichooses") == 0)
    {
        DebugTrace("TESTSUITE reveal windows are answered by the AI from here on");
        suite->aiChooses = true;
        return 1;
    }
    else if (action.compare("ai") == 0)
    {
        DebugTrace("TESTSUITE Switching to AI player " << (this == observer->players[0] ? 1 : 2));
        playMode = MODE_AI;
        return 1;
    }
    else if (action.compare("next") == 0 || action.find("goto") != string::npos)
    {
        if(action.find("goto ")!= string::npos)
        {
            size_t found = action.find("goto ");
            string phase = action.substr(found + 5);
            int phaseToGo = 0;
            for (int i = 0; i < NB_MTG_PHASES; i++)
            {
                if (phase.find(Constants::MTGPhaseCodeNames[i]) != string::npos)
                {
                    phaseToGo = i;
                }
            }
            if(observer->getCurrentGamePhase() != phaseToGo)
                suite->currentAction--;
                else
                {
                return 1;
                }
            GuiCombat * gc = observer->mLayers->combatLayer();
            if (ORDER == observer->combatStep || DAMAGE == observer->combatStep)
            {
                gc->clickOK();
            }
            else
            {
                observer->userRequestNextGamePhase();
            }
        }
        else
        {
            GuiCombat * gc = observer->mLayers->combatLayer();
            if (ORDER == observer->combatStep || DAMAGE == observer->combatStep)
                gc->clickOK();
            else
                observer->userRequestNextGamePhase();
        }
    }
    else if (action.compare("yes") == 0)
        observer->mLayers->stackLayer()->setIsInterrupting(this);
    else if (action.compare("endinterruption") == 0)
        observer->mLayers->stackLayer()->endOfInterruption();
    else if (action.compare("no") == 0)
    {
        if (observer->mLayers->stackLayer()->askIfWishesToInterrupt == this)
            observer->mLayers->stackLayer()->cancelInterruptOffer();
    }
    else if (action.find("choice ") != string::npos)
    {
        DebugTrace("TESTSUITE choice !!!");
        int choice = atoi(action.substr(action.find("choice ") + 7).c_str());
        observer->mLayers->actionLayer()->doReactTo(choice);
    }
    else if (action.compare(0, 5, "menu ") == 0 || action.compare(0, 6, "menu! ") == 0)
    {
        //"menu Bear": pick the open menu's entry by its label rather than its index - the
        //creature-type menu lists every type the card database knows, so indexes shift.
        //"menu! <label>" also FAILS the test when no open menu offers that label, for tests
        //about the wording itself (a forced trigger menu is otherwise opened by the next click).
        bool strict = action[4] == '!';
        string wanted = action.substr(strict ? 6 : 5);
        std::transform(wanted.begin(), wanted.end(), wanted.begin(), ::tolower);
        ActionLayer * al = observer->mLayers->actionLayer();
        int found = -1;
        for (size_t i = 0; al->abilitiesMenu && (!strict || al->menuObject) && i < al->abilitiesMenu->mObjects.size() && found < 0; i++)
        {
            SimpleButton * item = dynamic_cast<SimpleButton *>(al->abilitiesMenu->mObjects[i]);
            if (!item)
                continue;
            string label = item->getText();
            std::transform(label.begin(), label.end(), label.begin(), ::tolower);
            if (label == wanted)
                found = (int)i;
        }
        DebugTrace("TESTSUITE menu " << wanted << " -> " << found);
        if (found < 0)
        {
            //Say what WAS offered, so a test author can see the real labels.
            stringstream offered;
            for (size_t i = 0; al->abilitiesMenu && i < al->abilitiesMenu->mObjects.size() && i < 40; i++)
            {
                SimpleButton * item = dynamic_cast<SimpleButton *>(al->abilitiesMenu->mObjects[i]);
                offered << "[" << (item ? item->getText() : string("?")) << "]";
            }
            //abilitiesMenu outlives the menu it showed, so also say whether one is open now.
            DebugTrace("TESTSUITE menu offered " << (al->abilitiesMenu ? "" : "(no menu) ")
                       << (al->menuObject ? "(open) " : "(closed) ") << offered.str());
            if (strict)
                suite->doErrors.push_back("menu! '" + wanted + "' was not offered: " + offered.str());
        }
        if (found >= 0)
            al->doReactTo(found);
    }
    else if (action.compare("revealdone") == 0)
    {
        //Press the open reveal window's "done" button. MTGRevealingCards only hears it from the
        //keyboard (and, for the AI, presses it itself - skipped for the test suite so its [DO] clicks
        //pick the cards), so in the harness an <upto:N> take could not be cut short and option two
        //("the rest go on the bottom") never started: the untaken cards sat in the reveal zone.
        //Farsight Ritual, Thunderous Debut. Cards with aicode= never open the window here.
        ActionLayer * al = observer->mLayers->actionLayer();
        MTGRevealingCards * open = NULL;
        for (size_t i = 0; i < al->mObjects.size() && !open; i++)
        {
            MTGRevealingCards * r = dynamic_cast<MTGRevealingCards *>(al->mObjects[i]);
            if (r && r->revealDisplay && r->revealDisplay == observer->OpenedDisplay)
                open = r;
        }
        DebugTrace("TESTSUITE revealdone " << (open ? "pressed" : "- no reveal window open"));
        if (open)
        {
            //In the game the press arrives through MTGRevealingCards::Render, inside
            //ActionLayer::Update's update pass, and that same pass goes on to update whatever the
            //press appended. Pressed from here instead, the next pass ran testDestroy first and threw
            //away a forceDestroy option two such as "all(*|reveal) bottomoflibrary" before it ever
            //moved a card (Cosmic Cube). Give the new abilities their update now, as the game does.
            //Compared by pointer: taking nothing removes option one first, so the list may not be longer.
            vector<JGuiObject *> before(al->mObjects.begin(), al->mObjects.end());
            open->CheckUserInput(JGE_BTN_NEXT);
            for (size_t i = 0; i < al->mObjects.size(); i++)
                if (al->mObjects[i] && std::find(before.begin(), before.end(), al->mObjects[i]) == before.end())
                    ((ActionElement *) al->mObjects[i])->Update(0);
        }
    }
    else if (action.compare("done") == 0)
    {
        //no more targets, as the button of the player
        TargetChooser * tc = observer->getCurrentTargetChooser();
        if (!tc)
            tc = observer->mLayers->actionLayer()->getCurrentTargetChooser();
        if (game->reveal->nb_cards)
            observer->mLayers->actionLayer()->CheckUserInput(JGE_BTN_NEXT);
        else if (tc)
        {
            tc->done = true;
            tc->forceTargetListReadyByPlayer = 1;
            if (tc->source)
                observer->cardClick(tc->source, 0, false);
        }
    }
    else if (action.compare("notarget") == 0)
        observer->chooseNoTarget(); //"Confirm Selection" with nothing chosen
    else if (action.compare("confirm") == 0)
    {
        //"Confirm Selection": fewer cards than there could be
        if (TargetChooser * tc = observer->getCurrentTargetChooser())
        {
            tc->done = true;
            tc->autoChoice = false;
            observer->cardClick(tc->source, tc->source);
        }
    }
    else if (action.compare("unpay") == 0)
        observer->mLayers->actionLayer()->CheckUserInput(JGE_BTN_SEC); //the player gives up a cost
    else if (action.compare("mulligan") == 0)
    {
        observer->Mulligan(observer->currentlyActing());
    }
    else if (action.compare("keephand") == 0)
    {
        //London mulligan: commit to the hand; owe one bottomed card per
        //mulligan. The subsequent card-name clicks bottom them.
        Player * p = observer->currentlyActing();
        p->keptOpeningHand = true;
        p->cardsToBottom = p->handMulligans;
    }
    else if (action.find(" -momir- ") != string::npos)
    {
        int start = action.find(" -momir- ");
        int cardId = Rules::getMTGId(action.substr(start + 9).c_str());
        int cardIdHand = Rules::getMTGId(action.substr(0, start).c_str());
        MTGMomirRule * a = ((MTGMomirRule *) observer->mLayers->actionLayer()->getAbility(MTGAbility::MOMIR));
        a->reactToClick(Rules::getCardByMTGId(observer, cardIdHand), cardId);
        observer->mLayers->actionLayer()->stuffHappened = 1;
    }
    else if (openForcedTriggerMenu(clickTarget(action)))
    {
        //A trigger that targets ("@combatdamaged...:destroy target(...)") is built as a must
        //MayAbility around the target ability (AbilityFactory, "!activated && tc"), so it first
        //opens a one-entry menu whose only job is to arm the targeting step. A target click made
        //while that menu was up was swallowed and the payload resolved with nothing - wagic#47
        //row 1. Pick the entry, then replay this same command as the target click.
        DebugTrace("TESTSUITE opening the forced trigger menu before: " << action);
        observer->mLayers->actionLayer()->doReactTo(0);
        suite->currentAction--;
    }
    else if (action.find("p1") != string::npos || action.find("p2") != string::npos)
    {
        Player * p = observer->players[1];
        size_t start = action.find("p1");
        if (start != string::npos) p = observer->players[0];
        observer->cardClick(NULL, p);
    }
    else
    {
        int mtgid = Rules::getMTGId(action);
        Interruptible * toInterrupt = NULL;
        if (mtgid)
        {
            DebugTrace("TESTSUITE CARD ID:" << mtgid);
            toInterrupt = suite->getActionByMTGId(mtgid);
        }

        if (toInterrupt)
        {
            observer->stackObjectClicked(toInterrupt);
            return 1;
        }

        MTGCardInstance * card = NULL;
        for (int i = 0; i < 2 && !card; ++i) //cards that are shown come first
        {
            MTGGameZone * shown = observer->players[i]->game->reveal;
            for (int k = 0; k < shown->nb_cards && !card; ++k)
                if (shown->cards[k]->getMTGId() == mtgid)
                    card = shown->cards[k];
        }
        if (!card)
            card = getCard(action);
        if (card)
        {
            DebugTrace("TESTSUITE Clicking ON: " << card->name);
            card->currentZone->needShuffle = true; //mimic library shuffle
            observer->cardClick(card, card);
            castPastFlipSideMenu(card);
            observer->forceShuffleLibraries(); //mimic library shuffle
            return 1;
        }
    }
    return 0;
}

TestSuiteActions::TestSuiteActions()
{
    nbitems = 0;
}

void TestSuiteActions::add(string s)
{
    actions[nbitems] = s;
    nbitems++;
}


TestSuiteState::TestSuiteState()
{
    phase = MTG_PHASE_INVALID;
    players.clear();
}

TestSuiteState::~TestSuiteState() 
{
    if(players.size())
    {
        if(players[0])
            SAFE_DELETE(players[0]);
        if(players[1])
            SAFE_DELETE(players[1]);
    }
};

void TestSuiteState::parsePlayerState(int playerId, string s)
{
    if (!players[playerId]->parseLine(s))
    {
        //A typo'd key (e.g. "inhand:" for "hand:") used to vanish without a
        //trace, leaving the expected state silently empty and the test
        //vacuously green. Surface it in the results instead.
        std::cerr << "TESTSUITE: unparsed player-state line (typo'd key?): " << s << std::endl;
        DebugTrace("TESTSUITE: unparsed player-state line: " << s);
    }
}


string TestSuiteGame::getNextAction()
{
    currentAction++;
    if (actions.nbitems && currentAction <= actions.nbitems)
    {
        return actions.actions[currentAction - 1];
    }
    return "";
}

void TestSuiteGame::handleResults(bool wasAI, int error)
{
    testsuite->handleResults(wasAI, error);
};


void TestSuite::initGame(GameObserver* g)
{
    observer = g;
    //The first test runs slowly, the other ones run faster.
    //This way a human can see what happens when testing a specific file,
    // or go faster when it comes to the whole test suite.
    //Warning, putting this value too low (< 3) will give unexpected results
    if (!timerLimit)
    {
        timerLimit = SLOW_TEST;
    }
    else
    {
        timerLimit = FAST_TEST;
    }

    TestSuiteGame::initGame();
}

int TestSuiteGame::Log(const char * text)
{
    ofstream file;
    if (JFileSystem::GetInstance()->openForWrite(file, "test/results.html", ios_base::app))
    {
        file << text;
        file << "\n";
        file.close();
    }

    DebugTrace(text);
    return 1;

}

void TestSuiteGame::assertGame()
{
    mMutex.lock();
    //compare the game state with the results
    char result[4096];
    sprintf(result, "<h3>%s</h3>", filename.c_str());
    Log(result);

    int error = 0;
    bool wasAI = false;

    for (size_t e = 0; e < doErrors.size(); ++e)
    {
        sprintf(result, "<span class=\"error\">==%s==</span><br />", doErrors[e].c_str());
        Log(result);
        error++;
    }
    doErrors.clear();

    if (observer->getCurrentGamePhase() != endState.phase)
    {
        //A garbage/uninitialized expected phase means the test file's
        //[ASSERT] section was missing or never parsed - report it instead
        //of indexing MTGPhaseNames out of bounds (used to crash).
        const char * expectedName = (endState.phase >= 0 && endState.phase < NB_MTG_PHASES)
            ? Constants::MTGPhaseNames[endState.phase].c_str()
            : "INVALID - missing/unparsed [ASSERT] section?";
        sprintf(result, "<span class=\"error\">==phase problem. Expected [ %s ](%i), got [ %s ](%i)==</span><br />",
            expectedName, endState.phase,
            Constants::MTGPhaseNames[observer->getCurrentGamePhase()].c_str(), observer->getCurrentGamePhase());
        Log(result);
        error++;
    }
    for (int i = 0; i < 2; i++)
    {
        TestSuiteAI * p = (TestSuiteAI *) (observer->players[i]);
        if (p->playMode == Player::MODE_AI) wasAI = true;

        if (p->life != endState.players[i]->life)
        {
            sprintf(result, "<span class=\"error\">==life problem for player %i. Expected %i, got %i==</span><br />", i,
                            endState.players[i]->life, p->life);
            Log(result);
            error++;
        }
        if (p->poisonCount != endState.players[i]->poisonCount)
        {
            sprintf(result, "<span class=\"error\">==poison counter problem for player %i. Expected %i, got %i==</span><br />", i,
                            endState.players[i]->poisonCount, p->poisonCount);
            Log(result);
            error++;
        }
        if (endState.players[i]->expectedSpeed >= 0 && p->speedCount != endState.players[i]->expectedSpeed)
        {
            sprintf(result, "<span class=\"error\">==speed problem for player %i. Expected %i, got %i==</span><br />", i,
                            endState.players[i]->expectedSpeed, p->speedCount);
            Log(result);
            error++;
        }
        if (endState.players[i]->expectedEnergy >= 0 && p->energyCount != endState.players[i]->expectedEnergy)
        {
            sprintf(result, "<span class=\"error\">==energy problem for player %i. Expected %i, got %i==</span><br />", i,
                            endState.players[i]->expectedEnergy, p->energyCount);
            Log(result);
            error++;
        }
        if (endState.players[i]->expectedTappedInPlay >= 0)
        {
            int tapped = 0;
            for (int k = 0; k < p->game->inPlay->nb_cards; k++)
                if (p->game->inPlay->cards[k]->isTapped())
                    tapped++;
            if (tapped != endState.players[i]->expectedTappedInPlay)
            {
                sprintf(result, "<span class=\"error\">==tapped battlefield cards problem for player %i. Expected %i, got %i==</span><br />", i,
                                endState.players[i]->expectedTappedInPlay, tapped);
                Log(result);
                error++;
            }
        }
        if (endState.players[i]->expectedHiddenInPlay >= 0)
        {
            GuiPlay * gp = observer->mLayers ? observer->mLayers->playLayer() : NULL;
            int hidden = gp ? gp->HiddenCount(p) : -1;
            if (hidden != endState.players[i]->expectedHiddenInPlay)
            {
                sprintf(result, "<span class=\"error\">==hidden battlefield cards problem for player %i. Expected %i, got %i==</span><br />", i,
                                endState.players[i]->expectedHiddenInPlay, hidden);
                Log(result);
                error++;
            }
        }
        //inplay:<aura>@<card> - that Aura is on the battlefield attached to that card
        for (size_t e = 0; e < endState.players[i]->attachments.size(); ++e)
        {
            const pair<string, string>& want = endState.players[i]->attachments[e];
            MTGCardInstance * aura = NULL;
            for (int k = 0; k < p->game->inPlay->nb_cards && !aura; k++)
                if (p->game->inPlay->cards[k] && specMatches(p->game->inPlay->cards[k], want.first))
                    aura = p->game->inPlay->cards[k];
            MTGCardInstance * host = aura ? dynamic_cast<MTGCardInstance *>(aura->target) : NULL;
            if (!host || !specMatches(host, want.second))
            {
                sprintf(result, "<span class=\"error\">==attach problem: '%s' (player %i) should be attached to '%s', is %s%s==</span><br />",
                                want.first.c_str(), i, want.second.c_str(), !aura ? "not on the battlefield" : host ? "attached to " : "attached to nothing",
                                host ? host->getName().c_str() : "");
                Log(result); error++;
            }
        }
        //pt:<name-or-id>=<P>/<T>
        for (size_t e = 0; e < endState.players[i]->expectedPT.size(); ++e)
        {
            string spec = endState.players[i]->expectedPT[e];
            size_t eq = spec.find('=');
            size_t sl = spec.find('/', eq == string::npos ? 0 : eq);
            if (eq == string::npos || sl == string::npos)
            {
                sprintf(result, "<span class=\"error\">==malformed pt: assertion '%s' (want pt:name=P/T)==</span><br />", spec.c_str());
                Log(result); error++; continue;
            }
            string who = spec.substr(0, eq);
            int wantP = atoi(spec.c_str() + eq + 1);
            int wantT = atoi(spec.c_str() + sl + 1);
            MTGCardInstance * found = NULL;
            int mtgid = Rules::getMTGId(who);
            for (int k = 0; k < p->game->inPlay->nb_cards && !found; k++)
            {
                MTGCardInstance * c = p->game->inPlay->cards[k];
                if (!c) continue;
                if (mtgid ? (c->getMTGId() == mtgid) : (c->getLCName() == who)) found = c;
            }
            //A token named like a database card (Gilt-Leaf Ambush's Elf Warriors) has its own id,
            //so the id never matches: fall back to the name.
            for (int k = 0; mtgid && k < p->game->inPlay->nb_cards && !found; k++)
                if (p->game->inPlay->cards[k] && p->game->inPlay->cards[k]->getLCName() == who)
                    found = p->game->inPlay->cards[k];
            if (!found)
            {
                sprintf(result, "<span class=\"error\">==pt: '%s' is not on player %i's battlefield==</span><br />", who.c_str(), i);
                Log(result); error++; continue;
            }
            if (found->getPower() != wantP || found->getToughness() != wantT)
            {
                sprintf(result, "<span class=\"error\">==pt problem for '%s' (player %i). Expected %i/%i, got %i/%i==</span><br />",
                                who.c_str(), i, wantP, wantT, found->getPower(), found->getToughness());
                Log(result); error++;
            }
        }
        //face:<name-or-id>=<id> - the face a card shows. The suite keeps a card's own id through a
        //transform (tests name cards by it), so this reads the face the engine tracks instead.
        for (size_t e = 0; e < endState.players[i]->expectedFaces.size(); ++e)
        {
            string spec = endState.players[i]->expectedFaces[e];
            size_t eq = spec.find('=');
            if (eq == string::npos)
            {
                sprintf(result, "<span class=\"error\">==malformed face: assertion '%s' (want face:name=id)==</span><br />", spec.c_str());
                Log(result); error++; continue;
            }
            string who = spec.substr(0, eq);
            int wantId = atoi(spec.c_str() + eq + 1);
            MTGCardInstance * found = NULL;
            int mtgid = Rules::getMTGId(who);
            for (int k = 0; k < p->game->inPlay->nb_cards && !found; k++)
            {
                MTGCardInstance * c = p->game->inPlay->cards[k];
                if (!c) continue;
                if (mtgid ? (c->getMTGId() == mtgid) : (c->getLCName() == who)) found = c;
            }
            if (!found)
            {
                sprintf(result, "<span class=\"error\">==face: '%s' is not on player %i's battlefield==</span><br />", who.c_str(), i);
                Log(result); error++; continue;
            }
            int got = found->faceMTGId ? found->faceMTGId : found->getMTGId();
            if (got != wantId)
            {
                sprintf(result, "<span class=\"error\">==face problem for '%s' (player %i). Expected face %i, got %i==</span><br />",
                                who.c_str(), i, wantId, got);
                Log(result); error++;
            }
        }
        //counter:<name-or-id>=<CounterName>[:<count>]
        for (size_t e = 0; e < endState.players[i]->expectedCounters.size(); ++e)
        {
            string spec = endState.players[i]->expectedCounters[e];
            size_t eq = spec.find('=');
            if (eq == string::npos)
            {
                sprintf(result, "<span class=\"error\">==malformed counter: assertion '%s' (want counter:name=CounterName[:n])==</span><br />", spec.c_str());
                Log(result); error++; continue;
            }
            string who = spec.substr(0, eq);
            string rest = spec.substr(eq + 1);
            int wantN = -1;
            size_t colon = rest.find(':');
            if (colon != string::npos) { wantN = atoi(rest.c_str() + colon + 1); rest = rest.substr(0, colon); }
            MTGCardInstance * found = NULL;
            int mtgid = Rules::getMTGId(who);
            for (int k = 0; k < p->game->inPlay->nb_cards && !found; k++)
            {
                MTGCardInstance * c = p->game->inPlay->cards[k];
                if (!c) continue;
                if (mtgid ? (c->getMTGId() == mtgid) : (c->getLCName() == who)) found = c;
            }
            //A token named like a database card (Gilt-Leaf Ambush's Elf Warriors) has its own id,
            //so the id never matches: fall back to the name.
            for (int k = 0; mtgid && k < p->game->inPlay->nb_cards && !found; k++)
                if (p->game->inPlay->cards[k] && p->game->inPlay->cards[k]->getLCName() == who)
                    found = p->game->inPlay->cards[k];
            if (!found)
            {
                sprintf(result, "<span class=\"error\">==counter: '%s' is not on player %i's battlefield==</span><br />", who.c_str(), i);
                Log(result); error++; continue;
            }
            //The harness lowercases every line it reads, but Counter::sameAs compares the
            //name exactly, so hasCounter() would never match a counter the DSL declared with
            //any capital in it ("Crewed", "Lore"). Walk the list case-insensitively instead.
            int got = 0;
            if (found->counters)
            {
                for (int ci = 0; ci < found->counters->mCount; ci++)
                {
                    Counter * c2 = found->counters->counters[ci];
                    if (!c2 || c2->nb <= 0) continue;
                    string a = c2->name, b = rest;
                    std::transform(a.begin(), a.end(), a.begin(), ::tolower);
                    std::transform(b.begin(), b.end(), b.begin(), ::tolower);
                    if (a == b) { got = c2->nb; break; }
                }
            }
            if ((wantN < 0 && got <= 0) || (wantN >= 0 && got != wantN))
            {
                sprintf(result, "<span class=\"error\">==counter problem for '%s' (player %i). Expected %s%s%i, got %i==</span><br />",
                                who.c_str(), i, rest.c_str(), wantN < 0 ? " at least " : " exactly ", wantN < 0 ? 1 : wantN, got);
                Log(result); error++;
            }
        }
        //type:<name-or-id>=<type>[,-<type>...] - types, or keyword abilities, a card in play has;
        //facedown:<morph|disguise|manifest|cloak|back> and ward:<n> check a face-down card's state
        for (size_t e = 0; e < endState.players[i]->expectedTypes.size(); ++e)
        {
            string spec = endState.players[i]->expectedTypes[e];
            size_t eq = spec.find('=');
            if (eq == string::npos)
            {
                sprintf(result, "<span class=\"error\">==malformed type: assertion '%s' (want type:name=type[,-type])==</span><br />", spec.c_str());
                Log(result); error++; continue;
            }
            string who = spec.substr(0, eq);
            MTGCardInstance * found = NULL;
            int mtgid = Rules::getMTGId(who);
            for (int k = 0; k < p->game->inPlay->nb_cards && !found; k++)
            {
                MTGCardInstance * c = p->game->inPlay->cards[k];
                if (!c) continue;
                if (mtgid ? (c->getMTGId() == mtgid) : (c->getLCName() == who)) found = c;
            }
            //A token named like a database card (Gilt-Leaf Ambush's Elf Warriors) has its own id,
            //so the id never matches: fall back to the name.
            for (int k = 0; mtgid && k < p->game->inPlay->nb_cards && !found; k++)
                if (p->game->inPlay->cards[k] && p->game->inPlay->cards[k]->getLCName() == who)
                    found = p->game->inPlay->cards[k];
            //then exile, for a card exiled face down (hideaway: facedown:back)
            for (int k = 0; k < p->game->exile->nb_cards && !found; k++)
            {
                MTGCardInstance * c = p->game->exile->cards[k];
                if (c && (mtgid ? (c->getMTGId() == mtgid) : (c->getLCName() == who))) found = c;
            }
            if (!found)
            {
                sprintf(result, "<span class=\"error\">==type: '%s' is not on player %i's battlefield==</span><br />", who.c_str(), i);
                Log(result); error++; continue;
            }
            vector<string> wanted = split(spec.substr(eq + 1), ',');
            for (size_t w = 0; w < wanted.size(); ++w)
            {
                string t = wanted[w];
                bool absent = t.size() && t[0] == '-';
                if (absent) t = t.substr(1);
                int ab = -1;
                for (int a = 0; a < Constants::NB_BASIC_ABILITIES; a++)
                    if (t == Constants::MTGBasicAbilities[a]) { ab = a; break; }
                bool has;
                if (t.find("facedown:") == 0)
                    has = found->faceDownKind() == t.substr(9);
                else if (t.find("ward:") == 0)
                    has = found->faceDownWard() == atoi(t.c_str() + 5);
                else
                    has = ab >= 0 ? (found->has(ab) != 0) : (found->hasType(t) != 0);
                if (has == absent)
                {
                    sprintf(result, "<span class=\"error\">==type problem for '%s' (player %i). Expected %s%s==</span><br />",
                                    who.c_str(), i, absent ? "no " : "", t.c_str());
                    Log(result); error++;
                }
            }
        }
        if (!p->getManaPool()->canAfford(endState.players[i]->getManaPool(),0))
        {
            sprintf(result, "<span class=\"error\">==Mana problem. Was expecting %i but got %i for player %i==</span><br />",
                            endState.players[i]->getManaPool()->getConvertedCost(), p->getManaPool()->getConvertedCost(), i);
            Log(result);
            error++;
        }
        if (!endState.players[i]->getManaPool()->canAfford(p->getManaPool(),0))
        {
            sprintf(result, "<span class=\"error\">==Mana problem. Was expecting %i but got %i for player %i==</span><br />",
                            endState.players[i]->getManaPool()->getConvertedCost(), p->getManaPool()->getConvertedCost(), i);
            Log(result);

            if ( endState.players[i]->getManaPool()->getConvertedCost() == p->getManaPool()->getConvertedCost())
            {
                sprintf(result, "<span class=\"error\">====(Apparently Mana Color issues since converted cost is the same)==</span><br />");
                Log(result);
            }
            error++;

        }
        MTGGameZone * playerZones[] = { p->game->graveyard, p->game->library, p->game->hand, p->game->inPlay, p->game->commandzone, p->game->sideboard, p->game->removedFromGame };
        MTGGameZone * endstateZones[] = { endState.players[i]->game->graveyard,
                                         endState.players[i]->game->library,
                                         endState.players[i]->game->hand,
                                         endState.players[i]->game->inPlay,
                                         endState.players[i]->game->commandzone,
                                         endState.players[i]->game->sideboard,
                                         endState.players[i]->game->removedFromGame };
        for (int j = 0; j < 7; j++)
        {
            MTGGameZone * zone = playerZones[j];
            if (zone->nb_cards != endstateZones[j]->nb_cards)
            {
                sprintf(
                                result,
                                "<span class=\"error\">==Card number not the same in player %i's %s==, expected %i, got %i</span><br />",
                                i, zone->getName(), endstateZones[j]->nb_cards, zone->nb_cards);
                Log(result);
                error++;
            }
            for (size_t k = 0; k < (size_t)endstateZones[j]->nb_cards; k++)
            {
                MTGCardInstance* cardToCheck = (k<endstateZones[j]->cards.size())?endstateZones[j]->cards[k]:0;
                if(cardToCheck)
                {   // Can be NULL if used "*" in the testcase.
                    MTGCardInstance* card = Rules::getCardByMTGId(observer, cardToCheck->getId());
                    //No card with that id anywhere in the game used to pass silently: an
                    //asserted token that was never created (inplay:-541125) proved nothing
                    //(Old Rutstein, 2026-11-16). Only the zone counts were checked.
                    //A card of the same NAME in the zone still passes: a transformed DFC keeps
                    //its front face's id while the test names the back face, and a token or
                    //card can come from another printing (21 existing tests rely on this).
                    if (card == 0)
                    {
                        bool sameName = false;
                        for (int c = 0; c < zone->nb_cards && !sameName; c++)
                            if (zone->cards[c] && zone->cards[c]->getLCName() == cardToCheck->getLCName())
                                sameName = true;
                        if (!sameName)
                        {
                            sprintf(result, "<span class=\"error\">==No card with id %i or named '%s' is in player %i's %s==</span><br />",
                                cardToCheck->getId(), cardToCheck->getName().c_str(), i, zone->getName());
                            Log(result);
                            error++;
                        }
                    }
                    else if (!zone->hasCard(card))
                    {
                        sprintf(result, "<span class=\"error\">==Card ID not the same. Didn't find %i</span><br />", card->getId());
                        Log(result);
                        error++;
                    }
                }
            }
        }
    }
    handleResults(wasAI, error);

    if(!error)
        Log("<span class=\"success\">==Test Successful !==</span>");
    else
        Log("<span class=\"error\">==Test Failed !==</span>");
#ifdef CAPTURE_STDERR
    if (error)
    {
        OutputCapturer::debugAndClear();
    } else
    {
        OutputCapturer::clear();
    }
#endif
    mMutex.unlock();
}

void TestSuite::handleResults(bool wasAI, int error)
{
    if (wasAI)
    {
        nbAITests++;
        if (error)
        {
            nbAIFailed++;
        }
    }
    else
    {
        nbTests++;
        if (error)
        {
            nbFailed++;
        }
    }
}

TestSuite::~TestSuite()
{
  mProcessing = false;
  while(mWorkerThread.size())
  {
    mWorkerThread.back()->join();
    SAFE_DELETE(mWorkerThread.back());
    mWorkerThread.pop_back();
  }

  observer = 0;
}

TestSuite::TestSuite(const char * filename)
    : TestSuiteGame(0), mRules(0), mProcessing(false)
{
    timerLimit = 0;
    testsuite = this;
    
    std::string s;
    nbfiles = 0;
    currentfile = 0;
    hasScenario = false;
    nbFailed = 0;
    nbTests = 0;
    nbAIFailed = 0;
    nbAITests = 0;
    int comment = 0;
    seed = 0;
    forceAbility = false;
    groupedTypeMenu = false;
    opening = false;
    triggerOrder = 0;
    aiMaxCalls = -1;
    startTime = JGEGetTime();
    endTime = startTime;
    std::string contents;
    if (JFileSystem::GetInstance()->readIntoString(filename, contents))
    {
        std::stringstream stream(contents);
        while (std::getline(stream, s))
        {
            if (!s.size()) continue;
            if (s[s.size() - 1] == '\r') s.erase(s.size() - 1); //Handle DOS files
            if (!s.size()) continue;
            if (s[0] == '/' && s[1] == '*') comment = 1;
            if (s[0] && s[0] != '#' && !comment)
            {
                //WAGIC_TESTSUITE_ONLY=<substring> runs just the matching tests. The full
                //suite is the right default for regression, but useless for "check this
                //one card" - which is most of what the suite gets used for by hand. Inert
                //when the variable is unset, so the default run is unchanged.
                const char * onlyFilter = getenv("WAGIC_TESTSUITE_ONLY");
                if (onlyFilter && *onlyFilter)
                {
                    //Several substrings may be given, separated by '|'.
                    string filters(onlyFilter);
                    bool match = false;
                    size_t from = 0;
                    while (!match && from <= filters.size())
                    {
                        size_t bar = filters.find('|', from);
                        string one = filters.substr(from, bar == string::npos ? string::npos : bar - from);
                        if (!one.empty() && s.find(one) != string::npos) match = true;
                        if (bar == string::npos) break;
                        from = bar + 1;
                    }
                    if (!match) continue;
                }
                else if (s.find("scenario") != string::npos)
                {
                    //Scenarios hand control to a human ([DO] ... human) and never assert,
                    //so they would stall an unattended run. They are opt-in only: name one
                    //in WAGIC_TESTSUITE_ONLY to play it.
                    continue;
                }
                if (s.find("scenario") != string::npos) hasScenario = true;
                files.push_back(s);
                nbfiles++;
            }
            if (s[0] == '*' && s[1] == '/') comment = 0;
        }
    }

    //If more than 1 test, prefecth names to make the suite run faster
    if (nbfiles > 1)
        MTGCollection()->prefetchCardNameCache();


    ofstream file2;
    if (JFileSystem::GetInstance()->openForWrite(file2, "/test/results.html"))
    {
        file2 << "<html><head>";
#ifdef WIN32
        file2 << "<meta http-equiv=\"refresh\" content=\"10\" >";
#endif
        file2 << "<STYLE type='text/css'>";
        file2 << ".success {color:green}\n";
        file2 << ".error {color:red}\n";
        file2 << "</STYLE></head><body>\n";
        file2.close();
    }

    SAFE_DELETE(observer);
}

int TestSuite::loadNext()
{
    endTime = JGEGetTime();
    summoningSickness = 0;
    seed = 0;
    aiMaxCalls = -1;
    if (!nbfiles) return 0;

    filename = getNextFile();
    if (filename == "") {
        // we let GameStateDuel delete the latest gameObserver.
        mProcessing = false;
        observer = 0;
        return 0;
    }

    if (filename == "+pregametests")
    {
        pregameTests();
        return loadNext();
    }

    if(!mProcessing)
    {   // "I don't like to wait" mode
        joinWorkers();
        mProcessing = true;

        size_t thread_count = 1;
#ifdef QT_CONFIG
        thread_count = QThread::idealThreadCount();
#elif defined(IOS)
        thread_count = 6;
#else
        thread_count = 4;
#endif
        if (hasScenario)
            thread_count = 1;
        for(size_t i = 0; i < (thread_count-1); i++)
            mWorkerThread.push_back(new boost::thread(ThreadProc, this));
    }

    cleanup();
    bool loaded;
    {
        //Serialized with the worker threads' loads (see ThreadProc)
        boost::mutex::scoped_lock lock(mMutex);
        loaded = load();
    }
    if (!loaded)
    {
        //A registered test file that cannot be loaded used to be skipped
        //silently, understating the test count and hiding dead entries.
        char buf[4096];
        sprintf(buf, "<h3>%s</h3>", filename.c_str());
        Log(buf);
        Log("<span class=\"error\">==Could not load test file==</span><br />");
        handleResults(false, 1);
        return loadNext();
    }
    else
        cout << "Starting test : " << files[currentfile - 1] << endl;
    return currentfile;
}

void TestSuite::joinWorkers()
{
    mProcessing = false;
    while(mWorkerThread.size())
    {
        mWorkerThread.back()->join();
        SAFE_DELETE(mWorkerThread.back());
        mWorkerThread.pop_back();
    }
}

void TestSuite::ThreadProc(void* inParam)
{
    LOG("Entering TestSuite::ThreadProc");
    TestSuite* instance = reinterpret_cast<TestSuite*>(inParam);
#ifdef CAPTURE_STDERR
    OutputCapturer::debugAndClear();
#endif
    if (instance)
    {
        string filename;
        float counter = 1.0f;
        while(instance->mProcessing && (filename = instance->getNextFile()) != "")
        {
            if (filename == "+pregametests")
            {   //Directive, not a file: mirror loadNext()'s handling (line ~627)
                //so the worker loop doesn't report our fork's pregame directive
                //as an unloadable test. Upstream #1168's loader had no such
                //directive, so its ThreadProc reported it as "Could not load".
                instance->pregameTests();
                continue;
            }
            TestSuiteGame * theGame = NULL;
            {
                //File reads and the lazily-populated card collection are not
                //thread-safe: unserialized concurrent loads spuriously failed,
                //making tests randomly report "Could not load test file" (or,
                //before that was reported at all, silently vanish from the
                //results). Serialize the load; the game itself runs unlocked.
                boost::mutex::scoped_lock lock(mMutex);
                theGame = NEW TestSuiteGame(instance, filename);
            }
            if(theGame->isOK)
            {
                theGame->observer->loadTestSuitePlayer(0, theGame);
                theGame->observer->loadTestSuitePlayer(1, theGame);

                theGame->observer->startGame(theGame->gameType, /*instance->mRules*/Rules::getRulesByFilename("testsuite.txt"));
                //Mirror the GameStateDuel path: without this, a test's "seed"
                //directive only took effect when the MAIN thread ran it -
                //worker-run games kept the ctor's time(0) seed and seeded
                //tests (die rolls, coin flips) failed randomly in the suite
                //while passing solo.
                if (theGame->seed)
                    theGame->observer->resetSeed(theGame->seed);
                theGame->initGame();

                while(!theGame->observer->didWin())
                    theGame->observer->Update(counter++);
                if (theGame->currentAction <= theGame->actions.nbitems)
                    cout << "NO RESULT: " << filename << " (the duel was over before the test was)" << endl;
            }
            else
            {
                //Report unloadable tests instead of skipping them silently
                char buf[4096];
                sprintf(buf, "<h3>%s</h3>", filename.c_str());
                theGame->Log(buf);
                theGame->Log("<span class=\"error\">==Could not load test file==</span><br />");
                theGame->handleResults(false, 1);
            }
            SAFE_DELETE(theGame);
        }
    }
    LOG("Leaving TestSuite::ThreadProc");
}

int TestSuite::run()
{
  mProcessing = true;
//  loadNext();
  ThreadProc(this);

  return nbFailed + nbAIFailed;
}


void TestSuiteActions::cleanup()
{
    nbitems = 0;
}

void TestSuiteState::cleanup(TestSuiteGame* tsGame)
{
    for (size_t i = 0; i < players.size(); i++)
    {
        SAFE_DELETE(players[i]);
    }
    players.clear();

    players.push_back(new TestSuiteAI(tsGame, 0));
    players.push_back(new TestSuiteAI(tsGame, 1));
}

void TestSuite::cleanup()
{
    currentAction = 0;
    observer = 0;
    initState.cleanup(this);
    endState.cleanup(this);
    actions.cleanup();
}


bool TestSuiteGame::load()
{
    doErrors.clear();
    summoningSickness = 0;
    forceAbility = false;
    groupedTypeMenu = false;
    opening = false;
    triggerOrder = 0;
    gameType = GAME_TYPE_CLASSIC;

    std::string s;

    int state = -1;

    std::string contents;
    if (JFileSystem::GetInstance()->readIntoString("test/"+filename, contents))
    {
        std::stringstream stream(contents);
        while (std::getline(stream, s))
        {
            if (!s.size()) continue;
            if (s[s.size() - 1] == '\r') s.erase(s.size() - 1); //Handle DOS files
            if (!s.size()) continue;
            if (s[0] == '#') continue;
            std::transform(s.begin(), s.end(), s.begin(), ::tolower);
            if (s.compare("summoningsickness") == 0)
            {
                summoningSickness = 1;
                continue;
            }
            if (s.compare("forceability") == 0)
            {
                forceAbility = true;
                continue;
            }
            if (s.compare("groupedtypemenu") == 0)
            {
                groupedTypeMenu = true;
                continue;
            }
            if (s.compare("opening") == 0)
            {
                opening = true;
                continue;
            }
            if (s.compare("triggerorder") == 0)
            {
                triggerOrder = ActionStack::TRIGGER_ORDER_ASK;
                continue;
            }
            if (s.compare("triggerorder auto") == 0)
            {
                triggerOrder = ActionStack::TRIGGER_ORDER_AUTO;
                continue;
            }
            if (s.find("seed ") == 0)
            {
                seed = atoi(s.substr(5).c_str());
                continue;
            }
            if (s.find("aicalls ") == 0)
            {
                aiMaxCalls = atoi(s.substr(8).c_str());
                continue;
            }
            if (s.compare("momir") == 0)
            {
                gameType = GAME_TYPE_MOMIR;
                continue;
            }
            switch (state)
            {
            case -1:
                if (s.compare("[init]") == 0) state++;
                break;
            case 0:
                if (s.compare("[player1]") == 0)
                {
                    state++;
                }
                else
                {
                    initState.phase = PhaseRing::phaseStrToInt(s);
                }
                break;
            case 1:
                if (s.compare("[player2]") == 0)
                {
                    state++;
                }
                else
                {
                    initState.parsePlayerState(0, s);
                }
                break;
            case 2:
                if (s.compare("[do]") == 0)
                {
                    state++;
                }
                else
                {
                    initState.parsePlayerState(1, s);
                }
                break;
            case 3:
                if (s.compare("[assert]") == 0)
                {
                    state++;
                }
                else
                {
                    actions.add(s);
                }
                break;
            case 4:
                if (s.compare("[player1]") == 0)
                {
                    state++;
                }
                else
                {
                    endState.phase = PhaseRing::phaseStrToInt(s);
                }
                break;
            case 5:
                if (s.compare("[player2]") == 0)
                {
                    state++;
                }
                else
                {
                    endState.parsePlayerState(0, s);
                }
                break;
            case 6:
                if (s.compare("[end]") == 0)
                {
                    state++;
                }
                else
                {
                    endState.parsePlayerState(1, s);
                }
                break;
            }
        }
    }
    else
    {
        return false;
    }
    return true;
}

void TestSuite::pregameTests()
{
    //Test Booster Generation
    srand(1024);
    char result[1024];
    ShopBooster sb;
    for (int i = 0; i < 5; i++)
    {
        nbTests++;
        sprintf(result, "<h3>pregame/BoosterTest#%i</h3>", i);
        Log(result);
        if (!sb.unitTest()) nbFailed++;
    }

    //Pack templates must load through JFileSystem (core.zip on Android), not a
    //raw fopen relative to the cwd. The harness runs one level above Res/, so a
    //raw fopen of "packs/..." fails here exactly as it did on the Galaxy Tab S9.
    nbTests++;
    Log("<h3>pregame/DraftPackTemplate</h3>");
    MTGPack draftPack;
    draftPack.load("packs/draft_booster.txt");
    if (!draftPack.isValid())
    {
        Log("<span class=\"error\">packs/draft_booster.txt did not load through JFileSystem</span><br />");
        nbFailed++;
    }

    //Draft bots judge cards by what they do (upstream #1211). The draft smoke test itself runs after the suite (Qtconsole.cpp)
    nbTests++;
    Log("<h3>pregame/DraftScoring</h3>");
    if (!runDraftScoringTest())
    {
        Log("<span class=\"error\">a bot took the rare wall over Doom Blade</span><br />");
        nbFailed++;
    }

    //A new TaskList must start INACTIVE whatever the heap held before. Build it
    //over bytes that read as TASKS_ACTIVE: with mState uninitialized the duel
    //drew the task board's full-screen dim (Galaxy Tab S9, 2026-10-25).
    nbTests++;
    Log("<h3>pregame/TaskListStartsInactive</h3>");
    {
        void * raw = ::operator new(sizeof(TaskList));
        memset(raw, TaskList::TASKS_ACTIVE, sizeof(TaskList));
        TaskList * tl = new (raw) TaskList();
        int state = tl->getState();
        tl->~TaskList();
        ::operator delete(raw);
        if (state != TaskList::TASKS_INACTIVE)
        {
            Log("<span class=\"error\">a new TaskList did not start TASKS_INACTIVE</span><br />");
            nbFailed++;
        }
    }

    //A subtype's parent type is the one most cards file it under, not whichever card filed it last:
    //that made "loses all creature types" (116 cards) depend on the order the primitive files were
    //read, which differs between readdir, core.zip and Android. And a creature's or Kindred card's
    //subtypes are creature types whatever its other types ("Enchantment Creature", "Kindred Instant").
    nbTests++;
    Log("<h3>pregame/SubtypeParentByMajority</h3>");
    {
        Subtypes st;
        for (int i = 0; i < 3; i++)
        {
            st.add("Bear", Subtypes::TYPE_CREATURE);
            st.add("Forest", Subtypes::TYPE_LAND);
        }
        st.add("Bear", Subtypes::TYPE_ENCHANTMENT); //filed last, but a minority
        st.add("Forest", Subtypes::TYPE_CREATURE);  //Dryad Arbor
        bool ok = st.isSubtypeOfType(st.find("Bear"), Subtypes::TYPE_CREATURE)
            && st.isSubtypeOfType(st.find("Forest"), Subtypes::TYPE_LAND);
        CardPrimitive enchantmentCreature;
        enchantmentCreature.setType("Enchantment");
        enchantmentCreature.setSubtype("Creature");
        enchantmentCreature.setSubtype("Zzpregamebeast");
        CardPrimitive kindredInstant;
        kindredInstant.setType("Kindred");
        kindredInstant.setSubtype("Instant");
        kindredInstant.setSubtype("Zzpregameangel");
        ok = ok && MTGAllCards::isSubtypeOfType(MTGAllCards::findType("Zzpregamebeast"), Subtypes::TYPE_CREATURE)
            && MTGAllCards::isSubtypeOfType(MTGAllCards::findType("Zzpregameangel"), Subtypes::TYPE_CREATURE);
        if (!ok)
        {
            sprintf(result, "<span class=\"error\">subtype parent types are not by majority / creature-first: Bear %i Forest %i beast %i angel %i</span><br />",
                (int) st.isSubtypeOfType(st.find("Bear"), Subtypes::TYPE_CREATURE), (int) st.isSubtypeOfType(st.find("Forest"), Subtypes::TYPE_LAND),
                (int) MTGAllCards::isSubtypeOfType(MTGAllCards::findType("Zzpregamebeast"), Subtypes::TYPE_CREATURE),
                (int) MTGAllCards::isSubtypeOfType(MTGAllCards::findType("Zzpregameangel"), Subtypes::TYPE_CREATURE));
            Log(result);
            nbFailed++;
        }
    }

    //Computer decks: every card line must resolve through the real deck loader. MTGDeck drops an
    //unknown card name silently, so a typo, or a card whose name changed, shows up only as a short
    //deck. The count a deck should have is summed from its own lines ("name (SET) * n", or one card).
    {
        nbTests++;
        Log("<h3>pregame/AIDecks</h3>");
        int checked = 0;
        for (int n = 1; n <= 300; n++)
        {
            char path[64];
            sprintf(path, "ai/baka/deck%i.txt", n);
            string contents;
            if (!JFileSystem::GetInstance()->readIntoString(path, contents))
                continue;
            int expected = 0;
            std::istringstream lines(contents);
            string line;
            while (std::getline(lines, line))
            {
                size_t start = line.find_first_not_of(" \t\r");
                if (start == string::npos || line[start] == '#')
                    continue;
                size_t star = line.rfind('*');
                int count = (star == string::npos) ? 0 : atoi(line.c_str() + star + 1);
                expected += count > 0 ? count : 1;
            }
            checked++;
            MTGDeck deck(path, MTGCollection());
            if (deck.totalCards() != expected)
            {
                sprintf(result, "<span class=\"error\">%s loaded %i cards, its lines list %i</span><br />", path, deck.totalCards(), expected);
                Log(result);
                nbFailed++;
            }
        }
        sprintf(result, "%i computer decks checked<br />", checked);
        Log(result);
    }

    //A language file's lines without "=" are no entries: an empty line or a comment read as one made an empty
    //menu title show the comment that ends lang/en.txt
    {
        nbTests++;
        Log("<h3>pregame/LangFileLines</h3>");
        string english = "#LANG:English\r\n\r\n#this file is here only to allow people to choose english";
        Dictionary plain;
        plain.read(english);
        string other = "Yes=Oui\n\nno sign here\n";
        Dictionary french;
        french.read(other);
        const char * yes = french.find("Yes");
        if (plain.find("") || french.find("") || french.find("no sign here") || !yes || string(yes) != "Oui")
        {
            Log("<span class=\"error\">a line without = became an entry, or Yes=Oui was lost</span><br />");
            nbFailed++;
        }
    }
}

boost::mutex TestSuiteGame::mMutex;

TestSuiteGame::~TestSuiteGame()
{
    SAFE_DELETE(observer);
}

TestSuiteGame::TestSuiteGame(TestSuite* testsuite)
    : summoningSickness(0), forceAbility(false), groupedTypeMenu(false), opening(false), triggerOrder(0), gameType(GAME_TYPE_CLASSIC), timerLimit(0),
      currentAction(0), observer(0), testsuite(testsuite)
{
}

TestSuiteGame::TestSuiteGame(TestSuite* testsuite, string _filename)
    : summoningSickness(0), forceAbility(false), groupedTypeMenu(false), opening(false), triggerOrder(0), gameType(GAME_TYPE_CLASSIC), timerLimit(FAST_TEST),
      currentAction(0), observer(0), testsuite(testsuite)
{
    filename = _filename;
    observer = new GameObserver();

    initState.cleanup(this);
    endState.cleanup(this);

    isOK = load();
}

void TestSuiteGame::ResetManapools()
{
    for (int i = 0; i < 2; ++ i)
        observer->players[i]->getManaPool()->copy(initState.players[i]->getManaPool());
}


void TestSuiteGame::initGame()
{
    DebugTrace("TESTSUITE Init Game");
    humanControl = false;
    aiChooses = false;
    stallAction = -1;
    stallCount = 0;
    observer->phaseRing->goToPhase(initState.phase, observer->players[0], false);
    observer->setCurrentGamePhase(initState.phase);
    //A test or scenario is a position, not a new game: no opening, unless the test asks for one
    observer->openingActive = false;
    observer->hadOpening = false;
    for (size_t i = 0; i < observer->players.size(); i++)
        observer->players[i]->openingStage = Player::OPENING_DONE;

    observer->resetStartupGame();
    observer->mLayers->stackLayer()->triggerOrderMode = triggerOrder;

    vector<pair<int, MTGCardInstance *> > deferredAuras;
    for (int i = 0; i < 2; i++)
    {        
        AIPlayerBaka * p = (AIPlayerBaka *) (observer->players[i]);
        p->forceBestAbilityUse = forceAbility;
        p->life = initState.players[i]->life;
        p->poisonCount = initState.players[i]->poisonCount;
        p->speedCount = initState.players[i]->speedCount;
        p->energyCount = initState.players[i]->energyCount;
        stringstream stream;
        initState.players[i]->getRandomGenerator()->saveLoadedRandValues(stream);
        p->getRandomGenerator()->loadRandValues(stream.str());
        MTGGameZone * playerZones[] = { p->game->graveyard, p->game->library, p->game->hand, p->game->inPlay, p->game->commandzone, p->game->sideboard, p->game->removedFromGame };
        MTGGameZone * loadedPlayerZones[] = { initState.players[i]->game->graveyard,
                                              initState.players[i]->game->library,
                                              initState.players[i]->game->hand,
                                              initState.players[i]->game->inPlay,
                                              initState.players[i]->game->commandzone,
                                              initState.players[i]->game->sideboard,
                                              initState.players[i]->game->removedFromGame };
        for (int j = 0; j < 7; j++)
        {
            MTGGameZone * zone = playerZones[j];
            for (size_t k = 0; k < loadedPlayerZones[j]->cards.size(); k++)
            {
                MTGCardInstance * card = NULL;
                if (zone != p->game->library)
                {
                    //Take it off the TOP of this player's library (see buildDeck), so a card that
                    //is also listed in library: never takes one of the library's own copies.
                    int wanted = loadedPlayerZones[j]->cards[k]->getId();
                    for (int c = p->game->library->nb_cards - 1; c >= 0 && !card; --c)
                        if (p->game->library->cards[c] && p->game->library->cards[c]->getMTGId() == wanted)
                            card = p->game->library->cards[c];
                    if (!card)
                        card = Rules::getCardByMTGId(observer, wanted);
                }
                if (card && zone != p->game->library)
                {
                    if (zone == p->game->inPlay && attachSpecFor(initState.players[i], card))
                    {
                        //Seeded after everything else, once the card it enchants is in play.
                        deferredAuras.push_back(make_pair(i, card));
                        continue;
                    }
                    if (zone == p->game->inPlay)
                    {
                        //MTGCardInstance * copy = p->game->putInZone(card, p->game->library, p->game->stack);
                        MTGCardInstance * copy = zone->owner->game->putInZone(card, p->game->library, p->game->stack);
                        //putInZone returns NULL when the move does not happen, and Spell's
                        //constructor dereferences its card immediately (getCurrentZone), so
                        //passing the result through unchecked turns a bad [INIT] line into a
                        //hard crash at startup with no indication of which card caused it.
                        //It is not always the test file's fault: Rules::getCardByMTGId
                        //searches BOTH players and ALL zones, so it can hand back a card an
                        //earlier INIT card's ETB (or a shuffle) already moved out of the
                        //library - which depends on RNG state carried over from previous
                        //tests, and is why this once presented as a random, order-dependent
                        //segfault. Name the card and carry on either way.
                        if (!copy)
                        {
                            DebugTrace("TESTSUITE: could not put '" << card->getName()
                                       << "' into play for player " << i
                                       << " - skipping it. It may not be in that library:"
                                       << " an earlier card's effect can move it.");
                            continue;
                        }
                        Spell * spell = NEW Spell(observer, copy);
                        spell->resolve();
                        if (!summoningSickness && (size_t)p->game->inPlay->nb_cards > k) p->game->inPlay->cards[k]->summoningSickness = 0;
                        delete spell;
                    }
                    else
                    {
                        if (!p->game->library->hasCard(card))
                        {
                            LOG ("TESTUITE ERROR, CARD NOT FOUND IN LIBRARY\n");
                        }
                        //p->game->putInZone(card, p->game->library, zone);
                        zone->owner->game->putInZone(card, p->game->library, zone);
                    }
                }
                else
                {
                    if (!card)
                    {
                        LOG ("TESTUITE ERROR, card is NULL\n");
                    }
                }
            }
            zone->cardsSeenThisTurn.clear(); //don't consider those cards as having moved in this area during this turn
        }
        p->game->stack->cardsSeenThisTurn.clear(); //don't consider those cards as having moved in this area during this turn

    }

    //inplay:<aura>@<card>: the Aura resolves with its target already set, which is how
    //AANewTarget attaches a Role (retargetfromplay). Done last so the enchanted card - either
    //player's, wherever it was listed - is already on the battlefield.
    for (size_t d = 0; d < deferredAuras.size(); d++)
    {
        int i = deferredAuras[d].first;
        MTGCardInstance * card = deferredAuras[d].second;
        Player * p = observer->players[i];
        const string& onto = attachSpecFor(initState.players[i], card)->second;
        MTGCardInstance * host = NULL;
        for (int pi = 0; pi < 2 && !host; pi++)
        {
            MTGGameZone * inPlay = observer->players[pi]->game->inPlay;
            for (int k = 0; k < inPlay->nb_cards && !host; k++)
                if (inPlay->cards[k] && specMatches(inPlay->cards[k], onto))
                    host = inPlay->cards[k];
        }
        if (!host)
        {
            std::cerr << "TESTSUITE: inplay: " << card->getName() << "@" << onto << " - nothing called '" << onto << "' is on the battlefield" << std::endl;
            DebugTrace("TESTSUITE: no battlefield card '" << onto << "' to attach " << card->getName() << " to");
        }
        //Straight onto the battlefield, not via the stack: Spell::resolve's stack-to-battlefield
        //move makes a new instance and the target set here would not survive it.
        MTGCardInstance * copy = p->game->putInZone(card, p->game->library, p->game->battlefield);
        if (!copy)
            continue;
        Spell * spell = NEW Spell(observer, copy);
        spell->source->target = host;
        spell->resolve();
        delete spell;
        p->game->inPlay->cardsSeenThisTurn.clear();
        p->game->stack->cardsSeenThisTurn.clear();
    }
    //WAGIC_TRIGGER_LABELS=1: list how the trigger order menu would describe each trigger in play
    //(a wording review aid; read the log of a failing run, where the trace is kept)
    if (getenv("WAGIC_TRIGGER_LABELS"))
    {
        ActionLayer * al = observer->mLayers->actionLayer();
        for (size_t i = 0; i < al->mObjects.size(); i++)
        {
            GenericTriggeredAbility * gta = dynamic_cast<GenericTriggeredAbility *>(al->mObjects[i]);
            if (gta && gta->source)
                DebugTrace("TRIGGER LABEL | " << gta->source->name << " | @" << gta->triggerSpec << ":" << gta->effectLine
                           << " | " << ActionStack::triggerOrderLabel(gta) << " | " << ActionStack::triggerOrderLabel(gta, false));
        }
    }
    //The setup above is not this turn's history: Grizzly Bears listed in inplay: did not enter
    //this turn (Kinbinding, Thoughtweft Charge), and nothing it moved left or descended.
    for (int i = 0; i < 2; i++)
        for (size_t c = 0; c < initState.players[i]->commanders.size(); c++)
        {
            //The battlefield first, then the zones it can be cast from ("whenever your commander
            //enters": Search for Dagger).
            MTGPlayerCards * zones = observer->players[i]->game;
            MTGGameZone * places[] = { zones->inPlay, zones->commandzone, zones->hand };
            bool flagged = false;
            for (int z = 0; z < 3 && !flagged; z++)
                for (size_t k = 0; k < places[z]->cards.size() && !flagged; k++)
                {
                    MTGCardInstance * card = places[z]->cards[k];
                    if (specMatches(card, initState.players[i]->commanders[c]))
                    {
                        card->isCommander = 1;
                        flagged = true;
                    }
                }
        }
    for (int i = 0; i < 2; i++)
        observer->players[i]->resetTurnHistory();
    //"opening": the hands above are the opening hands; the test's [DO] answers the menus
    if (opening)
        observer->startOpening();
    DebugTrace("TESTUITE Init Game Done !");
}

MTGPlayerCards * TestSuiteGame::buildDeck(Player* player, int playerId)
{
    int list[100];
    int nbcards = 0;
    MTGPlayerCards * deck = NULL;

    if(initState.players.size() > (size_t)playerId)
    {
        //The library's own cards go in FIRST, so they sit at the bottom in their listed order;
        //initGame then takes every other zone's cards off the top, searching down. With the
        //graveyard first and a bottom-up search, an inplay Forest took the library's bottom
        //Forest and left its own copy on top: Branching Timeline revealed three basics instead of
        //the listed top three, in the harness and in John's scenario queue (2026-11-21).
        MTGGameZone * loadedPlayerZones[] = { initState.players[playerId]->game->library,
            initState.players[playerId]->game->graveyard,
            initState.players[playerId]->game->hand,
            initState.players[playerId]->game->removedFromGame,
            initState.players[playerId]->game->commandzone,
            initState.players[playerId]->game->sideboard,
            initState.players[playerId]->game->inPlay };

        for (int j = 0; j < 7; j++)
        {
            for (size_t k = 0; k < loadedPlayerZones[j]->cards.size(); k++)
            {
                int cardid = loadedPlayerZones[j]->cards[k]->getId();
                list[nbcards] = cardid;
                nbcards++;
            }
        }
        deck = NEW MTGPlayerCards(player, list, nbcards);
    }
    else
    {
        deck = NEW MTGPlayerCards();
    }

    return deck;
}

#endif
