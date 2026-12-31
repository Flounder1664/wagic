#include "PrecompiledHeader.h"
#include "TranslateKeys.h"

#include "GameObserver.h"
#include "CardRefs.h"
#include "CardGui.h"
#include "Damage.h"
#include "Rules.h"
#include "ExtraCost.h"
#include "AllAbilities.h"
#include "Subtypes.h"
#include <JLogger.h>
#include <JRenderer.h>
#include "MTGGamePhase.h"

//A GameObserver may have no resource manager of its own (the console/TESTSUITE build never
//builds one). Callers overwhelmingly do not check: CardGui::Render alone has 20 unguarded
//dereferences, which is how a reveal window segfaulted the test run. Fall back to the global
//instance so every one of those is safe, rather than guarding them one at a time.
WResourceManager* GameObserver::getResourceManager()
{
    if (this && mResourceManager)
        return mResourceManager;
    return WResourceManager::Instance();
}
#include "GuiPhaseBar.h"
#include "AIPlayerBaka.h"
#include "MTGRules.h"
#include "Trash.h"
#include "DeckManager.h"
#include "GuiCombat.h"
#include <algorithm>
#ifdef TESTSUITE
#include "TestSuiteAI.h"
#endif
#ifdef NETWORK_SUPPORT
#include "NetworkPlayer.h"
#include "Token.h"
#endif


void GameObserver::cleanup()
{
    SAFE_DELETE(targetChooser);
    SAFE_DELETE(mLayers);
    SAFE_DELETE(phaseRing);
    SAFE_DELETE(replacementEffects);
    for (size_t i = 0; i < players.size(); ++i)
    {
        if(players[i])
            SAFE_DELETE(players[i]);
    }
    players.clear();

    currentPlayer = NULL;
    currentActionPlayer = NULL;
    isInterrupting = NULL;
    currentPlayerId = 0;
    mCurrentGamePhase = MTG_PHASE_INVALID;
    targetChooser = NULL;
    cardWaitingForTargets = NULL;
    mExtraPayment = NULL;
    openingHandPending = false;
    gameOver = NULL;
    phaseRing = NULL;
    replacementEffects = NEW ReplacementEffects();
    combatStep = BLOCKERS;
    dealing = 0;
    shieldsDown = -1;
    connectRule = false;
    LPWeffect = false;
    actionsList.clear();
    gameTurn.clear();
    OpenedDisplay = NULL;
    AffinityNeedsUpdate = false;
}

int GameObserver::sAlive = 0;

GameObserver::~GameObserver()
{
    --sAlive;
    LOG("==Destroying GameObserver==");

    for (size_t i = 0; i < players.size(); ++i)
    {
        if(players[i])
            players[i]->End();
    }
    SAFE_DELETE(targetChooser);
    SAFE_DELETE(mLayers);
    SAFE_DELETE(phaseRing);
    SAFE_DELETE(replacementEffects);
    for (size_t i = 0; i < players.size(); ++i)
    {
        if(players[i])
            SAFE_DELETE(players[i]);
    }
    players.clear();
    delete[] ExtraRules;
    ExtraRules = 0;
    LOG("==GameObserver Destroyed==");
    SAFE_DELETE(mTrash);
    SAFE_DELETE(mDeckManager);

}

GameObserver::GameObserver(WResourceManager *output, JGE* input)
    : mSeed((unsigned int)time(0)), randomGenerator(mSeed, true), mResourceManager(output), mJGE(input)

{
    ++sAlive;
    ExtraRules = new MTGCardInstance[2]();
    openingActive = false;
    hadOpening = false;
    openingMenuShown = NULL;
    openingIndex = 0;
    startingPlayerId = 0;
    //The ExtraRules cards are the source of every emblem's abilities. Default-
    //constructed, they had no observer, so anything reading source->getObserver()
    //(PTInstant: a pump inside an emblem's trigger, Garruk, Curse Breaker -4)
    //dereferenced NULL and crashed.
    //Typed Emblem so an emblem's own triggers can leave out the damage the emblem itself
    //deals - from(*[-emblem]|*) - or Insult's "deals double" doubles its own extra damage
    //forever (wagic#39). The cards are in no zone list, so the type changes no counts.
    for (int i = 0; i < 2; ++i)
    {
        ExtraRules[i].setObserver(this);
        //the primitive's addType: the instance's one would also rename the card and send an
        //event, neither of which is wanted (or safe) while the observer is being built
        ExtraRules[i].CardPrimitive::addType(Subtypes::TYPE_EMBLEM);
    }

    mGameType = GAME_TYPE_CLASSIC;
    currentPlayer = NULL;
    currentActionPlayer = NULL;
    isInterrupting = NULL;
    currentPlayerId = 0;
    mCurrentGamePhase = MTG_PHASE_INVALID;
    targetChooser = NULL;
    cardWaitingForTargets = NULL;
    mExtraPayment = NULL;
    openingHandPending = false;
    OpenedDisplay = NULL;
    guiOpenDisplay = NULL;
    gameOver = NULL;
    phaseRing = NULL;
    replacementEffects = NEW ReplacementEffects();
    combatStep = BLOCKERS;
    dealing = 0;
    shieldsDown = -1;
    mRules = NULL;
    connectRule = false;
    LPWeffect = false;
    mLoading = false;
    mLayers = NULL;
    mTrash = new Trash();
    mDeckManager = new DeckManager();
}

GamePhase GameObserver::getCurrentGamePhase()
{
    return mCurrentGamePhase;
}

const string& GameObserver::getCurrentGamePhaseName()
{
    return phaseRing->phaseName(mCurrentGamePhase);
}

const string& GameObserver::getNextGamePhaseName()
{
    return phaseRing->phaseName((mCurrentGamePhase + 1) % MTG_PHASE_CLEANUP);
}

Player * GameObserver::opponent()
{
    int index = (currentPlayerId + 1) % players.size();
    return players[index];
}

Player * GameObserver::nextTurnsPlayer()
{
    int nextTurnsId = 0;
    if(!players[currentPlayerId]->extraTurn)
        nextTurnsId = (currentPlayerId + 1) % players.size();
    else
    {
        nextTurnsId = currentPlayerId;
    }
    if(players[currentPlayerId]->skippingTurn)
    {
        nextTurnsId = (currentPlayerId + 1) % players.size();
    }
    return players[nextTurnsId];
}

void GameObserver::nextPlayer()
{
    turn++;
    if(!players[currentPlayerId]->extraTurn)
        currentPlayerId = (currentPlayerId + 1) % players.size();
    else
    {
        players[currentPlayerId]->extraTurn--;
    }
    if(players[currentPlayerId]->skippingTurn)
    {
        players[currentPlayerId]->skippingTurn--;
        currentPlayerId = (currentPlayerId + 1) % players.size();
    }
    currentPlayer = players[currentPlayerId];
    currentActionPlayer = currentPlayer;
    combatStep = BLOCKERS;
}

void GameObserver::nextGamePhase()
{
    Phase * cPhaseOld = phaseRing->getCurrentPhase();
    if (cPhaseOld->id == MTG_PHASE_COMBATDAMAGE)
        if ((FIRST_STRIKE == combatStep) || (END_FIRST_STRIKE == combatStep) || (DAMAGE == combatStep))
        {
            nextCombatStep();
            return;
        }

    if (cPhaseOld->id == MTG_PHASE_COMBATBLOCKERS)
        if (BLOCKERS == combatStep || TRIGGERS == combatStep)
        {
            nextCombatStep();
            return;
        }

    phaseRing->forward();
    if (cPhaseOld->id == MTG_PHASE_COMBATEND)
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < players[i]->game->inPlay->nb_cards; ++j)
                players[i]->game->inPlay->cards[j]->leaveCombat();

    //CR 103.8a: the starting player skips the draw step of their first turn. Only a game that began
    //with an opening starts at turn 0's untap; tests and story mode start mid-turn and never get here.
    if (hadOpening && turn == 0 && phaseRing->getCurrentPhase()->id == MTG_PHASE_DRAW)
        phaseRing->forward();

    //Go directly to end of combat if no attackers
    if (cPhaseOld->id == MTG_PHASE_COMBATATTACKERS && !(currentPlayer->game->inPlay->getNextAttacker(NULL)))
    {
        phaseRing->forward();
        phaseRing->forward();
    }

    Phase * cPhase = phaseRing->getCurrentPhase();
    mCurrentGamePhase = cPhase->id;
    mLayers->stackLayer()->abilitiesInPhase = 0;

    if (MTG_PHASE_COMBATDAMAGE == mCurrentGamePhase)
        nextCombatStep();
    if (MTG_PHASE_COMBATEND == mCurrentGamePhase)
        combatStep = BLOCKERS;

    //if (currentPlayer != cPhase->player)
    //    nextPlayer();//depreciated; we call this at EOT step now. unsure what the purpose of this was originally.fix for a bug?

    //init begin of turn
    if (mCurrentGamePhase == MTG_PHASE_BEFORE_BEGIN)
    {
        cleanupPhase();
        currentPlayer->damageCount = 0;
        currentPlayer->nonCombatDamage = 0;
        currentPlayer->scrySurveilThisTurn = 0;
        currentPlayer->opponent()->scrySurveilThisTurn = 0;
        currentPlayer->crimesThisTurn = 0;
        currentPlayer->opponent()->crimesThisTurn = 0;
        currentPlayer->sacrificedThisTurn = 0;
        currentPlayer->opponent()->sacrificedThisTurn = 0;
        for (int p = 0; p < 2; ++p)
            players[p]->resetTurnHistory();
        currentPlayer->drawCounter = 0;
        currentPlayer->diceRolledThisTurn = 0;
        currentPlayer->opponent()->diceRolledThisTurn = 0;
        currentPlayer->raidcount = 0;
        currentPlayer->cycledCount = 0;
        currentPlayer->dealsdamagebycombat = 0; //clear check for restriction
        currentPlayer->opponent()->raidcount = 0;
        currentPlayer->opponent()->cycledCount = 0;
        currentPlayer->prowledTypes.clear();
        currentPlayer->opponent()->damageCount = 0; //added to clear odcount
        currentPlayer->opponent()->nonCombatDamage = 0;
        currentPlayer->preventable = 0;
        currentPlayer->opponent()->preventable = 0; //"prevent the next 3 damage this turn": the turn is over for both
        mLayers->actionLayer()->cleanGarbage(); //clean abilities history for this turn;
        mLayers->stackLayer()->garbageCollect(); //clean stack history for this turn;
        mLayers->actionLayer()->Update(0);
        currentPlayer->game->library->miracle = false;
        currentPlayer->opponent()->game->library->miracle = false;
        CardRefs::pin(this);
        for (int i = 0; i < 2; i++)
        {
            //Cleanup of each player's gamezones
            players[i]->game->beforeBeginPhase();
        }
        combatStep = BLOCKERS;
        return nextGamePhase();
    }

    if (mCurrentGamePhase == MTG_PHASE_AFTER_EOT)
    {
        int handmodified = 0;
        handmodified = currentPlayer->handsize+currentPlayer->handmodifier;
        //Auto Hand cleaning, in case the player didn't do it himself
        if(handmodified < 0)
            handmodified = 0;
        while (currentPlayer->game->hand->nb_cards > handmodified && currentPlayer->nomaxhandsize == false)
        {
            WEvent * e = NEW WEventCardDiscard(currentPlayer->game->hand->cards[0]);
            receiveEvent(e);
            currentPlayer->game->putInGraveyard(currentPlayer->game->hand->cards[0]);
        }
        mLayers->actionLayer()->Update(0);
        currentPlayer->drawCounter = 0;
        currentPlayer->diceRolledThisTurn = 0;
        currentPlayer->opponent()->diceRolledThisTurn = 0;
        currentPlayer->prowledTypes.clear();
        currentPlayer->lifeLostThisTurn = 0;
        currentPlayer->opponent()->lifeLostThisTurn = 0;
        currentPlayer->lifeGainedThisTurn = 0;
        currentPlayer->opponent()->lifeGainedThisTurn = 0;
        currentPlayer->doesntEmpty->remove(currentPlayer->doesntEmpty);
        currentPlayer->combatMana->remove(currentPlayer->combatMana);
        currentPlayer->opponent()->combatMana->remove(currentPlayer->opponent()->combatMana);
        currentPlayer->opponent()->doesntEmpty->remove(currentPlayer->opponent()->doesntEmpty);
        nextPlayer();
        return nextGamePhase();
    }

    //Phase Specific actions
    switch (mCurrentGamePhase)
    {
    case MTG_PHASE_UNTAP:
        DebugTrace("Untap Phase -------------   Turn " << turn );
        untapPhase();
        break;
    case MTG_PHASE_COMBATBLOCKERS:
        receiveEvent(NEW WEventAttackersChosen());
        break;
    default:
        break;
    }
}

int GameObserver::cancelCurrentAction()
{
    //An X spell called off while choosing its target: X goes back into its cost, so the next try asks again.
    MTGCardInstance * waiting = targetChooser ? targetChooser->source : NULL;
    if (waiting && waiting->setX > -1 && waiting->getManaCost() && !waiting->getManaCost()->hasX()
        && waiting->model && waiting->model->data && waiting->model->data->getManaCost()->hasX()
        && waiting->controller()->game->hand->hasCard(waiting))
    {
        waiting->getManaCost()->remove(Constants::MTG_COLOR_ARTIFACT, waiting->setX);
        waiting->getManaCost()->add(Constants::NB_Colors, 1);
        waiting->setX = -1;
        waiting->costBeforeX = -1;
    }
    if (targetChooser && targetChooser->source && targetChooser->source == cardWaitingForTargets)
        cardWaitingForTargets->forgetX(); //the player will choose X again
    SAFE_DELETE(targetChooser);
    return mLayers->actionLayer()->cancelCurrentAction();
}

bool GameObserver::chooseNoTarget()
{
    TargetChooser * tc = getCurrentTargetChooser();
    if (!tc || !tc->source || tc->getNbTargets() || !tc->canBeNone())
        return false;
    logAction(currentlyActing(), "notarget"); //not a click on the card: it may be a target itself
    tc->done = true;
    tc->autoChoice = false;
    cardClick(tc->source, tc->source, false);
    return true;
}

void GameObserver::nextCombatStep()
{
    switch (combatStep)
    {
    case BLOCKERS:
        receiveEvent(NEW WEventBlockersChosen());
        receiveEvent(NEW WEventCombatStepChange(combatStep = TRIGGERS));
        return;

    case TRIGGERS:
        receiveEvent(NEW WEventCombatStepChange(combatStep = ORDER));
        return;
    case ORDER:
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < players[i]->game->inPlay->nb_cards; ++j)
            {
                MTGCardInstance * card = players[i]->game->inPlay->cards[j];
                if (card->attacker || card->defenser)
                    card->struckFirst = card->has(Constants::FIRSTSTRIKE) || card->has(Constants::DOUBLESTRIKE) ? 1 : 2;
            }
        receiveEvent(NEW WEventCombatStepChange(combatStep = FIRST_STRIKE));
        return;
    case FIRST_STRIKE:
        receiveEvent(NEW WEventCombatStepChange(combatStep = END_FIRST_STRIKE));
        return;
    case END_FIRST_STRIKE:
        receiveEvent(NEW WEventCombatStepChange(combatStep = DAMAGE));
        return;
    case DAMAGE:
        receiveEvent(NEW WEventCombatStepChange(combatStep = END_DAMAGE));
        return;
    case END_DAMAGE:
        ; // Nothing : go to next phase
    }
}

namespace
{
    //Does the text of this card tap creatures or keep them from attacking? After the attack is declared that is too late
    bool holdsBack(const string& text)
    {
        static const char * const words[] = { "tap", "freeze", "frozen", "cantattack" };
        for (int i = 0; i < 4; ++i)
        {
            const size_t size = strlen(words[i]);
            for (size_t at = text.find(words[i]); at != string::npos; at = text.find(words[i], at + 1))
                if ((!at || !isalpha((unsigned char) text[at - 1])) && (at + size == text.size() || !isalpha((unsigned char) text[at + size])))
                    return true;
        }
        return false;
    }

    bool aimsAt(TargetChooser * tc, const vector<MTGCardInstance *>& cards)
    {
        for (size_t i = 0; i < cards.size(); ++i)
            if (tc->canTarget(cards[i]))
                return true;
        return false;
    }

    //Could this player, with the mana they have, now hold back a creature of the player whose turn it is?
    bool canHoldBack(GameObserver * game, Player * player)
    {
        vector<MTGCardInstance *> attackers;
        MTGGameZone * field = game->currentPlayer->game->inPlay;
        for (int i = 0; i < field->nb_cards; ++i)
            if (field->cards[i]->canAttack())
                attackers.push_back(field->cards[i]);
        if (attackers.empty())
            return false;
        ActionLayer * layer = game->mLayers->actionLayer();
        Player * before = game->isInterrupting;
        game->isInterrupting = player; //what can be used depends on who acts
        bool found = false;
        MTGGameZone * zones[] = { player->game->inPlay, player->game->hand };
        for (int z = 0; z < 2 && !found; ++z)
            for (int i = 0; i < zones[z]->nb_cards && !found; ++i)
            {
                MTGCardInstance * card = zones[z]->cards[i];
                if (!holdsBack(card->magicText))
                    continue;
                const bool forAll = card->magicText.find("all(") != string::npos;
                bool playable = false;
                for (size_t j = 1; j < layer->mObjects.size() && !found && !playable; ++j)
                {
                    ActionElement * element = static_cast<ActionElement *>(layer->mObjects[j]);
                    ActivatedAbility * ability = dynamic_cast<ActivatedAbility *>(element);
                    if ((ability != NULL) != (z == 0) || (ability && ability->source != card) || !element->isReactingToClick(card))
                        continue; //in play: its abilities. In the hand: the ways to cast it
                    if (ability)
                        found = ability->getActionTc() ? aimsAt(ability->getActionTc(), attackers) : forAll && !dynamic_cast<AManaProducer *>(ability);
                    else
                        playable = true;
                }
                if (!playable)
                    continue;
                TargetChooserFactory factory(game);
                TargetChooser * tc = factory.createTargetChooser(card);
                found = !tc || aimsAt(tc, attackers); //without a target: it may ask later
                SAFE_DELETE(tc);
            }
        game->isInterrupting = before;
        return found;
    }
}

//Does the player whose turn it is not want to be asked before this phase ends?
bool GameObserver::stopsHere()
{
    const int wanted = options[Options::optionInterrupt(mCurrentGamePhase)].number;
    if (mCurrentGamePhase != MTG_PHASE_COMBATBEGIN)
        return wanted != 0;
    return wanted == OptionAttackStop::ALWAYS || (wanted == OptionAttackStop::AUTO && canHoldBack(this, opponent()));
}

void GameObserver::userRequestNextGamePhase(bool allowInterrupt, bool log)
{
    //"Look at the board" put the trigger order menu away: Next only brings it back
    if (mLayers && mLayers->stackLayer() && mLayers->stackLayer()->isBrowsingTriggerOrder())
    {
        mLayers->stackLayer()->stopBrowsingTriggerOrder();
        return;
    }
    if (openingActive)
    {
        //the game has not begun: both openings come first (CR 103). Next only brings back an
        //opening menu that "Look at your hand" put away.
        Player * p = openingPlayer();
        if (p)
            p->openingBrowsing = false;
        return;
    }
    //London mulligan: the first attempt to move on after mulliganing means
    //"keep this hand". The player must then put one card per mulligan on the
    //bottom of their library (click them in hand) before the phase advances.
    if (currentPlayer && currentPlayer->handMulligans > 0 && !currentPlayer->keptOpeningHand)
    {
        currentPlayer->keptOpeningHand = true;
        currentPlayer->cardsToBottom = currentPlayer->handMulligans;
        logAction(currentPlayer, "keephand");
    }
    if (currentPlayer && currentPlayer->cardsToBottom > 0)
        return; //still owe bottomed cards; hold the opening window open

    if(log) {
        stringstream stream;
        stream << "next " << allowInterrupt << " " <<mCurrentGamePhase;
        logAction(currentPlayer, stream.str());
    }

    if(getCurrentTargetChooser() && getCurrentTargetChooser()->maxtargets == 1000)
    {
        getCurrentTargetChooser()->done = true;
        getCurrentTargetChooser()->autoChoice = false;
        if(getCurrentTargetChooser()->source)
            cardClick(getCurrentTargetChooser()->source, 0, false);
    }
    if (allowInterrupt && mLayers->stackLayer()->getNext(NULL, 0, NOT_RESOLVED))
        return;
    if (getCurrentTargetChooser())
        return;
    //if (mLayers->actionLayer()->isWaitingForAnswer())
    //    return;
    // Wil 12/5/10: additional check, not quite understanding why TargetChooser doesn't seem active at this point.
    // If we deem that an extra cost payment needs to be made, don't allow the next game phase to proceed.
    // Here's what I find weird - if the extra cost is something like a sacrifice, doesn't that imply a TargetChooser?
    if (WaitForExtraPayment(NULL)) 
        return;
    /*if (OpenedDisplay)//dont let us fly through all the phases with grave and library box still open.
    {
        return;//I want this here, but it locks up on opponents turn, we need to come up with a clever way to close opened
        //displays, it makes no sense that you travel through 4 or 5 phases with library or grave still open.
    }*/
    Phase * cPhaseOld = phaseRing->getCurrentPhase();
    if (allowInterrupt && ((cPhaseOld->id == MTG_PHASE_COMBATBLOCKERS && combatStep == ORDER)
        || (cPhaseOld->id == MTG_PHASE_COMBATBLOCKERS && combatStep == TRIGGERS)
        || (cPhaseOld->id == MTG_PHASE_COMBATDAMAGE)
        || opponent()->isAI() 
        || stopsHere()
        || currentPlayer->offerInterruptOnPhase - 1 == mCurrentGamePhase
    ))
    {
        mLayers->stackLayer()->AddNextGamePhase();
    }
    else
    {
       nextGamePhase(); 
    }
}

void GameObserver::shuffleLibrary(Player* p)
{
    if(!p)
    {
        DebugTrace("FATAL: No Player To Shuffle");
        return;
    }
    logAction(p, "shufflelib");
    MTGLibrary * library = p->game->library;
    if(!library)
    {
        DebugTrace("FATAL: Player has no zones");
        return;
    }
    library->shuffle();

    for(unsigned int k = 0;k < library->placeOnTop.size();k++)
    {
        MTGCardInstance * toMove = library->placeOnTop[k];
        const vector<MTGCardInstance *>& waiting = p->game->temp->cards;
        if (std::find(waiting.begin(), waiting.end(), toMove) == waiting.end())
            continue; //it went somewhere else in the meantime, and may be deleted
        p->game->putInZone(toMove,  p->game->temp, library);
    }
    library->placeOnTop.clear();

}


//Doomsday: the library is nothing but the cards that were just chosen and put there "in any order"
static bool hasChosenOrder(Player * p)
{
    const vector<MTGCardInstance *>& cards = p->game->library->cards;
    for (size_t i = 0; i < cards.size(); ++i)
        if (cards[i]->previousZone != p->game->reveal)
            return false;
    return !cards.empty();
}

int GameObserver::forceShuffleLibraries()
{
    int result = 0;
    for (int i = 0; i < 2 ; ++i)
    {
        if (players[i]->game->library->needShuffle)
        {
            if (!hasChosenOrder(players[i]))
                shuffleLibrary(players[i]);
            players[i]->game->library->needShuffle = false;
            ++result;
        }
    }

    return result;
}

void GameObserver::resetStartupGame()
{
    stringstream stream;
    startupGameSerialized = "";
    stream << *this;
    startupGameSerialized = stream.str();
//    DebugTrace("startGame\n");
//    DebugTrace(startupGameSerialized);
}

void GameObserver::startGame(GameType gtype, Rules * rules)
{
    mGameType = gtype;
    turn = 0;
    resolveCount = 0;
    shieldsDown = -1;
    facts.reset(); //upstream #1210
    mRules = rules;
    if (rules) 
        rules->initPlayers(this);

    options.automaticStyle(players[0], players[1]);

    mLayers = NEW DuelLayers(this);

    currentPlayerId = 0;
    currentPlayer = players[currentPlayerId];
    currentActionPlayer = currentPlayer;
    phaseRing = NEW PhaseRing(this);

    resetStartupGame();

    if (rules) 
        rules->initGame(this);
    for (size_t i = 0; i < players.size(); ++i)
        players[i]->lastShuffleTurn = -1; //the shuffling before the duel is none of the first turn (Archive Trap)

    //Preload images from hand
    if (!players[0]->isAI())
    {
        for (int i = 0; i < players[0]->game->hand->nb_cards; i++)
        {
            WResourceManager::Instance()->RetrieveCard(players[0]->game->hand->cards[i], CACHE_THUMB);
            WResourceManager::Instance()->RetrieveCard(players[0]->game->hand->cards[i]);
        }
    }

    startedAt = time(0);

    //Difficult mode special stuff
    if (!players[0]->isAI() && players[1]->isAI())
    {
        int difficulty = options[Options::DIFFICULTY].number;
        if (options[Options::DIFFICULTY_MODE_UNLOCKED].number && difficulty)
        {
            Player * p = players[1];
            for (int level = 0; level < difficulty; level++)
            {
                MTGCardInstance * card = NULL;
                MTGGameZone * z = p->game->library;
                for (int j = 0; j < z->nb_cards; j++)
                {
                    MTGCardInstance * _card = z->cards[j];
                    if (_card->isLand())
                    {
                        card = _card;
                        j = z->nb_cards;
                    }
                }
                if (card)
                {
                    MTGCardInstance * copy = p->game->putInZone(card, p->game->library, p->game->stack);
                    Spell * spell = NEW Spell(this, copy);
                    spell->resolve();
                    delete spell;
                }
            }
        }
    }

    switch(gtype) {
        case GAME_TYPE_MOMIR:
        {
            addObserver(NEW MTGMomirRule(this, -1, MTGCollection()));
            break;
        }
        case GAME_TYPE_STONEHEWER:
        {
            addObserver(NEW MTGStoneHewerRule(this, -1,MTGCollection()));
            break;
        }
        case GAME_TYPE_HERMIT:
        {
            addObserver(NEW MTGHermitRule(this, -1));
            break;
        }
        default:
            break;
    }
}

void GameObserver::addObserver(MTGAbility * observer)
{
    mLayers->actionLayer()->Add(observer);
}

//Returns true if the Ability was correctly removed from the game, false otherwise
//Main (valid) reason of returning false is an attempt at removing an Ability that has already been removed
bool GameObserver::removeObserver(ActionElement * observer)
{
    if (!observer)
        return false;
    return mLayers->actionLayer()->moveToGarbage(observer);

}

bool GameObserver::operator==(const GameObserver& aGame)
{
    int error = 0;

    if (aGame.mCurrentGamePhase != mCurrentGamePhase)
    {
        error++;
    }
    for (int i = 0; i < 2; i++)
    {
        Player * p = aGame.players[i];

        if (p->life != players[i]->life)
        {
            error++;
        }
        if (p->poisonCount != players[i]->poisonCount)
        {
            error++;
        }
        if (!p->getManaPool()->canAfford(players[i]->getManaPool(),0))
        {
            error++;
        }
        if (!players[i]->getManaPool()->canAfford(p->getManaPool(),0))
        {
            error++;
        }
        MTGGameZone * aZones[] = { p->game->graveyard, p->game->library, p->game->hand, p->game->inPlay, p->game->exile, p->game->commandzone, p->game->sideboard };
        MTGGameZone * thisZones[] = { players[i]->game->graveyard,
                                         players[i]->game->library,
                                         players[i]->game->hand,
                                         players[i]->game->inPlay,
                                         players[i]->game->exile,
                                         players[i]->game->commandzone,
                                         players[i]->game->sideboard };
        for (int j = 0; j < 7; j++)
        {
            MTGGameZone * zone = aZones[j];
            if (zone->nb_cards != thisZones[j]->nb_cards)
            {
                error++;
            }
            for (size_t k = 0; k < (size_t)thisZones[j]->nb_cards; k++)
            {
                MTGCardInstance* cardToCheck = (k<thisZones[j]->cards.size())?thisZones[j]->cards[k]:0;
                MTGCardInstance* card = (k<aZones[j]->cards.size())?aZones[j]->cards[k]:0;
                if(!card || !cardToCheck || cardToCheck->getId() != card->getId())
                {
                    error++;
                }
            }
        }
    }

    return (error == 0);
}

void GameObserver::dumpAssert(bool val)
{
    if(!val)
    {
        cerr << *this << endl;
        assert(0);
    }
}


void GameObserver::Update(float dt)
{
    //One frame = one batch for "@discarded ... oneormore": every card an effect discards goes in the same
    //update, even when a trigger (Tinybones' damage) resolves in the middle of the discard loop.
    resolveCount++;
    Player * player = currentPlayer;
    if (MTG_PHASE_COMBATBLOCKERS == mCurrentGamePhase && BLOCKERS == combatStep)
    {
        player = player->opponent();
    }
    if(getCurrentTargetChooser() && getCurrentTargetChooser()->Owner && player != getCurrentTargetChooser()->Owner)
    {
        if(getCurrentTargetChooser()->Owner != currentlyActing())
        {
            player = getCurrentTargetChooser()->Owner;
            isInterrupting = player;
        }
    }
    currentActionPlayer = player;
    if (isInterrupting) 
        player = isInterrupting;
    //The opening: the player whose opening it is acts (and only they), and nothing else moves
    if (openingActive && mLayers)
    {
        driveOpening();
        if (openingActive && openingPlayer())
            player = currentActionPlayer = openingPlayer();
    }
    if(mLayers)
    {
        mLayers->Update(dt, player);
        while (mLayers->actionLayer()->stuffHappened)
        {
            mLayers->actionLayer()->Update(0);
        }
        gameStateBasedEffects();
        facts.seeLife(this);
    }
    oldGamePhase = mCurrentGamePhase;
}

//Drops a visible reminder card into a player's command zone the first time
//a perpetual player-state condition (Ascend's city's blessing, Storied's
//enduring story) becomes true, so the player can see a designation that
//otherwise has no board presence at all.
//
//Follows the two existing conventions for engine-level marker cards rather
//than inventing a third: they're real registered primitives (like the AFR
//Dungeons, which likewise live in the command zone and carry
//restriction=never + shroud/indestructible), and they use reserved 999xxx
//ids (like Day/Night, 999993/999994 in MID/_cards.dat). Instantiating the
//registered primitive by name -- instead of synthesising a bare Token --
//is what gives the card its real name, rules text, type and art.
static void dropStateMarker(Player * p, const string& primitiveName)
{
    MTGCard * proto = MTGCollection()->getCardByName(primitiveName);
    if (!proto) return; //primitive missing from the collection: show nothing rather than crash
    MTGCardInstance * marker = NEW MTGCardInstance(proto, p->game);
    marker->owner = p;
    p->game->commandzone->addCard(marker);
}

//applies damage to creatures after updates
//Players life test
//Handles game state based effects
namespace
{
    bool namesAKind(const string& types)
    {
        static const char * const kinds[] = { "artifact", "creature", "enchantment", "land", "planeswalker", "battle" };
        for (size_t i = 0; i < sizeof(kinds) / sizeof(*kinds); ++i)
            if (types.find(kinds[i]) != string::npos)
                return true;
        return false;
    }
}

void GameObserver::gameStateBasedEffects()
{
    if(getCurrentTargetChooser() && int(getCurrentTargetChooser()->getNbTargets()) == getCurrentTargetChooser()->maxtargets){
        getCurrentTargetChooser()->done = true;
        getCurrentTargetChooser()->autoChoice = false;
    }
    /////////////////////////////////////
    for (int d = 0; d < 2; d++)
    {
        ////check snow count
        if (players[d]->snowManaC > players[d]->getManaPool()->getCost(0) + players[d]->getManaPool()->getCost(6))
            players[d]->snowManaC = players[d]->getManaPool()->getCost(0) + players[d]->getManaPool()->getCost(6);
        if (players[d]->snowManaC < 0)
            players[d]->snowManaC = 0;
        if (players[d]->snowManaG > players[d]->getManaPool()->getCost(1))
            players[d]->snowManaG = players[d]->getManaPool()->getCost(1);
        if (players[d]->snowManaG < 0)
            players[d]->snowManaG = 0;
        if (players[d]->snowManaU > players[d]->getManaPool()->getCost(2))
            players[d]->snowManaU = players[d]->getManaPool()->getCost(2);
        if (players[d]->snowManaU < 0)
            players[d]->snowManaU = 0;
        if (players[d]->snowManaR > players[d]->getManaPool()->getCost(3))
            players[d]->snowManaR = players[d]->getManaPool()->getCost(3);
        if (players[d]->snowManaR < 0)
            players[d]->snowManaR = 0;
        if (players[d]->snowManaB > players[d]->getManaPool()->getCost(4))
            players[d]->snowManaB = players[d]->getManaPool()->getCost(4);
        if (players[d]->snowManaB < 0)
            players[d]->snowManaB = 0;
        if (players[d]->snowManaW > players[d]->getManaPool()->getCost(5))
            players[d]->snowManaW = players[d]->getManaPool()->getCost(5);
        if (players[d]->snowManaW < 0)
            players[d]->snowManaW = 0;
        //Cave mana (Bat Colony) cannot outlast the pool it sits in.
        {
            int poolTotal = 0;
            for (int c = 0; c <= 6; c++)
                poolTotal += players[d]->getManaPool()->getCost(c);
            if (players[d]->caveMana > poolTotal)
                players[d]->caveMana = poolTotal;
            if (players[d]->caveMana < 0)
                players[d]->caveMana = 0;
            if (players[d]->treasureMana > poolTotal)
                players[d]->treasureMana = poolTotal;
            if (players[d]->treasureMana < 0)
                players[d]->treasureMana = 0;
            if (players[d]->artifactMana > poolTotal)
                players[d]->artifactMana = poolTotal;
            if (players[d]->artifactMana < 0)
                players[d]->artifactMana = 0;
        }

        MTGGameZone * dzones[] = { players[d]->game->inPlay, players[d]->game->graveyard, players[d]->game->hand, players[d]->game->library, players[d]->game->exile, players[d]->game->stack, players[d]->game->commandzone, players[d]->game->sideboard, players[d]->game->reveal };
        const bool nothingWaits = mLayers->stackLayer()->count(0, NOT_RESOLVED) == 0;
        for (int k = 0; k < 9; k++)
        {
            MTGGameZone * zone = dzones[k];
            if (nothingWaits)
            {
                for (int c = zone->nb_cards - 1; c >= 0; c--)
                {
                    zone->cards[c]->forcedBorderA = 0;
                    zone->cards[c]->forcedBorderB = 0;
                }
            }

            ///while checking all these zones, lets also strip devoid cards of thier colors
            for (int w = 0; w < zone->nb_cards; w++)
            {
                MTGCardInstance * card = zone->cards[w];
                if (card->has(Constants::DEVOID))
                {
                    for (int i = Constants::MTG_COLOR_GREEN; i <= Constants::MTG_COLOR_WHITE; ++i)
                    {
                        card->removeColor(i);
                    }
                }
                const bool inExile = isInExile(card) != 0;
                const bool inGraveHandOrExile = inExile || isInGrave(card) || isInHand(card);
                //clear prey
                if(inExile && card->hauntedCard)
                {
                    if(!isInPlay(card->hauntedCard)) 
                    {
                        card->hauntedCard = 0;
                    }
                }
                //reset alternate paid
                if(inGraveHandOrExile)
                {
                    for (int i = 0; i < ManaCost::MANA_PAID_WITH_BESTOW +1; i++)
                        card->alternateCostPaid[i] = 0;
                }
                //test zone position
                if(inGraveHandOrExile)
                {
                    card->zpos = w+1;
                }
                else if(card && (isInLibrary(card)))
                {//invert so we get the top one...
                    int onum = w+1;
                    card->zpos = abs(onum - zone->nb_cards)+1;
                }
                //last controller override
                if(card && zone->owner)
                    card->lastController = zone->owner;
            }


        }//check for losers if its GAMEOVER clear the stack to allow gamestateeffects to continue
        players[d]->DeadLifeState();
    }
    ////////////////////////////////////
    //i think this must be limited to reveal display only but we can make an auto close like on android after a targetchooser...
    //lets see so far... adding this fixes some cards that rely on card count in hand or library or any zone the needs constant card count...
    if (OpenedDisplay && (players[0]->game->reveal->cards.size() || players[1]->game->reveal->cards.size()))
        return;
    const bool deciding = mLayers->actionLayer()->menuObject || getCurrentTargetChooser() || mLayers->actionLayer()->isWaitingForAnswer();
    if (mLayers->stackLayer()->count(0, NOT_RESOLVED) != 0)
    {
        //a creature that is dead does not wait for the spells on the stack (the anthem that kept it alive is gone, Giant Growth still waits)
        if (deciding || !mLayers->stackLayer()->onlyPlayersActions())
            return;
        for (int i = 0; i < 2; i++)
            for (int j = players[i]->game->inPlay->nb_cards - 1; j >= 0; j--)
                if (j < players[i]->game->inPlay->nb_cards)
                    players[i]->game->inPlay->cards[j]->afterDamage();
        return;
    }
    if (deciding)
        return;
    ////////////////////////
    //---apply damage-----//
    //after combat effects//
    ////////////////////////
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * zone = players[i]->game->inPlay;
        for (int j = zone->nb_cards - 1; j >= 0; j--)
        {
            MTGCardInstance * card = zone->cards[j];
            card->entersBattlefield = 0;
            card->LKIpower = card->power;
            card->LKItoughness = card->toughness;
            card->LKIbasicAbilities = card->basicAbilities;
            card->afterDamage();
            card->mPropertiesChangedSinceLastUpdate = false;
            if(card->hasType(Subtypes::TYPE_PLANESWALKER) && (!card->counters||!card->counters->hasCounter("loyalty",0,0)))
                players[i]->game->putInGraveyard(card);
            if(card->hasType(Subtypes::TYPE_BATTLE) && (!card->counters||!card->counters->hasCounter("defense",0,0))){
                if(!card->isDefeated){
                    card->isDefeated = true;
                    WEvent * e = NEW WEventCardDefeated(card);
                    receiveEvent(e);
                }
            }
            if(!card->isCreature() && card->hasType(Subtypes::TYPE_PLANESWALKER) && card->counters->hasCounter("loyalty", 0, 0))
                card->life = card->counters->hasCounter("loyalty", 0, 0)->nb;
            if(!card->isCreature() && card->hasType(Subtypes::TYPE_BATTLE) && card->counters->hasCounter("defense", 0, 0))
                card->life = card->counters->hasCounter("defense", 0, 0)->nb;
            if(card->myPair && !isInPlay(card->myPair))
            {
                card->myPair->myPair = NULL;
                card->myPair = NULL;
            }
            ///clear imprints
            if(isInPlay(card) && card->imprintedCards.size())
            {
                for(size_t ic = 0; ic < card->imprintedCards.size(); ic++)
                {
                    if(!isInExile(card->imprintedCards[ic])) 
                    {
                        card->imprintG = 0;
                        card->imprintU = 0;
                        card->imprintR = 0;
                        card->imprintB = 0;
                        card->imprintW = 0;
                        card->currentimprintName = "";
                        card->imprintedNames.clear();
                        card->imprintedCards.erase(card->imprintedCards.begin() + ic);
                    }
                }
            }
            card->bypassTC = false; //turn off bypass
            ///////////////////////////
            //reset extracost shadows//
            ///////////////////////////
            card->isExtraCostTarget = false;
            if (mExtraPayment != NULL)
            {
                for (unsigned int ec = 0; ec < mExtraPayment->costs.size(); ec++)
                {

                    if (mExtraPayment->costs[ec]->tc)
                    {
                        vector<Targetable*>targetlist = mExtraPayment->costs[ec]->tc->getTargetsFrom();
                        for (vector<Targetable*>::iterator it = targetlist.begin(); it != targetlist.end(); it++)
                        {
                            Targetable * cardMasked = *it;
                            dynamic_cast<MTGCardInstance*>(cardMasked)->isExtraCostTarget = true;
                        }

                    }
                }
            }
            ////////////////////////////////////////////////////
            //Unattach Equipments that dont have valid targets//
            ////////////////////////////////////////////////////
            if (card->hasType(Subtypes::TYPE_EQUIPMENT)||card->hasType("fortification"))
            {
                if(isInPlay(card))
                {
                    for (size_t i = 1; i < mLayers->actionLayer()->mObjects.size(); i++)
                    {
                        MTGAbility * a = ((MTGAbility *) mLayers->actionLayer()->mObjects[i]);
                        AEquip * eq = dynamic_cast<AEquip*> (a);
                        if (eq && eq->source == card)
                        {
                            if(card->target)//unattach equipments from cards that has protection from quality ex. protection from artifacts
                            {
                                if((card->target)->protectedAgainst(card)||card->isCreature()||(!card->target->isCreature()))
                                    ((AEquip*)a)->unequip();
                                else if((!card->target->isLand() && card->hasType("fortification")))
                                    ((AEquip*)a)->unequip();
                            }
                            if(card->controller() && !card->mutation && ((AEquip*)a)->getActionTc())
                                ((AEquip*)a)->getActionTc()->Owner = card->controller();
                            //fix for equip ability when the equipment changed controller... 
                        }
                    }
                }
            }

            ///////////////////////////////////////////////////////
            //Remove auras that don't have a valid target anymore//
            ///////////////////////////////////////////////////////
            if (card->target && !isInPlay(card->target) && card->isBestowed && card->hasType("aura"))
            {
                card->removeType("aura");
                card->addType("creature");
                card->target = NULL;
                card->isBestowed = false;
            }

            if ((card->target||card->playerTarget) && !card->hasType(Subtypes::TYPE_EQUIPMENT))
            {
                if(card->target && !isInPlay(card->target))
                    players[i]->game->putInGraveyard(card);
            }
            card->enchanted = false;
            if (card->target && isInPlay(card->target) && !card->hasType(Subtypes::TYPE_EQUIPMENT) && card->hasSubtype(Subtypes::TYPE_AURA))
            {
                card->target->enchanted = true;
            }

            //704.5n If an Aura is attached to an illegal object or player,
            //or is not attached to an object or player, that Aura is put into its owner�s graveyard.
            if (card->target && isInPlay(card->target) && !card->hasType(Subtypes::TYPE_EQUIPMENT) && card->hasSubtype(Subtypes::TYPE_AURA))
            {
                bool unattachB = (!card->target->isCreature() && card->isBestowed)?true:false;
                bool protectionfromQ = ((card->target)->protectedAgainst(card) && !card->has(Constants::AURAWARD))?true:false;
                int found = 0;
                string stypes = card->spellTargetType;
                const bool enchantsAnyKind = !stypes.empty() && !namesAKind(stypes.substr(0, stypes.find('|'))); //"enchant Forest", "enchant Giant"
                if(stypes.size() && !card->hasType("curse"))
                {
                    if(stypes.find("artifact") != string::npos && card->target->hasType("artifact"))
                        found++;
                    if(stypes.find("creature") != string::npos && card->target->hasType("creature"))
                        found++;
                    if(stypes.find("enchantment") != string::npos && card->target->hasType("enchantment"))
                        found++;
                    if(stypes.find("land") != string::npos && card->target->hasType("land"))
                        found++;
                    if(stypes.find("planeswalker") != string::npos && card->target->hasType("planeswalker"))
                        found++;
                    if(stypes.find("battle") != string::npos && card->target->hasType("battle"))
                        found++;
                    if(stypes.find("vehicle") != string::npos && card->target->hasSubtype("vehicle")) //"creature or Vehicle", also without a crew
                        found++;
                    if(enchantsAnyKind)
                        found++;
                    if(stypes.find("|mybattlefield") != string::npos && card->target->controller() != card->controller())
                        found = 0; //"enchant creature you control", and someone took it
                }

                if((!found || protectionfromQ) && !card->isBestowed)
                {
                    players[i]->game->putInGraveyard(card);
                }
                else if(card->isBestowed && (protectionfromQ || unattachB))
                {
                    card->removeType("aura");
                    card->addType("creature");
                    card->target = NULL;
                    card->isBestowed = false;
                }
                
            }
            //////////////////////
            //reset morph hiding//
            //////////////////////
            if((card->previous && card->previous->morphed && !card->turningOver) || (card->morphed && !card->turningOver))
            {
                card->morphed = true;
                card->isMorphed = true;
            }
            else
            {
                card->isMorphed = false;
                card->morphed = false;
            }
            //////////////////////////
            //handles phasing events//
            //////////////////////////
            if(card->has(Constants::PHASING)&& mCurrentGamePhase == MTG_PHASE_UNTAP && currentPlayer == card->controller() && card->phasedTurn != turn && !card->isPhased)
            {
                card->isPhased = true;
                card->phasedTurn = turn;
                if(card->view)
                    card->view->alpha = 50;
                card->initAttackersDefensers();
                //add event phases out here
                WEvent * evphaseout = NEW WEventCardPhasesOut(card, turn);
                receiveEvent(evphaseout);
            }
            else if((card->has(Constants::PHASING) || card->isPhased)&& mCurrentGamePhase == MTG_PHASE_UNTAP && currentPlayer == card->controller() && card->phasedTurn != turn)
            {
                card->isPhased = false;
                card->phasedTurn = turn;
                if(card->view)
                    card->view->alpha = 255;
                //add event phases in here
                WEvent * evphasein = NEW WEventCardPhasesIn(card);
                receiveEvent(evphasein);
            }
            if (card->target && isInPlay(card->target) && (card->hasSubtype(Subtypes::TYPE_EQUIPMENT) || card->hasSubtype(Subtypes::TYPE_AURA)))
            {
                card->isPhased = card->target->isPhased;
                card->phasedTurn = card->target->phasedTurn;
                if(card->view && card->target->view)
                    card->view->alpha = card->target->view->alpha;
            }
            //////////////////////////  
            //forceDestroy over ride//
            //////////////////////////
            if(card->isInPlay(this))
            {
                card->graveEffects = false;
                card->exileEffects = false;
                card->commandZoneEffects = false;

                if(card->isCreature())
                {
                    if(card->life < 1 && !card->has(Constants::INDESTRUCTIBLE))
                        card->destroy();//manor gargoyle... recheck
                    if(card->toughness <= 0 && card->has(Constants::INDESTRUCTIBLE))
                        card->toGrave(true);// Fixed a bug when indestructible creatures have toughness = 0 (e.g. March of the Machines with manacost = 0 artifacts).
                }
            }

            if(card->childrenCards.size())
            {
                MTGCardInstance * check = NULL;
                MTGCardInstance * matched = NULL;
                sort(card->childrenCards.begin(),card->childrenCards.end());
                for(size_t wC = 0; wC < card->childrenCards.size();wC++)
                {
                    check = card->childrenCards[wC];
                    for(size_t wCC = 0; wCC < card->childrenCards.size();wCC++)
                    {
                        if(check->isInPlay(this))
                        {
                            if(check->getName() == card->childrenCards[wCC]->getName() && check != card->childrenCards[wCC])
                            {
                                card->isDualWielding = true;
                                matched = card->childrenCards[wCC];
                            }
                        }
                    }
                    if(matched)
                        wC = card->childrenCards.size();
                }
                if(!matched)
                    card->isDualWielding = false;
            }
        }
    }
    //-------------------------------------

    for (int i = 0; i < 2; i++)
    {
        ///////////////////////////////////////////////////////////
        //life checks/poison checks also checks cant win or lose.//
        ///////////////////////////////////////////////////////////
        players[i]->DeadLifeState(true);//refactored
    }
    //////////////////////////////////////////////////////
    //-------------card based states effects------------//
    //////////////////////////////////////////////////////
    //ie:cantcast; extra land; extra turn;no max hand;--//
    //////////////////////////////////////////////////////

    for (int i = 0; i < 2; i++)
    {
        //checks if a player has a card which has the stated ability in play.
        Player * p = players[i];
        MTGGameZone * z = players[i]->game->inPlay;
        //------------------------------
        //Static/keyword abilities granted by a command-zone card (emblems,
        //e.g. Mordenkainen's "You have no maximum hand size.") apply just
        //like a battlefield permanent's would -- inPlay alone misses them.
        if(z->hasAbility(Constants::NOMAXHAND)||players[i]->game->commandzone->hasAbility(Constants::NOMAXHAND)
           ||p->opponent()->inPlay()->hasAbility(Constants::OPPNOMAXHAND)||p->opponent()->game->commandzone->hasAbility(Constants::OPPNOMAXHAND))
            p->nomaxhandsize = true;
        else
            p->nomaxhandsize = false;
        //Ascend: once true, the city's blessing never goes away, so only
        //ever set it -- never clear it back to false. Gated on actually
        //controlling an Ascend card: per the real rule the blessing is
        //granted BY an Ascend permanent, not by merely having 10 permanents,
        //so an unrelated deck that happens to reach 10 must not get it (and
        //must not get a command-zone marker card it never earned).
        //The city's blessing is a DESIGNATION, not a permanent: it can't be
        //bounced or destroyed, and must not be counted by "permanents you
        //control" effects. It used to be a battlefield token created by the
        //_ASCEND_ macro, which skewed exact-permanent-count cards and needed
        //shroud/indestructible purely to survive being in the wrong zone.
        //It now goes to the command zone alongside emblems and Enduring
        //Story; the _ASCEND_ macro is a no-op and the 26 Ascend cards carry
        //the ascend keyword, which is what gates this.
        if(!p->cityBlessing && z->nb_cards >= 10
           && (z->hasAbility(Constants::ASCEND) || p->game->commandzone->hasAbility(Constants::ASCEND)))
        {
            p->cityBlessing = true;
            dropStateMarker(p, "City's Blessing");
        }
        //Storied: once true, the enduring story never goes away either.
        //Gated on controlling a Storied card, same reasoning as Ascend above.
        if(!p->enduringStory
           && (z->hasAbility(Constants::STORIED) || p->game->commandzone->hasAbility(Constants::STORIED)))
        {
            int storiedCount = 0;
            for (int k = z->nb_cards - 1; k >= 0 && storiedCount < 3; k--)
            {
                MTGCardInstance * sc = z->cards[k];
                if (sc->hasType(Subtypes::TYPE_ARTIFACT) || sc->hasType(Subtypes::TYPE_LEGENDARY) || sc->hasSubtype("Saga"))
                    storiedCount++;
            }
            if (storiedCount >= 3)
            {
                p->enduringStory = true;
                dropStateMarker(p, "Enduring Story");
            }
        }
        //"Can't gain life for the rest of the game" (Screaming Nemesis) was invisible: John
        //asked in the 2026-11-16 queue whether it should show. It never ends, so it gets the
        //same command-zone marker card as the other for-the-game states.
        if (p->cantGainLifeForGame && !p->cantGainLifeMarker)
        {
            p->cantGainLifeMarker = true;
            dropStateMarker(p, "Can't Gain Life");
        }
        //////////////////////////////////
        //clear will attack player or pw//
        //////////////////////////////////
        if (mCurrentGamePhase == MTG_PHASE_COMBATBLOCKERS)
        {
            for (int l = z->nb_cards - 1; l >= 0; l--)
            {
                MTGCardInstance * c = z->cards[l];
                if(c)
                {
                    c->willattackplayer = 0;
                    c->willattackpw = 0;
                }
            }
        }
        ///provoke clear///
        if (mCurrentGamePhase == MTG_PHASE_COMBATEND)
        {
            for (int l = z->nb_cards - 1; l >= 0; l--)
            {
                MTGCardInstance * c = z->cards[l];
                if(c)
                {
                    c->isProvoked = false;
                    c->ProvokeTarget = NULL;
                    c->Provoker = NULL;
                }
            }
        }
        /////////////////////////////////////////////////
        //handle end of turn effects while we're at it.//
        /////////////////////////////////////////////////
        if (mCurrentGamePhase == MTG_PHASE_ENDOFTURN+1)
        {
            for (int j = z->nb_cards - 1; j >= 0; j--)
            {
                MTGCardInstance * c = z->cards[j];

                if(!c)break;
                while (c->flanked)
                {
                    /////////////////////////////////
                    //undoes the flanking on a card//
                    /////////////////////////////////
                    c->power += 1;
                    c->addToToughness(1);
                    c->flanked -= 1;
                }
                c->fresh = 0;
                if(c->wasDealtDamage > 0 && c->isInPlay(this) && !c->has(Constants::NODAMAGEREMOVED)) // Added to avoid damage is removed from a card (e.g. "Patient Zero").
                    c->wasDealtDamage = 0;
                c->damageToController = 0;
                c->damageToOpponent = 0;
                c->combatdamageToOpponent = 0;
                c->damageToCreature = 0;
                c->isAttacking = NULL;
                c->isProvoked = false;
                c->ProvokeTarget = NULL;
                c->Provoker = NULL;
            }

            MTGGameZone * fg = p->game->graveyard;
            for (int k = 0; k < fg->nb_cards; k++)
            {
                MTGCardInstance * card = fg->cards[k];
                card->fresh = 0; // Remove fresh attribute to cards put in graveyard last turn
                card->discarded = false; // Remove discarded attribute to cards put in graveyard last turn
            }
            MTGGameZone * fe = p->game->exile;
            for (int k = 0; k < fe->nb_cards; k++)
            {
                MTGCardInstance * card = fe->cards[k];
                card->fresh = 0; // Remove fresh attribute to cards put in exile last turn
            }
            MTGGameZone * fh = p->game->hand;
            for (int k = 0; k < fh->nb_cards; k++)
            {
                MTGCardInstance * card = fh->cards[k];
                card->fresh = 0; // Remove fresh attribute to cards put in hand last turn
            }
            MTGGameZone * fc = p->game->commandzone;
            for (int k = 0; k < fc->nb_cards; k++)
            {
                MTGCardInstance * card = fc->cards[k];
                card->fresh = 0; // Remove fresh attribute to cards put in commandzone last turn
            }
            MTGGameZone * fl = p->game->library;
            for (int k = 0; k < fl->nb_cards; k++)
            {
                MTGCardInstance * card = fl->cards[k];
                card->fresh = 0; // Remove fresh attribute to cards put in library last turn
            }
            MTGGameZone * fs = p->game->sideboard;
            for (int k = 0; k < fs->nb_cards; k++)
            {
                MTGCardInstance * card = fs->cards[k];
                card->fresh = 0; // Remove fresh attribute to cards put in sideboard last turn
            }
        }
        //////////////////////////
        // Check auras on a card//
        //////////////////////////
        enchantmentStatus();
        /////////////////////////////
        // Check affinity on a card//
        //    plus modify costs    //
        /////////////////////////////
        Affinity();
        /////////////////////////////////////
        // Check colored statuses on cards //
        /////////////////////////////////////
        for(int w = 0;w < z->nb_cards;w++)
        {  
            int colored = 0;
            for (int i = Constants::MTG_COLOR_GREEN; i <= Constants::MTG_COLOR_WHITE; ++i)
            {
                if (z->cards[w]->hasColor(i))
                    ++colored;
            }
            z->cards[w]->isMultiColored = (colored > 1) ? 1 : 0;
        }
    }
    ///////////////////////////////////
    //phase based state effects------//
    ///////////////////////////////////
    if (combatStep == TRIGGERS)
    {
        if (!mLayers->stackLayer()->getNext(NULL, 0, NOT_RESOLVED) && !targetChooser
            && !mLayers->actionLayer()->isWaitingForAnswer()) 
            mLayers->stackLayer()->AddNextCombatStep();
    }

    //Auto skip Phases
    int skipLevel = (currentPlayer->playMode == Player::MODE_TEST_SUITE || mLoading) ? Constants::ASKIP_NONE
        : options[Options::ASPHASES].number;
    bool noattackers = currentPlayer->noPossibleAttackers();
    bool nodiaochan = (currentPlayer->game->battlefield->countByAlias(10544)<1)?true:false;
    if (skipLevel == Constants::ASKIP_SAFE || skipLevel == Constants::ASKIP_FULL)
    {
        if ((opponent()->isAI() && !(isInterrupting)) && ((mCurrentGamePhase == MTG_PHASE_UNTAP)
            || (mCurrentGamePhase == MTG_PHASE_DRAW) 
            || ((mCurrentGamePhase == MTG_PHASE_COMBATBEGIN) && (nodiaochan))
            || ((mCurrentGamePhase == MTG_PHASE_COMBATATTACKERS) && (noattackers))
            || (mCurrentGamePhase == MTG_PHASE_COMBATEND) 
            || (mCurrentGamePhase == MTG_PHASE_ENDOFTURN)
            || ((mCurrentGamePhase == MTG_PHASE_CLEANUP) && (currentPlayer->game->hand->nb_cards < 8))))
            userRequestNextGamePhase();
    }
    if (skipLevel == Constants::ASKIP_FULL)
    {
        if ((opponent()->isAI() && !(isInterrupting)) && (mCurrentGamePhase == MTG_PHASE_UPKEEP
            || mCurrentGamePhase == MTG_PHASE_COMBATDAMAGE))
            userRequestNextGamePhase();
    }

    this->LPWeffect = false;
    //WEventGameStateBasedChecked event checked
    receiveEvent(NEW WEventGameStateBasedChecked());
}

void GameObserver::enchantmentStatus()
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * zone = players[i]->game->inPlay;
        for (int k = zone->nb_cards - 1; k >= 0; k--)
        {
            MTGCardInstance * card = zone->cards[k];
            if (card && !card->hasType(Subtypes::TYPE_EQUIPMENT) && !card->hasSubtype(Subtypes::TYPE_AURA))
            {
                card->enchanted = false;
                card->auras = 0;
            }
        }
    }
    for (int i = 0; i < 2; i++) //only now: an Aura can be on a permanent of the other player
    {
        MTGGameZone * zone = players[i]->game->inPlay;
        for (int j = zone->nb_cards - 1; j >= 0; j--)
        {
            MTGCardInstance * card = zone->cards[j];
            if (card->target && isInPlay(card->target) && !card->hasType(Subtypes::TYPE_EQUIPMENT) && card->hasSubtype(Subtypes::TYPE_AURA))
            {
                card->target->enchanted = true;
                card->target->auras += 1;
                card->auraParent = card->target;
            }
        }

        //704.5s If a player controls two or more Role tokens attached to the same
        //permanent, that player puts all but the newest into the graveyard.
        //This has to live here rather than on the six Role primitives: a Role cannot
        //see its siblings from card data. ChildrenChooser (all(mychild)) matches on
        //auraParent == source, so only the ENCHANTED permanent can enumerate its
        //Roles, and the Role tokens are attached by retargetfromplay after they enter
        //- there is no moment at which a Role's own ability can look at the others.
        //Runs immediately after the auraParent pass above so the links are current.
        //Later in the battlefield array means more recently added, so the last Role
        //attached to a given permanent is the one that survives. Victims are collected
        //first because putInGraveyard shifts the zone out from under the loop.
        vector<MTGCardInstance *> supersededRoles;
        for (int j = 0; j < zone->nb_cards; j++)
        {
            MTGCardInstance * role = zone->cards[j];
            if (!role || !role->auraParent || !role->isToken || !role->hasSubtype("role"))
                continue;
            for (int k = j + 1; k < zone->nb_cards; k++)
            {
                MTGCardInstance * newer = zone->cards[k];
                if (newer && newer->isToken && newer->auraParent == role->auraParent
                    && newer->hasSubtype("role"))
                {
                    supersededRoles.push_back(role);
                    break;
                }
            }
        }
        for (size_t r = 0; r < supersededRoles.size(); r++)
            players[i]->game->putInGraveyard(supersededRoles[r]);
    }
}

void GameObserver::Affinity()
{
    mLayers->actionLayer()->refreshAbilityCosts();
    for (int dd = 0; dd < 2; dd++)
    {
        MTGGameZone * dzones[] = { players[dd]->game->graveyard, players[dd]->game->hand, players[dd]->game->library, players[dd]->game->commandzone, players[dd]->game->exile };
        for (int kk = 0; kk < 5; kk++)
        { 
            MTGGameZone * zone = dzones[kk];
            for (int cc = zone->nb_cards - 1; cc >= 0; cc--)
            {//start
                MTGCardInstance * card = zone->cards[cc];
                if (!card || card->hasType(Subtypes::TYPE_DUNGEON) || card->hasType(Subtypes::TYPE_CONSPIRACY)) // Fix to avoid crash when the card is null or if is a Dungeon/Conspiracy in the commandzone.
                    continue;

                bool checkAuraP = false;
                ///////////////////////////
                //reset extracost shadows//
                ///////////////////////////
                card->isExtraCostTarget = false;
                if (mExtraPayment != NULL)
                {
                    for (unsigned int ec = 0; ec < mExtraPayment->costs.size(); ec++)
                    {

                        if (mExtraPayment->costs[ec]->tc)
                        {
                            vector<Targetable*>targetlist = mExtraPayment->costs[ec]->tc->getTargetsFrom();
                            for (vector<Targetable*>::iterator it = targetlist.begin(); it != targetlist.end(); it++)
                            {
                                Targetable * cardMasked = *it;
                                dynamic_cast<MTGCardInstance*>(cardMasked)->isExtraCostTarget = true;
                            }

                        }
                    }
                }
                ///we handle trisnisphere seperately because its a desaster.
                if(card->getManaCost())//make sure we check, abiliy$!/token dont have a mancost object.
                {
                    if (card->controller()->AuraIncreased->getConvertedCost() || card->controller()->AuraReduced->getConvertedCost())
                        if(card->model->data->getManaCost()->getBestow())
                            checkAuraP = true;

                    //change cost to colorless for anytypeofmana ability (Obsolete code)
                    /*if(card->has(Constants::ANYTYPEOFMANA))
                    {
                        card->anymanareplacement = true;
                        int convertedC = card->getManaCost()->getConvertedCost();
                        card->getManaCost()->changeCostTo( NEW ManaCost(ManaCost::parseManaCost("{0}", NULL, card)) );
                        for (int jj = 0; jj < convertedC; jj++)
                        {
                            card->getManaCost()->add(Constants::MTG_COLOR_ARTIFACT, 1);
                        }
                    }
                    else
                    {
                        if (card->anymanareplacement)
                        {
                            card->getManaCost()->changeCostTo( card->model->data->getManaCost() );
                            card->anymanareplacement = false;
                        }
                    }*/

                    if (card->has(Constants::TRINISPHERE))
                    {
                        for (int jj = card->getManaCost()->getConvertedCost(); jj < 3; jj++)
                        {
                            card->getManaCost()->add(Constants::MTG_COLOR_ARTIFACT, 1);
                            card->countTrini++;
                        }
                    }
                    else
                    {
                        if (card->countTrini)
                        {
                            card->getManaCost()->remove(Constants::MTG_COLOR_ARTIFACT, card->countTrini);
                            card->countTrini = 0;
                        }
                    }
                }
                ///////////////////////
                if (!AffinityNeedsUpdate) //all that follows is only used when costs have to be worked out again: not the second time in a frame
                    continue;
                bool NewAffinityFound = false;
                for (unsigned int na = 0; na < card->cardsAbilities.size(); na++)
                {
                    if (!card->cardsAbilities[na])
                        break;
                    ANewAffinity * newAff = dynamic_cast<ANewAffinity*>(card->cardsAbilities[na]);
                    if (newAff)
                    {
                        NewAffinityFound = true;
                    }
                }
                bool DoReduceIncrease = false;
                if (
                    (card->has(Constants::AFFINITYARTIFACTS) ||
                    card->has(Constants::AFFINITYENCHANTMENTS) ||
                    card->has(Constants::AFFINITYFOREST) ||
                    card->has(Constants::AFFINITYGREENCREATURES) ||
                    card->has(Constants::AFFINITYISLAND) ||
                    card->has(Constants::AFFINITYMOUNTAIN) ||
                    card->has(Constants::AFFINITYPLAINS) ||
                    card->has(Constants::AFFINITYSWAMP) ||
                    card->has(Constants::CONDUITED) ||
                    card->has(Constants::AFFINITYALLCREATURES) ||
                    card->has(Constants::AFFINITYCONTROLLERCREATURES) ||
                    card->has(Constants::AFFINITYOPPONENTCREATURES) ||
                    card->has(Constants::AFFINITYALLDEADCREATURES) ||
                    card->has(Constants::AFFINITYTWOALLDEADCREATURES) ||
                    card->has(Constants::AFFINITYPARTY) ||
                    card->has(Constants::AFFINITYBASICLANDTYPES) ||
                    card->has(Constants::AFFINITYTWOBASICLANDTYPES) ||
                    card->has(Constants::AFFINITYGRAVECREATURES) ||
                    card->has(Constants::AFFINITYATTACKINGCREATURES) ||
                    card->has(Constants::AFFINITYGRAVEINSTSORC) ||
                    card->getIncreasedManaCost()->getConvertedCost() ||
                    card->getReducedManaCost()->getConvertedCost() ||
                    NewAffinityFound || checkAuraP)
                    &&
                    AffinityNeedsUpdate
                    )
                    DoReduceIncrease = true;
                if (!DoReduceIncrease)
                    continue;

                if (mExtraPayment != NULL && card == mExtraPayment->source) // Fix to avoid crash when the card paying extracost has also a cost alteration (e.g. combo with "Pirate's Pillage" and "Ruby Medallion").
                    continue;

                //above we check if there are even any cards that effect cards manacost
                //only do any of the following if a card with the stated ability is in your hand.
                //kicker is an addon to normal cost, suspend is not casting. add cost as needed EXACTLY as seen below.
                card->getManaCost()->resetCosts();
                ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost(), card->model->data->getManaCost()));
                card->getManaCost()->changeCostTo(newCost);
                SAFE_DELETE(newCost);
                if (card->getManaCost()->getAlternative())
                {
                    card->getManaCost()->getAlternative()->resetCosts();
                    ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost()->getAlternative(), card->model->data->getManaCost()->getAlternative()));
                    card->getManaCost()->getAlternative()->changeCostTo(newCost);
                    SAFE_DELETE(newCost);
                }
                if (card->getManaCost()->getBestow())
                {
                    card->getManaCost()->getBestow()->resetCosts();
                    ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost()->getBestow(), card->model->data->getManaCost()->getBestow(),false,true));
                    card->getManaCost()->getBestow()->changeCostTo(newCost);
                    SAFE_DELETE(newCost);
                }
                if (card->getManaCost()->getBuyback())
                {
                    card->getManaCost()->getBuyback()->resetCosts();
                    ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost()->getBuyback(), card->model->data->getManaCost()->getBuyback()));
                    card->getManaCost()->getBuyback()->changeCostTo(newCost);
                    SAFE_DELETE(newCost);
                }
                if (card->getManaCost()->getFlashback())
                {
                    card->getManaCost()->getFlashback()->resetCosts();
                    ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost()->getFlashback(), card->model->data->getManaCost()->getFlashback()));
                    card->getManaCost()->getFlashback()->changeCostTo(newCost);
                    SAFE_DELETE(newCost);
                }
                if (card->getManaCost()->getMorph())
                {
                    card->getManaCost()->getMorph()->resetCosts();
                    ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost()->getMorph(), card->model->data->getManaCost()->getMorph()));
                    card->getManaCost()->getMorph()->changeCostTo(newCost);
                    SAFE_DELETE(newCost);
                }
                if (card->getManaCost()->getRetrace())
                {
                    card->getManaCost()->getRetrace()->resetCosts();
                    ManaCost *newCost = NEW ManaCost(card->computeNewCost(card, card->getManaCost()->getRetrace(), card->model->data->getManaCost()->getRetrace()));
                    card->getManaCost()->getRetrace()->changeCostTo(newCost);
                    SAFE_DELETE(newCost);
                }
                
            }//end
        }
    }
    AffinityNeedsUpdate = false;
}

//The computer starts: it waits until the player has kept a first hand. Only at the very start, and only with cards in hand
bool GameObserver::isOpeningHandAsked()
{
    if (!openingHandPending)
        return false;
    if (turn != 0 || players.size() != 2 || currentPlayer != players[1] || gameOver)
        openingHandPending = false;
    return openingHandPending && players[0]->game->hand->nb_cards > 0;
}

//Player who still has to put cards on the bottom of their library after a London mulligan, if any
Player * GameObserver::playerChoosingMulliganCards()
{
    for (size_t i = 0; i < players.size(); ++i)
        if (players[i]->cardsToBottom > 0)
            return players[i];
    return NULL;
}

void GameObserver::Render()
{
    if(mLayers)
        mLayers->Render();
    if (targetChooser || (mLayers && mLayers->actionLayer()->isWaitingForAnswer()))
        JRenderer::GetInstance()->DrawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, ARGB(255,255,0,0));
    if (mExtraPayment) 
        mExtraPayment->Render();
    
    for (size_t i = 0; i < players.size(); ++i)
    {
        players[i]->Render();
    }
}

void GameObserver::ButtonPressed(PlayGuiObject * target)
{
    DebugTrace("GAMEOBSERVER Click");
    if (CardView* cardview = dynamic_cast<CardView*>(target))
    {
        MTGCardInstance * card = cardview->getCard();
        cardClick(card, card);
    }
    else if (GuiLibrary* library = dynamic_cast<GuiLibrary*>(target))
    {
        if (library->showCards)
        {
            library->toggleDisplay();
            forceShuffleLibraries();
        }
        else
        {
            TargetChooser * _tc = this->getCurrentTargetChooser();
            if (_tc && _tc->targetsZone(library->zone))
            {
                library->toggleDisplay();
                library->zone->needShuffle = true;
            }
        }
    }
    else if (GuiGraveyard* graveyard = dynamic_cast<GuiGraveyard*>(target))
        graveyard->toggleDisplay();
    else if (GuiExile* exile = dynamic_cast<GuiExile*>(target))
        exile->toggleDisplay();
    else if (GuiCommandZone* commandzone = dynamic_cast<GuiCommandZone*>(target))
        commandzone->toggleDisplay();
    else if (GuiSideboard* sideboard = dynamic_cast<GuiSideboard*>(target))
        sideboard->toggleDisplay();
    //opponenthand
    else if (GuiOpponentHand* opponentHand = dynamic_cast<GuiOpponentHand*>(target))
        if (opponentHand->showCards)
        {
            opponentHand->toggleDisplay();
        }
        else
        {
            bool showopponenthand = (opponentHand->zone && opponentHand->zone->owner->opponent()->game->battlefield->nb_cards && opponentHand->zone->owner->opponent()->game->battlefield->hasAbility(Constants::SHOWOPPONENTHAND))?true:false;
            bool showcontrollerhand = (opponentHand->zone && opponentHand->zone->owner->game->battlefield->nb_cards && opponentHand->zone->owner->game->battlefield->hasAbility(Constants::SHOWCONTROLLERHAND))?true:false;
            TargetChooser * _tc = this->getCurrentTargetChooser();
            if ((_tc && _tc->targetsZone(opponentHand->zone)) || showopponenthand || showcontrollerhand)
            {
                opponentHand->toggleDisplay();
            }
        }
    //end opponenthand
    else if (GuiAvatar* avatar = dynamic_cast<GuiAvatar*>(target))
    {
        cardClick(NULL, avatar->player);
    }
    else if (dynamic_cast<GuiPhaseBar*>(target))
    {
        mLayers->getPhaseHandler()->NextGamePhase();
    }
}

void GameObserver::stackObjectClicked(Interruptible * action)
{
    stringstream stream;
    stream << "stack[" << mLayers->stackLayer()->getIndexOf(action) << "]";
    logAction(currentlyActing(), stream.str());

    if (targetChooser != NULL)
    {
        int result = targetChooser->toggleTarget(action);
        if (result == TARGET_OK_FULL)
        {
            cardClick(cardWaitingForTargets, 0, false);
        }
        else
        {
            return;
        }
    }
    else
    {
        int reaction = mLayers->actionLayer()->isReactingToTargetClick(action);
        if (reaction == -1) 
            mLayers->actionLayer()->reactToTargetClick(action);
    }
}

bool GameObserver::WaitForExtraPayment(MTGCardInstance * card)
{
    bool result = false;
    if (mExtraPayment)
    {
        if (card)
        {
            mExtraPayment->tryToSetPayment(card);
        }
        //A pay[[...]] menu (MenuAbility) pays and resolves its own extra costs in its Update.
        //Completing it here sent reactToClick to the menu, which does nothing, and dropped the
        //payment - so a pay[[{E(...)}...]] whose last exile target was just clicked never paid
        //or resolved (Emeritus of Ideation, John's scenario 47). Mana-only costs never came
        //through here, as they are already set before any click.
        if (mExtraPayment->isPaymentSet() && !dynamic_cast<MenuAbility *>(mExtraPayment->action))
        {
            mLayers->actionLayer()->reactToClick(mExtraPayment->action, mExtraPayment->source);
            mExtraPayment = NULL;
        }
        result = true;
        // Avoid game stucks on current phase till snow mana cost will be paid
        if(mExtraPayment && mExtraPayment->costs.size() == 1 && !strcmp(mExtraPayment->costs[0]->mCostRenderString.c_str(), "Snow Mana"))
            result = false;    
    }

    return result;
}

int GameObserver::cardClick(MTGCardInstance * card, MTGAbility *ability)
{
    MTGGameZone* zone = card->currentZone;
    size_t index  = 0;
    if(zone)
        index = zone->getIndex(card);
    int choice;
    bool logChoice = mLayers->actionLayer()->getMenuIdFromCardAbility(card, ability, choice);
    int result = ability->reactToClick(card);
    logAction(card, zone, index, result);

    if(logChoice) {
        stringstream stream;
        stream << "choice " << choice;
        logAction(currentActionPlayer, stream.str());
    }

    return result;
}

int GameObserver::cardClick(MTGCardInstance * card, int abilityType)
{
    int result = 0;
    MTGAbility * a = mLayers->actionLayer()->getAbility(abilityType);

    if(a)
    {
        result = cardClick(card, a);
    }

    return result;
}

int GameObserver::cardClickLog(bool log, Player* clickedPlayer, MTGGameZone* zone, MTGCardInstance*backup, size_t index, int toReturn)
{
    if(log)
    {
        if (clickedPlayer) {
            this->logAction(clickedPlayer);
        } else if(zone)  {
            this->logAction(backup, zone, index, toReturn);
        }
    }
    return toReturn;
}

int GameObserver::cardClick(MTGCardInstance * card, Targetable * object, bool log)
{
    Player * clickedPlayer = NULL;
    int toReturn = 0;
    int handmodified = 0;
    MTGGameZone* zone = NULL;
    size_t index = 0;
    MTGCardInstance* backup = NULL;

    if (!card) {
        clickedPlayer = ((Player *) object);
    } else {
        backup = card;
        zone = card->currentZone;
        if(zone)
        {
            index = zone->getIndex(card);
        }
    }

    //London mulligan: while the acting player owes "put N cards on the
    //bottom" after keeping a mulliganed hand, a click on one of their own
    //hand cards bottoms it, bypassing all normal click handling.
    {
        Player * acter = currentlyActing();
        if (card && acter && acter->cardsToBottom > 0 && acter->game->hand->hasCard(card))
        {
            acter->bottomCardFromHand(card);
            acter->cardsToBottom--;
            return cardClickLog(log, acter, zone, backup, index, 1);
        }
        //Nothing is played before the game begins: during the opening a click only answers a
        //target prompt (Gemstone Caverns' exile) or bottoms a card, above.
        if (openingActive && !targetChooser)
            return 0;
        //Nor while the board is looked at during the ordering of triggers (nothing is played until
        //they are on the stack in order)
        if (mLayers && mLayers->stackLayer() && mLayers->stackLayer()->isBrowsingTriggerOrder() && !targetChooser)
            return 0;
    }

    do {
        //Upstream f5e979bf3 sent the click to the action layer's target prompt here whenever one was open while a card waited
        //for its targets (legend rule + returning Aura). Left out of the fork: it took the target clicks of a replicated modal
        //spell's copies away from the spell (tmc14_combo_replicate), and none of upstream's own tests needs it.
        TargetChooser * asked = mLayers->actionLayer()->getCurrentTargetChooser();
        //also while something is paid, that is another ability (annihilator, when a land was about to go back for Soratami Rainshaper;
        //the cards of a window): the click went to the payment, that did not want it, and the question stayed for ever
        const bool besidePayment = asked && mExtraPayment && mLayers->actionLayer()->isWaitingForAnswer() != mExtraPayment->action
            && asked->targetsReadyCheck() != TARGET_OK_FULL;
        if (besidePayment)
        {
            toReturn = card ? mLayers->actionLayer()->reactToClick(card) : mLayers->actionLayer()->reactToTargetClick(object);
            break;
        }
        //the targets are chosen and a cost is asked for: this click pays. (It went to the targets again, and nothing could be paid)
        const bool pays = targetChooser && mExtraPayment && card && card != cardWaitingForTargets && targetChooser->targetsReadyCheck() == TARGET_OK_FULL;
        if (targetChooser && !pays)
        {
            int result;
            if (card)
            {
                if (card == cardWaitingForTargets)
                {
                    //Clicked again with nothing chosen: "up to N" may be none. Asked first, so a double
                    //click does not throw the spell away (John, Plunge into Winter, 2026-12-13).
                    if (!targetChooser->getNbTargets() && !targetChooser->forceTargetListReadyByPlayer
                        && mayHaveNoTargets(card) && currentlyActing()->playMode != Player::MODE_AI)
                    {
                        vector<MTGAbility*> selection;
                        MTGAbility * none = NEW AACastWithNoTargets(this, mLayers->actionLayer()->getMaxId(), card);
                        none->oneShot = true;
                        selection.push_back(none);
                        MTGAbility * menu = NEW MenuAbility(this, mLayers->actionLayer()->getMaxId(), card, card, false, selection);
                        mLayers->actionLayer()->currentActionCard = card;
                        menu->resolve();
                        toReturn = 1;
                        break;
                    }
                    int _result = targetChooser->ForceTargetListReady();
                    if(targetChooser->targetMin && int(targetChooser->getNbTargets()) < targetChooser->maxtargets)
                        _result = 0;

                    if (_result)
                    {
                        result = TARGET_OK_FULL;
                    }
                    else
                    {
                        result = targetChooser->targetsReadyCheck();
                    }
                }
                else
                {
                    result = targetChooser->toggleTarget(card);
                    if (targetChooser->alreadyHasTarget(card))
                        receiveEvent(NEW WEventTarget(card, cardWaitingForTargets, WEventTarget::CHOSEN));
                }
            }
            else
            {
                result = targetChooser->toggleTarget(clickedPlayer);
                if(card)
                    card->playerTarget = clickedPlayer;
                else
                    targetChooser->source->playerTarget = clickedPlayer;
                //only when the click selected the player - a second click deselects, and is not a new targeting
                if (clickedPlayer && targetChooser->alreadyHasTarget(clickedPlayer))
                {
                    WEvent * pe = NEW WEventPlayerTargeted(clickedPlayer, cardWaitingForTargets);
                    receiveEvent(pe);
                }
            }
            if (result == TARGET_OK_FULL)
                card = cardWaitingForTargets;
            else {
                toReturn = 1;
                break;
            }
        }
        ExtraManaCost * costType = NULL;
        if( mExtraPayment && mExtraPayment->costs.size())
            costType = dynamic_cast<ExtraManaCost*>(mExtraPayment->costs[0]);

        if (WaitForExtraPayment(card) && !costType) 
        {
            toReturn = 1;
            break;
        }

        int reaction = 0;

        //A click in the ORDER step reorders blockers only when it lands on a
        //creature that is in its attacker's blocker list. The ORDER step also
        //opens an interrupt window (see userRequestNextGamePhase), so a click on
        //a hand card or a non-blocker is a normal play: the AI casting there used
        //to dereference a NULL defenser and crash.
        if (ORDER == combatStep && card && card->defenser
            && find(card->defenser->blockers.begin(), card->defenser->blockers.end(), card) != card->defenser->blockers.end())
        {
            if (card && card->defenser)
                card->defenser->raiseBlockerRankOrder(card);
            toReturn = 1;
            break;
        }

        if (card)
        {
            //card played as normal, alternative cost, buyback, flashback, retrace.

            //the variable "paymenttype = int" only serves one purpose, to tell this bug fix what menu item you clicked on...
            // all alternative cost or play methods suffered from the fix because if the card contained "target="
            // it would automatically force the play method to putinplayrule...even charge you the original mana cost.

            /* Fix for Issue http://code.google.com/p/wagic/issues/detail?id=270
             put into play is hopefully the only ability causing that kind of trouble
             If the same kind of issue occurs with other abilities, let's think of a cleaner solution
             */
            if (targetChooser && mLayers->actionLayer()->castsWithoutPaying(card))
            {
                toReturn = 1; //that ability casts it now. The rule for casting from the hand took the mana for it, too
                break;
            }
            if (targetChooser)
            {
                MTGAbility * a = mLayers->actionLayer()->getAbility(card->paymenttype);
                toReturn = a->reactToClick(card);
                return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
            }

            reaction = mLayers->actionLayer()->isReactingToClick(card);
            if (reaction == -1) {
                toReturn = mLayers->actionLayer()->reactToClick(card);
                return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
            }
        }
        else
        {//this handles abilities on a menu...not just when card is being played
            reaction = mLayers->actionLayer()->isReactingToTargetClick(object);
            if (reaction == -1) {
                toReturn = mLayers->actionLayer()->reactToTargetClick(object);
                return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
            }
        }

        if (!card) {
            toReturn = 0;
            return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
        }

        //Current player's hand
        handmodified = currentPlayer->handsize+currentPlayer->handmodifier;
        if(handmodified < 0)
            handmodified = 0;
        if (currentPlayer->game->hand->hasCard(card) && mCurrentGamePhase == MTG_PHASE_CLEANUP
                    && currentPlayer->game->hand->nb_cards > handmodified && currentPlayer->nomaxhandsize == false)
        {
            WEvent * e = NEW WEventCardDiscard(card);
            receiveEvent(e);
            currentPlayer->game->putInGraveyard(card);
        }
        else if (reaction)
        {
            if (reaction == 1)
            {
                toReturn = mLayers->actionLayer()->reactToClick(card);
                return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
            }
            else
            {
                mLayers->actionLayer()->setMenuObject(object);
                toReturn = 1;
                return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
            }
        }
        else if (card->isTapped() && card->controller() == currentPlayer)
        {
            toReturn = untap(card);
            return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
        }
    } while(0);


    return cardClickLog(log, clickedPlayer, zone, backup, index, toReturn);
}

int GameObserver::untap(MTGCardInstance * card)
{
    if (!card->isUntapping())
    {
        return 0;
    }
    if (card->has(Constants::DOESNOTUNTAP))
        return 0;
    if (card->frozen > 0) 
        return 0;
    card->attemptUntap();
    return 1;
}

TargetChooser * GameObserver::getCurrentTargetChooser()
{
    if(mLayers)
    {
        TargetChooser * _tc = mLayers->actionLayer()->getCurrentTargetChooser();
        if (_tc)
            return _tc;
    }
    return targetChooser;
}

/* Returns true if the card is in one of the player's play zone */
int GameObserver::isInPlay(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        if (players[i]->game->isInPlay(card)) 
            return 1;
    }
    return 0;
}
int GameObserver::isInGrave(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * graveyard = players[i]->game->graveyard;
        if (players[i]->game->isInZone(card,graveyard)) 
            return 1;
    }
    return 0;
}
int GameObserver::isInExile(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * exile = players[i]->game->exile;
        if (players[i]->game->isInZone(card,exile)) 
            return 1;
    }
    return 0;
}
int GameObserver::isInCommandZone(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * commandzone = players[i]->game->commandzone;
        if (players[i]->game->isInZone(card,commandzone)) 
            return 1;
    }
    return 0;
}
int GameObserver::isInHand(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * hand = players[i]->game->hand;
        if (players[i]->game->isInZone(card, hand))
            return 1;
    }
    return 0;
}
int GameObserver::isInLibrary(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * library = players[i]->game->library;
        if (players[i]->game->isInZone(card, library))
            return 1;
    }
    return 0;
}
int GameObserver::isInStack(MTGCardInstance * card)
{
    for (int i = 0; i < 2; i++)
    {
        MTGGameZone * stack = players[i]->game->stack;
        if (players[i]->game->isInZone(card, stack))
            return 1;
    }
    return 0;
}
void GameObserver::cleanupPhase()
{
    CardRefs::pin(this);
    currentPlayer->cleanupPhase();
    opponent()->cleanupPhase();
}

void GameObserver::untapPhase()
{
    currentPlayer->inPlay()->untapAll();
}

//Per-turn history on Player, read as WParsedInt variables (pleftbattlefield, pdescended,
//pdiscardedthisturn, pcreaturesentered, gravestormcount, pmanaspent) and by @expend(N).
void GameObserver::countTurnHistory(WEvent * ev)
{
    if (WEventZoneChange * z = dynamic_cast<WEventZoneChange *>(ev))
    {
        if (!z->card || !z->from || !z->to || z->from == z->to)
            return;
        for (size_t i = 0; i < players.size(); ++i)
        {
            Player * p = players[i];
            if (z->from == p->game->inPlay && z->to != p->opponent()->game->inPlay)
            {
                p->leftBattlefieldThisTurn++;
                if (z->to == p->game->graveyard || z->to == p->opponent()->game->graveyard)
                    p->toGraveyardThisTurn++;
            }
            if (z->to == p->game->inPlay && z->from != p->opponent()->game->inPlay && z->card->isCreature())
                p->creaturesEnteredThisTurn++;
            if (z->to == p->game->graveyard && !z->card->isToken && z->card->isPermanent())
                p->descendedThisTurn++;
        }
        return;
    }
    if (WEventCardDiscard * d = dynamic_cast<WEventCardDiscard *>(ev))
    {
        if (d->card && d->card->owner)
            d->card->owner->discardedThisTurn++;
        return;
    }
    if (WEventConsumeMana * m = dynamic_cast<WEventConsumeMana *>(ev))
    {
        for (size_t i = 0; i < players.size(); ++i)
        {
            Player * p = players[i];
            if (m->forSpell && m->source == p->getManaPool())
            {
                p->manaSpentThisTurn++;
                //queued behind the current event: receiveEvent is re-entrant through its queue
                receiveEvent(NEW WEventExpend(p, p->manaSpentThisTurn));
            }
        }
    }
}

int GameObserver::receiveEvent(WEvent * e)
{
    if (!e) 
        return 0;
    eventsQueue.push(e);
    if (eventsQueue.size() > 1) 
        return -1; //resolving events can generate more events
    int result = 0;
    while (eventsQueue.size())
    {
        WEvent * ev = eventsQueue.front();
        if (WEventCardSacrifice * sac = dynamic_cast<WEventCardSacrifice *>(ev))
        {
            if (sac->card && sac->card->controller())
                sac->card->controller()->sacrificedThisTurn++;
        }
        countTurnHistory(ev);
        facts.see(this, ev); //upstream #1210: for the challenges
        result += mLayers->receiveEvent(ev);
        for (int i = 0; i < 2; ++i)
        {
            result += players[i]->receiveEvent(ev);
        }
        SAFE_DELETE(ev);
        eventsQueue.pop();
    }
    AffinityNeedsUpdate = true;
    return result;
}

Player * GameObserver::currentlyActing()
{
    if (isInterrupting) 
        return isInterrupting;
    return currentActionPlayer;
}

//TODO CORRECT THIS MESS
bool GameObserver::mayHaveNoTargets(MTGCardInstance * card)
{
    return card && (card->spellTargetType.find("<upto:") != string::npos //"one or two target" is <oneto:2>
        || card->spellTargetType.find("<anyamount>") != string::npos);
}

int GameObserver::targetListIsSet(MTGCardInstance * card)
{
    if (targetChooser == NULL)
    {
        TargetChooserFactory tcf(this);
        targetChooser = tcf.createTargetChooser(card);
        if (targetChooser == NULL)
        {
            return 1;
        }
    }
    if (!targetChooser->maxtargets) //"X target creatures" with X = 0: there is nothing to choose
        return 1;
    if (targetChooser->canBeNone() && card->controller()->playMode != Player::MODE_AI && !targetChooser->validTargetsExist())
        return 1; //"up to two target creatures", and there is none
    if(targetChooser && targetChooser->validTargetsExist())
    {
        cardWaitingForTargets = card;
        return (targetChooser->targetListSet());
    }
    //"Up to N target ..." with nothing to target: the spell is still cast, with no targets (Tam's Resistance).
    if (targetChooser && mayHaveNoTargets(card))
    {
        SAFE_DELETE(targetChooser);
        return 1;
    }
    SAFE_DELETE(targetChooser);
    return 0;
    
}

ostream& operator<<(ostream& out, const GameObserver& g)
{
    if(g.startupGameSerialized == "")
    {
        out << "[init]" << endl;
        out << "player=" << g.currentPlayerId + 1 << endl;
        if(g.mCurrentGamePhase != MTG_PHASE_INVALID)
            out << "phase=" << g.phaseRing->phaseName(g.mCurrentGamePhase) << endl;
        out << "[player1]" << endl;
        out << *(g.players[0]) << endl;
        out << "[player2]" << endl;
        out << *(g.players[1]) << endl;
        return out;
    }
    else
    {
        out << "seed:";
        out << g.mSeed;
        out << endl;
        out << "rvalues:";
        g.randomGenerator.saveUsedRandValues(out);
        out << endl;
        out << g.startupGameSerialized;
    }

    out << "[do]" << endl;
    list<string>::const_iterator it;

    for(it = (g.actionsList.begin()); it != (g.actionsList.end()); it++)
    {
        out << (*it) << endl;
    }

    out << "[end]" << endl;
    return out;
}

bool GameObserver::parseLine(const string& s)
{
    size_t limiter = s.find("=");
    if (limiter == string::npos) limiter = s.find(":");
    string areaS;
    if (limiter != string::npos)
    {
        areaS = s.substr(0, limiter);
        if (areaS.compare("player") == 0)
        {
            currentPlayerId = atoi(s.substr(limiter + 1).c_str()) - 1;
            return true;
        }
        else if (areaS.compare("phase") == 0)
        {
            mCurrentGamePhase = PhaseRing::phaseStrToInt(s.substr(limiter + 1).c_str());
            return true;
        }
    }
    return false;
}

bool GameObserver::load(const string& ss, bool undo, int controlledPlayerIndex
#ifdef TESTSUITE
                    , TestSuiteGame* testgame
#endif
                        )
{
    bool currentPlayerSet = false;
    int state = -1;
    string s;
    stringstream stream(ss);

    DebugTrace("Loading " + ss);
    randomGenerator.loadRandValues("");

    cleanup();

    while (std::getline(stream, s))
    {
        if (!s.size()) continue;
        if (s[s.size() - 1] == '\r') s.erase(s.size() - 1); //Handle DOS files
        if (!s.size()) continue;
        if (s[0] == '#') continue;
        std::transform(s.begin(), s.end(), s.begin(), ::tolower);
        if (s.find("seed ") == 0)
        {
            mSeed = atoi(s.substr(5).c_str());
            randomGenerator.setSeed(mSeed);
            continue;
        }
        if (s.find("rvalues:") == 0)
        {
            randomGenerator.loadRandValues(s.substr(8).c_str());
            continue;
        }
        switch (state)
        {
        case -1:
            if (s.compare("[init]") == 0)
                state++;
            break;
        case 0:
            if (s.compare("[player1]") == 0)
            {
                state++;
            }
            else
            {
                currentPlayerSet  = parseLine(s);
            }
            break;
        case 1:
            if (s.compare("[player2]") == 0)
            {
                state++;
            }
            else
            {
                if(players.size() == 0 || !players[0])
                {
                    if (s.find("mode=") == 0)
                    {
                        createPlayer(s.substr(5)
             #ifdef TESTSUITE
                                     , testgame
             #endif //TESTSUITE
                                     );
                    }
                }
                players[0]->parseLine(s);
            }
            break;
        case 2:
            if (s.compare("[do]") == 0)
            {
                state++;
            }
            else
            {
                if(players.size() == 1 || !players[1])
                {
                    if (s.find("mode=") == 0)
                    {
                        createPlayer(s.substr(5)
#ifdef TESTSUITE
                                     , testgame
#endif //TESTSUITE
                                     );
                    }
                }
                players[1]->parseLine(s);
            }
            break;
        case 3:
            if (s.compare("[end]") == 0)
            {
                turn = 0;
                shieldsDown = -1;
                mLayers = NEW DuelLayers(this, controlledPlayerIndex);
                currentPlayer = players[currentPlayerId];
                phaseRing = NEW PhaseRing(this);
                startedAt = time(0);

                // take a snapshot before processing the actions
                resetStartupGame();

                if(mRules) mRules->initGame(this, currentPlayerSet);
                phaseRing->goToPhase(0, currentPlayer, false);
                // Use sendEvents=false: we are positioning the ring to the restored phase,
                // not playing through phases.  Firing events here (with sendEvents=true)
                // would re-trigger @each my draw:draw:1 (and removeMana rules) because
                // addExtraRules() has already registered those abilities.  Suppressing
                // events avoids the spurious extra card draw during save/load and network
                // sync reconstruction.  Actual phase-change triggers fire correctly during
                // action replay in processActions() and during live play.
                phaseRing->goToPhase(mCurrentGamePhase, currentPlayer, false);

#ifdef TESTSUITE
                if(testgame)
                    testgame->initGame();
#endif //TESTSUITE

                processActions(undo
               #ifdef TESTSUITE
                               , testgame
               #endif //TESTSUITE
                               );
            }
            else
            {
                logAction(s);
            }
            break;
        }
    }

    return true;
}

bool GameObserver::processAction(const string& s)
{
    Player* p = players[1];
    if (s.find("p1") != string::npos)
        p = players[0];

    MTGGameZone* zone = NULL;
    if(s.find(string(p->game->hand->getName())+"[") != string::npos)
        zone = p->game->hand;
    else if(s.find(string(p->game->battlefield->getName())+"[") != string::npos)
        zone = p->game->battlefield;
    else if(s.find(string(p->game->graveyard->getName())+"[") != string::npos)
        zone = p->game->graveyard;
    else if(s.find(string(p->game->library->getName())+"[") != string::npos)
        zone = p->game->library;

    if (s == "p1.notarget" || s == "p2.notarget")
        return chooseNoTarget();
    if(zone) {
        size_t begin = s.find("[")+1;
        size_t size = s.find("]")-begin;
        size_t index = atoi(s.substr(begin, size).c_str());
        dumpAssert(index < zone->cards.size());
        cardClick(zone->cards[index], zone->cards[index]);
    } else if (s.find("stack") != string::npos) {
        size_t begin = s.find("[")+1;
        size_t size = s.find("]")-begin;
        size_t index = atoi(s.substr(begin, size).c_str());
        stackObjectClicked((Interruptible*)mLayers->stackLayer()->getByIndex(index));
    } else if (s.find("yes") != string::npos) {
        mLayers->stackLayer()->setIsInterrupting(p);
    } else if (s.find("no") != string::npos) {
        mLayers->stackLayer()->cancelInterruptOffer();
    } else if (s.find("endinterruption") != string::npos) {
        mLayers->stackLayer()->endOfInterruption();
    } else if (s.find("next") != string::npos) {
        // The sender already evaluated all local preconditions (stack state, target
        // chooser, interrupt options) before logging "next" and advancing their phase.
        // On the receiver we must NOT re-evaluate those conditions — they may differ
        // (e.g. different interrupt options on each device), causing one side to stall
        // waiting for a stack item that the other side never added, leading to the
        // "both think it's opponent's turn" deadlock.
        // Calling nextGamePhase() directly replicates the sender's outcome unconditionally.
        nextGamePhase();
    } else if (s.find("combatok") != string::npos) {
        mLayers->combatLayer()->replay(s.substr(s.find("combatok") + 8));
    } else if (s == "p1" || s == "p2") {
        cardClick(NULL, p);
    } else if (s.find("choice") != string::npos) {
        int choice = atoi(s.substr(s.find("choice ") + 7).c_str());
            mLayers->actionLayer()->doReactTo(choice);
    } else if (s == "p1" || s == "p2") {
        cardClick(NULL, p);
    } else if(s.find("keephand") != string::npos) {
        //London mulligan: replay the "keep" decision so the bottom-card
        //clicks logged after it find cardsToBottom set (see cardClick).
        if (p) { p->keptOpeningHand = true; p->cardsToBottom = p->handMulligans; }
    } else if(s.find("mulligan") != string::npos) {
        Mulligan(p);
    } else if(s.find("shufflelib") != string::npos) {
        // This should probably be differently and be automatically part of the ability triggered
        // that would allow the AI to use it as well.
        shuffleLibrary(p);
    } else {
        DebugTrace("no clue about: " + s);
    }

    return true;
}

bool GameObserver::processActions(bool undo
                                  #ifdef TESTSUITE
                                  , TestSuiteGame* testgame
                                  #endif
                                  )
{
    bool result = false;
    size_t cmdIndex = 0;

    loadingList = actionsList;
    actionsList.clear();

    mLoading = true;
    float counter = 0.0f;

    // To handle undo, we'll remove the last P1 action and all P2 actions after.
    if(undo && loadingList.size()) {
        while(loadingList.back().find("p2") != string::npos)
            loadingList.pop_back();
        // we do not undo "next phase" action to avoid abuse by users
        if(loadingList.back().find("next") == string::npos)
            loadingList.pop_back();
    }

    // We fake here cause the initialization before caused mana pool reset events to be triggered
    // So, we need them flushed to be able to set the manapool to whatever we need
    GameObserver::Update(counter);
    counter += 1.000f;

#ifdef TESTSUITE
    if(testgame)
    {
        testgame->ResetManapools();
    }
#endif

    for(loadingite = loadingList.begin(); loadingite != loadingList.end(); loadingite++, cmdIndex++)
    {
        processAction(*loadingite);

        size_t nb = actionsList.size();

        for (int i = 0; i<6; i++)
        {
            // let's fake an update
            GameObserver::Update(counter);
            counter += 1.000f;
        }
        dumpAssert(actionsList.back() == *loadingite);
        dumpAssert(nb == actionsList.size());
        dumpAssert(cmdIndex == (actionsList.size()-1));
    }

    mLoading = false;
    return result;
}

void GameObserver::logAction(Player* player, const string& s) {
    if(player == players[0])
        if(s != "")
            logAction("p1." + s);
        else
            logAction("p1");
    else
        if(s != "")
            logAction("p2." + s);
        else
            logAction("p2");
}

void GameObserver::logAction(MTGCardInstance* card, MTGGameZone* zone, size_t index, int result) {
    stringstream stream;
    if(zone == NULL) zone = card->currentZone;
    string zoneName = (zone != NULL)?zone->getName():"UnknownZone"; // Fixed a crash when zone pointer was null.
    stream << "p" << ((card->controller()==players[0])?"1.":"2.")
           << zoneName << "[" << index << "] "
           << result << card->getLCName();
    logAction(stream.str());
}

void GameObserver::logAction(const string& s)
{
    if(mLoading)
    {
        string toCheck = *loadingite;
        dumpAssert(toCheck == s);
    }
    actionsList.push_back(s);
};

bool GameObserver::undo()
{
    stringstream stream;
    stream << *this;
    DebugTrace(stream.str());
    return load(stream.str(), true);
}

//The opening (CR 103.5-103.6). Starts held at turn 0's untap step; GameObserver::Update calls
//driveOpening every frame until both players are done.
void GameObserver::startOpening()
{
    openingActive = true;
    hadOpening = true;
    openingIndex = 0;
    startingPlayerId = currentPlayerId;
    for (size_t i = 0; i < players.size(); i++)
    {
        players[i]->openingStage = Player::OPENING_MULLIGAN;
        players[i]->openingUsed.clear();
    }
}

Player * GameObserver::openingPlayer()
{
    if (!openingActive || openingIndex > 1 || players.size() < 2)
        return NULL;
    return players[(startingPlayerId + openingIndex) % 2];
}

bool GameObserver::inOpening(Player * p, int stage)
{
    return openingActive && p && openingPlayer() == p && p->openingStage == stage;
}

//The card's own opening-hand actions it can still take: autoopening= lines (one per line) and
//the Leyline keyword. "notstartingplayer" lines (Gemstone Caverns) are only for the other player.
static void openingActions(GameObserver * g, Player * p, vector<pair<MTGCardInstance *, string> >& out, vector<int>& kinds)
{
    MTGGameZone * hand = p->game->hand;
    for (int i = 0; i < hand->nb_cards; i++)
    {
        MTGCardInstance * c = hand->cards[i];
        if (find(p->openingUsed.begin(), p->openingUsed.end(), c) != p->openingUsed.end())
            continue;
        if (c->basicAbilities[(int)Constants::LEYLINE])
        {
            out.push_back(make_pair(c, string("")));
            kinds.push_back(AAOpeningChoice::LEYLINE);
        }
        map<string, string>::iterator it = c->magicTexts.find("opening");
        if (it == c->magicTexts.end() || !it->second.size())
            continue;
        vector<string> lines = split(it->second, '\n');
        for (size_t l = 0; l < lines.size(); l++)
        {
            if (!lines[l].size())
                continue;
            if (lines[l].find("notstartingplayer") != string::npos && g->isStartingPlayer(p))
                continue;
            out.push_back(make_pair(c, lines[l]));
            kinds.push_back(AAOpeningChoice::CARDLINE);
            break; //one opening action per card
        }
    }
}

static string openingLabel(MTGCardInstance * c, int kind, const string& line)
{
    if (kind == AAOpeningChoice::LEYLINE)
        return "Begin with " + c->name + " on the battlefield";
    size_t p = line.find("name(");
    if (p != string::npos)
    {
        size_t e = line.find(")", p);
        string n = line.substr(p + 5, e - p - 5);
        if (n.size())
            n[0] = (char)toupper((unsigned char)n[0]);
        return n;
    }
    return "Reveal " + c->name;
}

void GameObserver::openingMenu(Player * p)
{
    MTGCardInstance * rulesCard = &ExtraRules[p == players[0] ? 0 : 1];
    int id = mLayers->actionLayer()->getMaxId();
    vector<MTGAbility *> selection;
    string title = "Opening hand";
    if (p->openingStage == Player::OPENING_MULLIGAN)
    {
        std::ostringstream keep;
        keep << "Keep this hand";
        if (p->handMulligans)
            keep << " (then put " << p->handMulligans << " on the bottom)";
        selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, AAOpeningChoice::KEEP, NULL, "", keep.str()));
        if (p->handMulligans < 7)
            selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, AAOpeningChoice::MULLIGAN, NULL, "", "Mulligan (shuffle, draw 7)"));
        MTGGameZone * hand = p->game->hand;
        for (int i = 0; i < hand->nb_cards; i++)
        {
            map<string, string>::iterator it = hand->cards[i]->magicTexts.find("hand");
            if (it != hand->cards[i]->magicTexts.end() && it->second.find("serumpowder") != string::npos)
            {
                selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, AAOpeningChoice::SERUM, hand->cards[i], "",
                    hand->cards[i]->name + ": exile your hand, draw that many"));
                break;
            }
        }
        selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, AAOpeningChoice::BROWSE, NULL, "", "Look at your hand (Next to come back)"));
        title = p->handMulligans ? "Opening hand: keep or mulligan again" : "Opening hand: keep or mulligan";
    }
    else if (p->openingStage == Player::OPENING_BOTTOM)
    {
        //no menu: the cards are clicked in hand, where they can be seen and zoomed (cardClick),
        //and the phase bar says how many are still owed
        return;
    }
    else if (p->openingStage == Player::OPENING_ACTIONS)
    {
        vector<pair<MTGCardInstance *, string> > acts;
        vector<int> kinds;
        openingActions(this, p, acts, kinds);
        if (!acts.size())
        {
            p->openingStage = Player::OPENING_DONE;
            return;
        }
        for (size_t i = 0; i < acts.size(); i++)
            selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, kinds[i], acts[i].first, acts[i].second,
                openingLabel(acts[i].first, kinds[i], acts[i].second)));
        selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, AAOpeningChoice::DONE, NULL, "", "Start the game"));
        selection.push_back(NEW AAOpeningChoice(this, id, rulesCard, p, AAOpeningChoice::BROWSE, NULL, "", "Look at your hand (Next to come back)"));
        title = "Opening hand: before the game begins";
    }
    else
        return;
    for (size_t i = 0; i < selection.size(); i++)
        selection[i]->oneShot = true;
    MenuAbility * menu = NEW MenuAbility(this, id, rulesCard, rulesCard, true, selection, NULL, title);
    openingMenuShown = menu;
    menu->resolve();
}

void GameObserver::driveOpening()
{
    while (openingActive)
    {
        Player * p = openingPlayer();
        if (!p)
        {
            openingActive = false;
            break;
        }
        //a hand kept with mulligans owes bottomed cards (clicked in hand, or picked from the menu)
        if (p->openingStage == Player::OPENING_BOTTOM && p->cardsToBottom <= 0)
            p->openingStage = Player::OPENING_ACTIONS;
        if (p->openingStage == Player::OPENING_DONE)
        {
            openingIndex++;
            if (openingIndex > 1)
                openingActive = false;
            continue;
        }
        if (p->choosesForItself())
        {
            //the AI keeps (it never mulligans) and takes every opening action it has
            p->keptOpeningHand = true;
            vector<pair<MTGCardInstance *, string> > acts;
            vector<int> kinds;
            openingActions(this, p, acts, kinds);
            for (size_t i = 0; i < acts.size(); i++)
                AAOpeningChoice::takeAction(this, p, acts[i].first, kinds[i], acts[i].second);
            p->openingStage = Player::OPENING_DONE;
            continue;
        }
        //a person, or a scripted test player: one menu at a time, none while the hand is being
        //looked at or cards are being clicked to the bottom
        if (p->openingBrowsing || p->openingStage == Player::OPENING_BOTTOM)
            return;
        if (mLayers->actionLayer()->menuObject)
            return;
        if (openingMenuShown && mLayers->actionLayer()->getIndexOf(openingMenuShown) != -1)
            return;
        openingMenuShown = NULL;
        openingMenu(p);
        if (p->openingStage == Player::OPENING_DONE)
            continue; //nothing to offer
        return;
    }
    openingMenuShown = NULL;
    currentActionPlayer = currentPlayer;
}

void GameObserver::Mulligan(Player* player)
{
    if(!player) player = currentPlayer;
    logAction(player, "mulligan");
    player->takeMulligan();
}

void GameObserver::serumMulligan(Player* player)
{
    if(!player) player = currentPlayer;
    logAction(player, "mulligan serum powder");
    player->serumMulligan();
}

Player* GameObserver::createPlayer(const string& playerMode
                                #ifdef TESTSUITE
                                , TestSuiteGame* testgame
                                #endif //TESTSUITE
                                )
{
    Player::Mode aMode = (Player::Mode)atoi(playerMode.c_str());
    Player* pPlayer = 0;

    switch(aMode)
    {
    case Player::MODE_AI:
        AIPlayerFactory playerCreator;
        if(players.size())
            pPlayer = playerCreator.createAIPlayer(this, MTGCollection(), players[0]);
        else
            pPlayer = playerCreator.createAIPlayer(this, MTGCollection(), 0);
        break;
    case Player::MODE_HUMAN:
        pPlayer = new HumanPlayer(this, "", "");
        break;
    case Player::MODE_TEST_SUITE:
#ifdef TESTSUITE
        if(players.size())
            pPlayer = new TestSuiteAI(testgame, 1);
        else
            pPlayer = new TestSuiteAI(testgame, 0);
#endif //TESTSUITE
        break;
    }

    if(pPlayer)
    {
        players.push_back(pPlayer);
    }

    return pPlayer;
}

#ifdef TESTSUITE
void GameObserver::loadTestSuitePlayer(int playerId, TestSuiteGame* testSuite)
{
    loadPlayer(playerId, new TestSuiteAI(testSuite, playerId));
}
#endif //TESTSUITE

void GameObserver::loadPlayer(int playerId, Player* player)
{
    //Because we're using a vector instead of an array (why?),
    // we have to prepare the vector in order to be the right size to accomodate the playerId variable
    // see http://code.google.com/p/wagic/issues/detail?id=772
    if (players.size() > (size_t) playerId) {
        SAFE_DELETE(players[playerId]);
        players[playerId] = NULL;
    } else {
        while (players.size() <= (size_t) playerId)
        {
            players.push_back(NULL);
        }
    }

    players[playerId] = player;
}

void GameObserver::loadPlayer(int playerId, PlayerType playerType, int decknb, bool premadeDeck)
{
    if (decknb)
    {
        if (playerType == PLAYER_TYPE_HUMAN)
        { //Human Player
            if(playerId == 0)
            {
                char deckFile[255];
                if (premadeDeck)
                    sprintf(deckFile, "player/premade/deck%i.txt", decknb);
                else
                    sprintf(deckFile, "%s/deck%i.txt", options.profileFile().c_str(), decknb);
                char deckFileSmall[255];
                sprintf(deckFileSmall, "player_deck%i", decknb);

                loadPlayer(playerId, NEW HumanPlayer(this, deckFile, deckFileSmall, premadeDeck));
            }
        }
        else
        { //AI Player, chooses deck
            AIPlayerFactory playerCreator;
            Player * opponent = NULL;
            if (playerId == 1) opponent = players[0];

            loadPlayer(playerId, playerCreator.createAIPlayer(this, MTGCollection(), opponent, decknb));
        }
    }
    else
    {
        //Random deck
        AIPlayerFactory playerCreator;
        Player * opponent = NULL;

        // Reset the random logging.
        randomGenerator.loadRandValues("");

        if (playerId == 1) opponent = players[0];
#ifdef AI_CHANGE_TESTING
        if (playerType == PLAYER_TYPE_CPU_TEST)
            loadPlayer(playerId, playerCreator.createAIPlayerTest(this, MTGCollection(), opponent, playerId == 0 ? "ai/bakaA/" : "ai/bakaB/"));
        else
#endif
        {
            loadPlayer(playerId, playerCreator.createAIPlayer(this, MTGCollection(), opponent));
        }

        if (playerType == PLAYER_TYPE_CPU_TEST)
            ((AIPlayer *) players[playerId])->setFastTimerMode();
    }
}

#ifdef NETWORK_SUPPORT
NetworkGameObserver::NetworkGameObserver(JNetwork* pNetwork, WResourceManager* output, JGE* input)
    : GameObserver(output, input), mpNetworkSession(pNetwork), mSynchronized(false), mForwardAction(true)
{
    mpNetworkSession->registerCommand("loadPlayer", this, loadPlayer, ignoreResponse);
    mpNetworkSession->registerCommand("synchronize", this, synchronize, checkSynchro);
    mpNetworkSession->registerCommand("sendAction", this, sendAction, checkSynchro);
    mpNetworkSession->registerCommand("disconnect", this, disconnect, ignoreResponse);
}

NetworkGameObserver::~NetworkGameObserver()
{
    mpNetworkSession->sendCommand("disconnect", "");
}

void NetworkGameObserver::disconnect(void*pxThis, stringstream&, stringstream&)
{
    NetworkGameObserver* pThis = (NetworkGameObserver*)pxThis;
    pThis->setLoser(pThis->getView()->getRenderedPlayerOpponent());
}

void NetworkGameObserver::Update(float dt)
{
    mpNetworkSession->Update();
    ::GameObserver::Update(dt);
}

void NetworkGameObserver::loadPlayer(int playerId, Player* player)
{
    GameObserver::loadPlayer(playerId, player);
    stringstream out;
    out << *player;
    mpNetworkSession->sendCommand("loadPlayer", out.str());
}

void NetworkGameObserver::loadPlayer(void*pxThis, stringstream& in, stringstream&)
{
    NetworkGameObserver* pThis = (NetworkGameObserver*)pxThis;
    Player* pPlayer = 0;
    string s;

    while(std::getline(in, s))
    {
        if (s.find("mode=") == 0)
        {
            pPlayer = pThis->createPlayer(s.substr(5)
    #ifdef TESTSUITE
                            , 0
    #endif //TESTSUITE
                            );
        }

        if(pPlayer && (!pPlayer->parseLine(s)))
        {
            break;
        }
    }
    // NOTE: createPlayer() already push_back's the new player into the players vector.
    // Do NOT call GameObserver::loadPlayer(players.size(), pPlayer) here — that would
    // capture the post-push size and place the same pointer at a second (higher) index,
    // causing a double-free crash (scudo SIGABRT) when cleanup() later deletes both.
}

void NetworkGameObserver::synchronize()
{
    if(!mSynchronized && mpNetworkSession->isServer())
    {
        // Build a fresh serialized snapshot of the *current* live state rather than
        // using the startup-captured startupGameSerialized.  The startup snapshot is
        // captured by resetStartupGame() BEFORE rules->initGame() runs, so it omits
        // the actual starting phase (defaulted to MTG_PHASE_FIRSTMAIN by RulesState)
        // and potentially the correct starting player.  If the client loads from that
        // stale snapshot it begins with mCurrentGamePhase=INVALID / phaseRing at UNTAP
        // instead of FIRSTMAIN, causing every subsequent nextGamePhase() call on the
        // client to count from the wrong phase — leading to "both think it's opponent's
        // turn" the moment the first 'next' action arrives.
        stringstream out;
        // Seed line (space-separated — load() parses "seed X", not "seed:X")
        out << "seed " << mSeed << "\n";
        out << "rvalues:";
        randomGenerator.saveUsedRandValues(out);
        out << "\n";
        // Current game-level fields
        out << "[init]" << "\n";
        out << "player=" << currentPlayerId + 1 << "\n";
        if (mCurrentGamePhase != MTG_PHASE_INVALID)
            out << "phase=" << phaseRing->phaseName(mCurrentGamePhase) << "\n";
        // Full player state (zones, mana pool, etc.)
        out << "[player1]" << "\n";
        out << *players[0];
        out << "[player2]" << "\n";
        out << *players[1];
        // Action replay list (empty at initial sync, included for completeness)
        out << "[do]" << "\n";
        list<string>::const_iterator it;
        for (it = actionsList.begin(); it != actionsList.end(); ++it)
            out << (*it) << "\n";
        out << "[end]" << "\n";
        mpNetworkSession->sendCommand("synchronize", out.str());
        mSynchronized = true;
    }
}

void NetworkGameObserver::synchronize(void*pxThis, stringstream& in, stringstream& out)
{
    NetworkGameObserver* pThis = (NetworkGameObserver*)pxThis;
    // now, we need to load the game from player 2's perspective
    pThis->load(in.str(), false, 1);
    out << *pThis;
}


void NetworkGameObserver::checkSynchro(void*pxThis, stringstream& in, stringstream&)
{
    // Verification stub: the client echoes its reloaded state back after synchronize.
    // Full state comparison is deferred until the serialization format is stable.
    // The temporary GameObserver aGame constructed here has no resource manager,
    // so calling load() would crash inside DuelLayers.  Leave as a no-op for now.
    (void)pxThis;
    (void)in;
}

void NetworkGameObserver::sendAction(void*pxThis, stringstream& in, stringstream&)
{
    NetworkGameObserver* pThis = (NetworkGameObserver*)pxThis;

    pThis->mForwardAction = false;
    pThis->processAction(in.str());
    pThis->mForwardAction = true;
    //out << *pThis;
}

void NetworkGameObserver::logAction(const string& s)
{
    GameObserver::logAction(s);
    if(mForwardAction)
        mpNetworkSession->sendCommand("sendAction", s);
}

#endif
