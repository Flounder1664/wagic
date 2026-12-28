#ifndef _PLAYER_H_
#define _PLAYER_H_

#include "JGE.h"
#include "MTGGameZones.h"
#include "Damage.h"
#include "Targetable.h"

class MTGDeck;
class MTGPlayerCards;
class MTGInPlay;
class ManaPool;

class Player: public Damageable
{
protected:
    ManaPool * manaPool;
    JTexture * mAvatarTex;
    JQuadPtr mAvatar;
    bool loadAvatar(string file, string resName = "playerAvatar");
    bool premade;

public:
    enum Mode
    {
        MODE_TEST_SUITE,
        MODE_HUMAN,
        MODE_AI
    };

    int deckId;
    string mAvatarName;
    Mode playMode;
    bool nomaxhandsize;
    //Ascend: once you control 10+ permanents, you have the city's blessing
    //for the rest of the game -- never resets once true.
    bool cityBlessing;
    //Storied: once you control 3+ artifacts/legendaries/Sagas, you have an
    //enduring story for the rest of the game -- never resets once true.
    bool enduringStory;
    //"That player can't gain life for the rest of the game" (Screaming Nemesis).
    //Set by the cantgainlifeforgame effect; never resets once true.
    bool cantGainLifeForGame;
    //The "Can't Gain Life" marker card has been put in the command zone (so it is shown once).
    bool cantGainLifeMarker;
    MTGPlayerCards * game;
    MTGDeck * mDeck;
    string deckFile;
    string deckFileSmall;
    string deckName;
    string phaseRing;
    int offerInterruptOnPhase;
    int skippingTurn;
    int extraTurn;
    int drawCounter;
    int diceRolledThisTurn; //dice this player rolled this turn ("if you rolled a die this turn": Multi-Headed); cleared at cleanup
    int energyCount;
    //1 if this player's most recent clash was a win, 0 if not (read as "lastclashwon").
    int lastClashWon;
    int experienceCount;
    //DFT "speed": a per-player 0..4 counter. Start your engines! sets it to 1, it rises
    //by one the first time each turn an opponent loses life, and max speed means 4.
    //Modelled here rather than on experienceCount, which 74 cards already use for the
    //real experience mechanic and would collide with.
    int speedCount;
    int yidaroCount;
    int ringTemptations;
    int dungeonCompleted;
    int numOfCommandCast;
    int monarch;
    int initiative;
    int surveilOffset;
    int sacrificedThisTurn; //permanents this player sacrificed this turn (Count Nefaria, Sawblade Skinripper)
    int crimesThisTurn; //crimes this player committed this turn ("if you've committed a crime this turn")
    int scrySurveilThisTurn; //times this player scried or surveilled this turn ("as long as you've scried or surveilled this turn")
    //Per-turn history, reset at the start of each turn in GameObserver and counted from the
    //event queue in GameObserver::receiveEvent. Each is a WParsedInt variable (p.../o...).
    int leftBattlefieldThisTurn; //permanents that left this player's battlefield (disappear)
    int toGraveyardThisTurn;     //permanents put into a graveyard from this player's battlefield (gravestorm)
    int descendedThisTurn;       //permanent cards put into this player's graveyard from anywhere (descend)
    int discardedThisTurn;       //cards this player discarded
    int creaturesEnteredThisTurn;//creatures that entered this player's battlefield
    int manaSpentThisTurn;       //mana this player spent casting spells (expend; WEventExpend fires as it rises)
    void resetTurnHistory();     //zero the six counts above (turn start; the test harness after its setup)
    int devotionOffset;
    int lastShuffleTurn;
    //Number of cards this player exiled via Serum Powder's redraw. The
    //opening-hand rules (Leylines, the Mulligan menu) detect the pre-game
    //window by "graveyard and exile are empty"; Serum Powder legitimately
    //fills exile before the game starts, so those checks compare against
    //this count instead of zero.
    int exiledBySerum;
    //London mulligan: number of times this player has mulliganed. On each
    //mulligan the player redraws a FULL opening hand; when they keep, they
    //put this many cards from hand on the bottom of their library.
    int handMulligans;
    //>0 while the player is choosing which cards to put on the bottom after
    //keeping a mulliganed hand (one click per card). Serialized so save/undo
    //mid-selection is consistent.
    int cardsToBottom;
    //Set when the player commits to keeping a mulliganed hand. Until then,
    //a player who has mulliganed (handMulligans>0) is held in the opening
    //window: they must Mulligan again or Keep Hand (which bottoms cards).
    bool keptOpeningHand;
    //The opening (CR 103.5-103.6, GameObserver::driveOpening): where this player is in it -
    //OPENING_MULLIGAN (keep or mulligan), OPENING_BOTTOM (put cards on the bottom),
    //OPENING_ACTIONS (Leylines, reveals) or OPENING_DONE.
    enum { OPENING_MULLIGAN = 0, OPENING_BOTTOM, OPENING_ACTIONS, OPENING_DONE };
    int openingStage;
    //Cards whose opening action this player has already taken (a revealed Chancellor stays in hand).
    vector<MTGCardInstance *> openingUsed;
    //"Look at your hand": the opening menu is put away so the hand can be browsed and zoomed;
    //Next (userRequestNextGamePhase) brings it back.
    bool openingBrowsing;
    //Move a card from this player's hand to the bottom of their library
    //(London-mulligan bottoming). Mirrors AALibraryBottom's placement.
    void bottomCardFromHand(MTGCardInstance * card);
    int epic;
    int forcefield;
    int dealsdamagebycombat;
    int initLife;
    int raidcount;
    int cycledCount;
    int handmodifier;
    bool testAutoMana; // the test suite pays by hand, unless a test asks for it
    int snowManaG;
    int snowManaR;
    int snowManaB;
    int snowManaU;
    int snowManaW;
    int snowManaC;
    int caveMana; //mana produced by Caves that is still in the pool (Bat Colony)
    int lastCastManaSpent; //mana spent on the last spell this player cast (Opus: Molten-Core Maestro)
    int treasureMana; //mana produced by Treasures that is still in the pool (Jetmir's Fixer, Smaug)
    int artifactMana; //mana produced by artifacts that is still in the pool (Coin of Mastery)
    string lastChosenName;
    vector<string> prowledTypes;
    Player(GameObserver *observer, string deckFile, string deckFileSmall, MTGDeck * deck = NULL);
    virtual ~Player();
    virtual void setObserver(GameObserver*g);
    virtual void End();
    virtual int displayStack()
    {
        return 1;
    }
    const string getDisplayName() const;

    int afterDamage();

    // Added source of life gain/loss in order to check later a possible exception.
    int gainLife(int value, MTGCardInstance* source);
    int loseLife(int value, MTGCardInstance* source);
    int gainOrLoseLife(int value, MTGCardInstance* source);
    int lifeLossMultiplier();

    bool isPoisoned() {return (poisonCount > 0);}
    int poisoned();
    int damaged();
    int prevented();
    void unTapPhase();
    MTGInPlay * inPlay();
    ManaPool * getManaPool();
    void takeMulligan();
    void serumMulligan();
    bool hasPossibleAttackers();
    bool noPossibleAttackers();
    bool DeadLifeState(bool check = false);
    ManaCost * doesntEmpty;
    ManaCost * poolDoesntEmpty;
    ManaCost * combatMana; //mana that lasts until end of combat (firebending) - kept while the phase is still combat
    ManaCost * AuraIncreased;
    ManaCost * AuraReduced;
    void cleanupPhase();
    virtual int Act(float)
    {
        return 0;
    }

    virtual int isAI()
    {
        return 0;
    }

    //True when no one clicks for this player and the AI makes its picks: a real computer
    //opponent. A scripted test-suite player answers isAI() too, but its [DO] clicks pick.
    virtual bool choosesForItself()
    {
        return isAI() && playMode != MODE_TEST_SUITE;
    }

    //"Choose a creature type" as a short menu - the types on this player's cards and the
    //opponent's visible ones first, then one entry per first letter - instead of one list of every
    //type. Only a person gets it: the AI and scripted tests answer the flat list by index.
    virtual bool wantsGroupedTypeMenu()
    {
        return !isAI();
    }

    bool isHuman()
    {
        return (playMode == MODE_HUMAN);
    }

    Player * opponent();
    int getId();
    JQuadPtr getIcon();

    virtual int receiveEvent(WEvent *)
    {
        return 0;
    }

    virtual void Render()
    {
    }

    /**
    ** Returns the path to the stats file of currently selected deck. 
    */
    std::string GetCurrentDeckStatsFile();
    virtual bool parseLine(const string& s);
    friend ostream& operator<<(ostream&, const Player&);
    friend istream& operator>>(istream&, Player&);
    bool operator<(Player& aPlayer);
    bool isDead();
};

class HumanPlayer: public Player
{
public:
    HumanPlayer(GameObserver *observer, string deckFile, string deckFileSmall, bool premade = false, MTGDeck * deck = NULL);
    void End();
    friend ostream& operator<<(ostream&, const HumanPlayer&);
};

#endif
