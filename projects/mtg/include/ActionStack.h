/*
*  Wagic, The Homebrew ?! is licensed under the BSD license
*  See LICENSE in the Folder's root
*  http://wololo.net/wagic/
*/

#ifndef _SPELLSTACK_H_
#define _SPELLSTACK_H_

#define MAX_SPELL_TARGETS 10


#define ACTION_SPELL 10
#define ACTION_DAMAGE 11
#define ACTION_DAMAGES 12
#define ACTION_NEXTGAMEPHASE 13
#define ACTION_DRAW 14
#define ACTION_PUTINGRAVEYARD 15
#define ACTION_ABILITY 16

#define NOT_RESOLVED -2
#define RESOLVED_OK 1
#define RESOLVED_NOK -1

#include "PlayGuiObject.h"
#include "GuiLayers.h"
#include "TargetsList.h"
#include "Targetable.h"

#include "WResource_Fwd.h"

class GuiLayer;
class PlayGuiObject;
class MTGCardInstance;
class GameObserver;
class Player;
class Damageable;
class MTGAbility;
class Targetable;
class DamageStack;
class ManaCost;
class TargetChooser;
class CardSelector;

class Interruptible: public PlayGuiObject, public Targetable
{
public:
    int state, display;
    MTGCardInstance * source;
    virtual void Entering()
    {
        mHasFocus = true;
    }
    
    virtual bool Leaving(JButton)
    {
        mHasFocus = false;
        return true;
    }

    virtual bool ButtonPressed()
    {
        return true;
    }

    virtual int resolve()
    {
        return 0;
    }
    
    virtual void Render()
    {
    }
    
    Interruptible(GameObserver* observer, int inID = 0, bool hasFocus = false)
        : PlayGuiObject(40, 0.0f, 0.0f, inID, hasFocus), Targetable(observer), state(NOT_RESOLVED), display(0), source(NULL)
    {
    }
    
    virtual const string getDisplayName() const;
    virtual MTGCardInstance * card() const { return NULL; } //the card to read
    void Render(MTGCardInstance * source, JQuad * targetQuad, string alt1, string alt2, string action, int aType = 0, vector<JQuadPtr> targetIcons = vector<JQuadPtr>());
    
    virtual int receiveEvent(WEvent *)
    {
        return 0;
    }

#if defined (WIN32) || defined (LINUX) || defined (IOS)
    virtual void Dump();
#endif

protected:
    float GetVerticalTextOffset() const;
};

class NextGamePhase: public Interruptible
{
public:
    bool answered; //a spell or an ability came before the phase could end
    int resolve();
    bool extraDamagePhase();
    void Render();
    virtual ostream& toString(ostream& out) const;
    virtual const string getDisplayName() const;
    NextGamePhase(GameObserver* observer, int id);
};

class Spell: public Interruptible
{
protected:

public:
    MTGGameZone * from;
    TargetChooser * tc;
    ManaCost * cost;
    int payResult;
    int computeX(MTGCardInstance * card);
    Spell(GameObserver* observer, MTGCardInstance* _source);
    Spell(GameObserver* observer, int id, MTGCardInstance* _source, TargetChooser *_tc, ManaCost * _cost, int payResult);
    ~Spell();
    int resolve();
    void Render();
    bool FullfilledAlternateCost(const int &costType);
    MTGCardInstance * card() const { return source; }
    const string getDisplayName() const;
    virtual ostream& toString(ostream& out) const;
    MTGCardInstance * getNextCardTarget(MTGCardInstance * previous = 0);
    Player * getNextPlayerTarget(Player * previous = 0);
    Damageable * getNextDamageableTarget(Damageable * previous = 0);
    Interruptible * getNextInterruptible(Interruptible * previous, int type);
    Spell * getNextSpellTarget(Spell * previous = 0);
    Damage * getNextDamageTarget(Damage * previous = 0);
    Targetable * getNextTarget(Targetable * previous = 0);
    int getNbTargets();
};

class StackAbility: public Interruptible
{
public:
    MTGAbility * ability;
    int amount; //"that much" of a trigger: two lifelinkers hit together, and each trigger has its own
    int dealing; //the combat damage (GameObserver::dealing) it triggered on
    MTGCardInstance * card() const;
    vector<Targetable *> targets; //each use has its own: the ability itself knows only the last ones (Goblin Bombardment, twice)
    int resolve();
    void Render();
    virtual ostream& toString(ostream& out) const;
    virtual const string getDisplayName() const;
    StackAbility(GameObserver* observer, int id, MTGAbility * _ability);
};

class PutInGraveyard: public Interruptible {
public:
    MTGCardInstance * card;
    int removeFromGame;
    int resolve();
    void Render();
    virtual ostream& toString(ostream& out) const;
    PutInGraveyard(GameObserver* observer, int id, MTGCardInstance * _card);
};


class DrawAction: public Interruptible
{
public:
    int nbcards;
    Player * player;
    int resolve();
    void Render();
    virtual ostream& toString(ostream& out) const;
    DrawAction(GameObserver* observer, int id, Player *  _player, int _nbcards);
};

class ATutorialMessage;
class LifeAction: public Interruptible
{
public:
    int amount;
    Damageable * target;
    int resolve();
    void Render();
    virtual ostream& toString(ostream& out) const;
    LifeAction(GameObserver* observer, int id, Damageable * _target, int amount);
};

class ActionStack :public GuiLayer
{
public:
    enum ActionStackMode{
        ACTIONSTACK_STANDARD = 0,
        ACTIONSTACK_TARGET = 1
    };

    typedef enum
    {
        NOT_DECIDED = 0,
        INTERRUPT = -1,
        DONT_INTERRUPT = 1,
        DONT_INTERRUPT_ALL = 2
    } InterruptDecision;

    typedef enum
    {
        PUT_IN_GRAVEARD,
        PUT_IN_HAND,
        PUT_IN_LIBRARY_TOP,
        PUT_IN_EXILE,
        PUT_IN_LIBRARY_BOTTOM,
        PUT_IN_LIBRARY_SECOND,
        PUT_IN_EXILE_IMPRINT
    } FizzleMode;

protected:
    InterruptDecision interruptDecision[2];
    float timer;
    int currentState;
    ActionStackMode mode;
    int checked;
    ATutorialMessage* currentTutorial;
    int interruptBtnXOffset, noBtnXOffset, noToAllBtnXOffset, interruptDialogWidth;
    int mUnasked; //a card of the opponent that nobody was asked about: it is shown for a moment
    float mUnaskedTime;
    float mPanelX, mPanelY;
    vector<Interruptible *> mRows; //what is listed in the panel, the newest first
    int mFirstRow; //of those that have room
    bool mIsOpen; //all of them are seen, and not only the name of the newest
    enum { kMostRows = 5 };

    bool isAskedHere();
    bool isOnOwnHand();
    void showUnasked(MTGCardInstance * card);
    void renderUnasked();
    void renderChoices(float y, bool withCard);
    void renderPanel(const string& title, JButton button, const string& hint, float height);
    void renderRows(Interruptible * chosen);
    float rowY(int row) const;
    CardSelector * selector();
    JButton handleInterruptRequest( JButton inputKey, int& x, int& y );

public:
    static const float kPanelWidth;

    void listWaiting(vector<PlayGuiObject*>& waiting); //the spells and abilities somebody is asked about
    void arrange(); //where they are on the screen
    bool isChoosing() const { return mode == ACTIONSTACK_TARGET && modal; } //a spell on the stack is chosen as the target
    float panelRight(); //the right edge of the panel with the question, 0 without one
    void readOn(); //the player still reads: the time to answer starts again

    Player * lastActionController;
    int setIsInterrupting(Player * player, bool log = true);
    int count( int type = 0 , int state = 0 , int display = -1);
    Interruptible * getActionElementFromCard(MTGCardInstance * card);
    Interruptible * getWaitingAbilityOf(MTGCardInstance * card); //the latest one
    Interruptible * getPrevious(Interruptible * next, int type = 0, int state = 0 , int display = -1);
    int getPreviousIndex(Interruptible * next, int type = 0, int state = 0 , int display = -1);
    Interruptible * getNext(Interruptible * previous, int type = 0, int state = 0 , int display = -1);
    int getNextIndex(Interruptible * previous, int type = 0, int state = 0 , int display = -1);
    void Fizzle(Interruptible * action, MTGCardInstance* fizzler = NULL, FizzleMode fizzleMode = PUT_IN_GRAVEARD);
    Interruptible * getAt(int id);
    void cancelInterruptOffer(InterruptDecision cancelMode = DONT_INTERRUPT, bool log = true);
    void endOfInterruption(bool log = true);
    void endOfQuestion(Player * player);
    Interruptible * getLatest(int state);
    Player * askIfWishesToInterrupt;
    int garbageCollect();
    //Two permanents can set each other off for ever (Sanguine Bond and Exquisite Blood, when the opponent can't lose): the duel stood
    //still and the stack grew until there was no memory. After this many abilities in one phase, no more are triggered in it.
    enum { MOST_IN_PHASE = 400 };
    int abilitiesInPhase;
    int addAction(Interruptible * interruptible);
    //A spell or ability just put on the stack: if it targets an opponent, anything an opponent
    //controls, or a card in an opponent's graveyard, its controller commits a crime (WEventCrime).
    void checkCrime(Interruptible * action);
    //"Copy target activated or triggered ability you control" / "copy that ability": put a copy of the
    //nearest unresolved ability on the stack below the one now resolving, controlled by `you`.
    //kind: 0 any, 1 activated, 2 triggered. sourceTc (may be NULL) filters the ability's source card.
    //The copy keeps the original's targets (choosing new ones is optional in the rules). Returns copies made.
    int copyStackAbility(Player * you, int kind, TargetChooser * sourceTc, int times);
    //The nearest unresolved ability below the resolving one (controller == who unless who is NULL).
    StackAbility * findStackAbility(Player * who, int kind, TargetChooser * sourceTc);
    //Does `who` control an untapped permanent with a "copy target triggered ability" (duplicateability of
    //kind triggered or any)? Only then do their own triggers stop for a response (Strionic Resonator).
    bool hasReadyTriggerCopier(Player * who);
    //"Counter target activated or triggered ability": the nearest one, any controller. destroySource:
    //"... and destroy that permanent" (Green Slime, Ouphe Vandals). Returns the countered ability's source.
    MTGCardInstance * counterStackAbility(int kind, TargetChooser * sourceTc, bool destroySource);
    Interruptible * resolvingAction; //the stack object whose resolve() is running, if any
    //"Change the target of target spell or ability" (AARedirectStack): the nearest unresolved spell
    //(kind 0 only) or ability (kind 1: activated only, kind 2: any ability) that has a target - exactly one when
    //singleTarget - and, given newTarget, could target it instead.
    Interruptible * findRetargetable(int kind, Targetable * newTarget, bool singleTarget);
    //The TargetChooser holding a spell's or a stack ability's chosen targets.
    static TargetChooser * targetsOf(Interruptible * item);
    //after a change of the targets that targetsOf gave: an ability on the stack keeps its own list (StackAbility::targets)
    static void keepTargets(Interruptible * item);
    bool isUnresolved(Interruptible * item);
    bool copyingAbility;             //a copy is being put on the stack: it is not cast or activated, so no crime
    Spell * addSpell(MTGCardInstance* card, TargetChooser * tc, ManaCost * mana, int payResult, int storm, bool forcedinterrupt = false);
    int AddNextGamePhase();
    int AddNextCombatStep();
    int addPutInGraveyard(MTGCardInstance * card);
    int addDraw(Player * player, int nbcards = 1);
    int addLife(Damageable * _target,int amount = 0);
    int addDamage(MTGCardInstance * _source, Damageable * target, int _damage);
    int addAbility(MTGAbility * ability);
    void Update(float dt);
    bool CheckUserInput(JButton key);
    virtual void Render();
    ActionStack(GameObserver* game);
    int resolve();
    int resolveInner();
    int resolveDepth; //resolve() can re-enter (a trigger resolving immediately inside another resolution)
    int has(Interruptible * action);
    int has(MTGAbility * ability);
    void addToAmount(MTGCardInstance * source, int more); //"is dealt damage" by several at once triggers once, with the sum
    void activePlayerFirst(size_t from); //what came on the stack at the same time: the active player's first, so that it is done last
    bool onlyPlayersActions(); //only spells, abilities and the end of a phase wait: no damage that is just being dealt
    int receiveEventPlus(WEvent * event);
#if defined (WIN32) || defined (LINUX) || defined (IOS)
    void Dump();
#endif
    void setCurrentTutorial(ATutorialMessage* message) {currentTutorial = message;};
    ATutorialMessage* getCurrentTutorial() {return currentTutorial;};
    bool isCalm() {return interruptDecision[0] == NOT_DECIDED && interruptDecision[1] == NOT_DECIDED;};

    //Simultaneous triggered abilities (CR 603.3b, APNAP CR 101.4). Every triggered ability put on the
    //stack since a player last got priority is one batch. Before anyone gets priority, the batch is
    //re-stacked: the active player's triggers below, the other player's on top (they resolve first),
    //each player's in the order they triggered. Then a human who controls two or more different
    //triggers in it picks which resolves first ("Keep this order" is the first entry).
    enum
    {
        TRIGGER_ORDER_OPTION = -1, //a real game: follow Options::ORDER_TRIGGERS
        TRIGGER_ORDER_OFF = 0,     //no re-stacking at all (the test suite, unless a test asks)
        TRIGGER_ORDER_ASK = 1,     //APNAP, then the order menu
        TRIGGER_ORDER_AUTO = 2     //APNAP only
    };
    int triggerOrderMode;
    //A human-readable "<Card>: <effect>" for a triggered ability, never primitive syntax. The short
    //form (about 40 characters) is what the menu shows; the long form is the card's own words, used
    //when two different triggers in one menu would read the same short.
    static string triggerOrderLabel(MTGAbility * ability, bool shortForm = true);
    void triggerOrderPicked(int choice);
    bool isOrderingTriggers() { return orderingTriggers; }
    //"Look at the board": the order menu is put away (nothing resolves, nothing is played) until Next.
    bool isBrowsingTriggerOrder() { return orderingTriggers && orderBrowsing; }
    void stopBrowsingTriggerOrder();
protected:
    vector<Interruptible *> triggerBatch;
    vector<Interruptible *> orderPending; //the asking player's triggers still to order, first-to-resolve first
    vector<Interruptible *> orderFixed;   //already picked, first-to-resolve first
    //The open menu's entries: triggers with the same label (copies, or one card's sentence split into
    //several engine triggers) are one entry and move together. Order of first appearance.
    vector< vector<Interruptible *> > orderGroups;
    int orderPicks;
    bool orderingTriggers;
    bool orderBrowsing;  //"Look at the board" chosen; Next ends it
    bool orderReopen;    //Next pressed: Update puts the same menu back
    MTGAbility * orderMenu; //the open ATriggerOrderMenu (compared only, never dereferenced)
    Player * orderingPlayer;
    Player * orderPreviousInterrupter;
    int effectiveTriggerOrderMode();
    void finalizeTriggerBatch();
    bool orderNeedsMenu();
    void openTriggerOrderMenu();
    void finishTriggerOrder();
};

#endif
