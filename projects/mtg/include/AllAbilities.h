#ifndef _CARDS_H_
#define _CARDS_H_

#include "DebugRoutines.h" 
#include "MTGAbility.h"
#include "ManaCost.h"
#include "CardDescriptor.h"
#include "AIPlayer.h"
#include "CardDisplay.h"
#include "Subtypes.h"
#include "CardGui.h"
#include "Token.h"
#include "Counters.h"
#include "WEvent.h"
#include "GuiStatic.h"
#include "GameObserver.h"
#include "Subtypes.h"
#include "ThisDescriptor.h"
#include <JGui.h>
#include <hge/hgeparticle.h>
#include "IconButton.h"
#include "ExtraCost.h"
#include "WParsedInt.h"
#include "CardRefs.h"

#include <map>
using std::map;

inline void forgetIn(vector<MTGAbility *> & given, const std::set<ActionElement *> & gone)
{
    for (size_t i = given.size(); i-- > 0;)
        if (gone.count(given[i]))
            given.erase(given.begin() + i);
}

//the entries of a list "card -> ability it was given" whose ability is about to be deleted
inline void forgetIn(map<Damageable *, MTGAbility *> & given, const std::set<ActionElement *> & gone)
{
    for (map<Damageable *, MTGAbility *>::iterator it = given.begin(); it != given.end();)
    {
        if (gone.count(it->second))
            given.erase(it++);
        else
            ++it;
    }
}

//
// Misc classes
//
class MTGEventText: public MTGAbility
{
public:
    int textAlpha;
    string text;
    float holdTime; //seconds shown at full size before the fade-out (a long message, e.g. several dice)
    void Update(float dt);
    void Render();
    MTGEventText(GameObserver* observer, int _id,MTGCardInstance * card, string text, float holdTime = 0);
    virtual MTGEventText * clone() const;
};

class MTGRevealingCards : public MTGAbility, public CardDisplay
{
public:
    vector<CardView*> cards;
    Player * playerForZone;
    MTGGameZone * RevealZone;
    MTGGameZone * RevealFromZone;
    string revealCertainTypes;
    string revealUntil;

    CardDisplay * revealDisplay;
    vector<CardDisplay*>trashDisplays;//used for repeat
    int nbCard;
    string abilityString;
    string number;
    string abilityOne;
    string abilityTwo;
    string afterReveal;
    bool afterEffectActivated;
    MTGAbility * abilityToCast;
    MTGAbility * abilityFirst;
    MTGAbility * abilitySecond;
    MTGAbility * abilityAfter;
    vector<MTGAbility*>abilities;
    bool repeat;//only the first ability can be repeated, and it must be targeted.
    bool initCD;

    void Update(float dt);
    int testDestroy();
    int toResolve();
    void aiTakeFirstOption();
    void CardViewBackup(MTGCardInstance * backup);
    void Render();
    bool CheckUserInput(JButton key);
    bool choicesDone(); //no question of this window is waiting, and none will come
    bool isLeftOpen(); //its last question was cancelled: cards are left, and nothing would ever close it
    MTGAbility * contructAbility(string abilityToMake = "");
    MTGRevealingCards(GameObserver* observer, int _id, MTGCardInstance * card, string text, Player * whose = NULL);
    virtual MTGRevealingCards * clone() const;
    virtual void reach(CardRefs & refs);
    ~MTGRevealingCards();
    int receiveEvent(WEvent*);
};

class RevealDisplay : public CardDisplay
{
public:
    RevealDisplay(int id, GameObserver* game, int x, int y, JGuiListener * listener = NULL, TargetChooser * tc = NULL,
        int nb_displayed_items = 7);
    void AddCard(MTGCardInstance * _card);
    bool CheckUserInput(JButton key);
};

class GenericRevealAbility : public ActivatedAbility
{
public:
    string howMany;
    MTGRevealingCards * ability;
    string named;
    GenericRevealAbility(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, string _howMany);
    int resolve();
    const string getMenuText();
    GenericRevealAbility * clone() const;
    ~GenericRevealAbility();

};

class MTGScryCards : public MTGAbility, public CardDisplay
{
public:
    vector<CardView*> cards;
    MTGGameZone * RevealZone;
    MTGGameZone * RevealFromZone;

    CardDisplay * revealDisplay;
    vector<CardDisplay*>trashDisplays;//used for repeat
    int nbCard;
    bool delayed;
    bool dontRevealAfter;
    bool ignoreInput;
    bool delayedDone;
    int revealTopAmount;
    string delayedAbilityString;
    string abilityString;
    string number;
    string abilityOne;
    string abilityTwo;
    MTGAbility * abilityToCast;
    MTGAbility * abilityFirst;
    MTGAbility * abilitySecond;
    vector<MTGAbility*>abilities;
    bool initCD;
    void Update(float dt);
    int testDestroy();
    void initDisplay(int value = 0);
    int toResolve();
    void Render();
    bool CheckUserInput(JButton key);
    MTGAbility * contructAbility(string abilityToMake = "");
    MTGScryCards(GameObserver* observer, int _id, MTGCardInstance * card, string text);
    virtual MTGScryCards * clone() const;
    virtual void reach(CardRefs & refs);
    ~MTGScryCards();
    int receiveEvent(WEvent*);
};

class GenericScryAbility : public ActivatedAbility
{
public:
    string howMany;
    MTGScryCards * ability;
    GenericScryAbility(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, string _howMany);
    int resolve();
    const string getMenuText();
    GenericScryAbility * clone() const;
    ~GenericScryAbility();

};

//
//Triggers
//

// Triggers When a card gets added to a zone (@movedTo)
class TrCardAddedToZone: public Trigger
{
public:
    TargetZoneChooser * toTcZone, *fromTcZone;
    TargetChooser * toTcCard, *fromTcCard;
    bool sourceUntapped;
    bool isSuspended;
    bool limitOnceATurn;
    bool orCopied; //"whenever you cast or copy an instant or sorcery spell"
    TrCardAddedToZone(GameObserver* observer, int id, MTGCardInstance * source, TargetZoneChooser * toTcZone, TargetChooser * toTcCard,
            TargetZoneChooser * fromTcZone = NULL, TargetChooser * fromTcCard = NULL, bool once = false, bool sourceUntapped = false, bool isSuspended = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once), toTcZone(toTcZone), fromTcZone(fromTcZone), toTcCard(toTcCard), fromTcCard(fromTcCard), sourceUntapped(sourceUntapped), isSuspended(isSuspended), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
        orCopied = false;
    };


    int triggerOnEventImpl(WEvent * event)
    {
        if (orCopied)
            if (WEventSpellCopied * c = dynamic_cast<WEventSpellCopied*> (event))
            {
                if (limitOnceATurn && triggeredTurn == game->turn)
                    return 0;
                if (!toTcZone->targetsZone(c->card->controller()->game->stack) || !toTcCard->canTarget(c->card))
                    return 0;
                triggeredTurn = game->turn;
                return 1;
            }
        WEventZoneChange * e = dynamic_cast<WEventZoneChange*> (event);
        if (!e) return 0;
        //An augment card combining with a host, or following it out of play, is not a creature
        //entering or dying: only the combined creature moves (Unstable). The moved copy has its
        //real types again by the time this runs, so look at the instance it was made from.
        if (e->card && e->card->previous && e->card->previous->mutation && e->card->previous->has(Constants::AUGMENT))
            return 0;
        if(sourceUntapped && source->isTapped() == 1)
            return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if(isSuspended && !source->suspended)
            return 0;
        if (!toTcZone->targetsZone(e->to)) return 0;
        if (!toTcCard->canTarget(e->card)) return 0;
        if (fromTcZone && !fromTcZone->targetsZone(e->from)) return 0;
        if (fromTcCard && !fromTcCard->canTarget(e->card->previous)) return 0;

        //Battlefield is a special case. We usually don't want to trigger when a card comes from battlefield to battlefield
        // http://code.google.com/p/wagic/issues/detail?id=179
        if ((e->from == game->players[0]->game->battlefield || e->from == game->players[1]->game->battlefield) 
            && (e->to == game->players[0]->game->battlefield || e->to == game->players[1]->game->battlefield))
        {
            return 0;
        }
        //Creatures entering the battlefield don't cause abilities to trigger (e.g. "Hushbringer"). 
		//NOT WORKING
        if (e->card->isCreature() && (game->players[0]->game->battlefield->hasAbility(Constants::NOENTERTRG) || game->players[1]->game->battlefield->hasAbility(Constants::NOENTERTRG)) 
            && (e->to == game->players[0]->game->battlefield || e->to == game->players[1]->game->battlefield))
        {
            return 0;
        }
        //Creatures dying don't cause abilities to trigger (e.g. "Hushbringer").
        if (e->card->isCreature() && (game->players[0]->game->battlefield->hasAbility(Constants::NODIETRG) || game->players[1]->game->battlefield->hasAbility(Constants::NODIETRG)) 
            && (e->from == game->players[0]->game->battlefield || e->from == game->players[1]->game->battlefield)
            && (e->to == game->players[0]->game->graveyard || e->to == game->players[1]->game->graveyard))
        {
            return 0;
        }
        triggeredTurn = game->turn;
        return 1;
    }

    ~TrCardAddedToZone()
    {
        SAFE_DELETE(toTcZone);
        SAFE_DELETE(toTcCard);
        SAFE_DELETE(fromTcZone);
        SAFE_DELETE(fromTcCard);
    }

    TrCardAddedToZone * clone() const
    {
        TrCardAddedToZone * t = NEW TrCardAddedToZone(*this);
        t->toTcZone = toTcZone ? toTcZone->clone() : NULL;
        t->toTcCard = toTcCard ? toTcCard->clone() : NULL;
        t->fromTcZone = fromTcZone ? fromTcZone->clone() : NULL;
        t->fromTcCard = fromTcCard ? fromTcCard->clone() : NULL;
        return t;
    }
};

class TrCardTapped: public Trigger
{
public:
    bool tap;
    bool limitOnceATurn;
    TrCardTapped(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool tap = true, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), tap(tap), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardTap * e = dynamic_cast<WEventCardTap *> (event);
        if (!e) return 0;
        if (e->noTrigger)
            return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (e->before == e->after) return 0;
        if (e->after != tap) return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardTapped * clone() const
    {
        return NEW TrCardTapped(*this);
    }
};

class TrCardRegenerated: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardRegenerated(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardRegenerated * e = dynamic_cast<WEventCardRegenerated *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardRegenerated * clone() const
    {
        return NEW TrCardRegenerated(*this);
    }
};

class TrCardTappedformana: public Trigger
{
public:
    bool tap;
    bool limitOnceATurn;
    TrCardTappedformana(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool tap = true, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), tap(tap), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardTappedForMana * e = dynamic_cast<WEventCardTappedForMana *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (e->before == e->after) return 0;
        if (e->after != tap) return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardTappedformana * clone() const
    {
        return NEW TrCardTappedformana(*this);
    }
};

class TrCardManaproduced: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardManaproduced(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardManaProduced * e = dynamic_cast<WEventCardManaProduced *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardManaproduced * clone() const
    {
        return NEW TrCardManaproduced(*this);
    }
};

class TrCardPhasesIn: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardPhasesIn(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardPhasesIn * e = dynamic_cast<WEventCardPhasesIn *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardPhasesIn * clone() const
    {
        return NEW TrCardPhasesIn(*this);
    }
};

class TrCardFaceUp: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardFaceUp(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardFaceUp * e = dynamic_cast<WEventCardFaceUp *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardFaceUp * clone() const
    {
        return NEW TrCardFaceUp(*this);
    }
};

class TrCardTransformed: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardTransformed(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardTransforms * e = dynamic_cast<WEventCardTransforms *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardTransformed * clone() const
    {
        return NEW TrCardTransformed(*this);
    }
};

class TrCardExerted: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardExerted(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardExerted * e = dynamic_cast<WEventCardExerted *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardExerted * clone() const
    {
        return NEW TrCardExerted(*this);
    }
};

class TrCombatTrigger: public Trigger
{
public:
    TargetChooser * fromTc;//from(card)
    bool limitOnceATurn;//can activate one time per turn
    bool sourceUntapped;
    bool opponentPoisoned;
    //trigger types
    bool attackingTrigger;
    bool attackedAloneTrigger;
    bool notBlockedTrigger;
    bool attackBlockedTrigger;
    bool blockingTrigger;
    TrCombatTrigger(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc,TargetChooser * fromTc = NULL,
    bool once = false, bool limitOnceATurn = false, bool sourceUntapped = false, bool opponentPoisoned = false,
    bool attackingTrigger = false, bool attackedAloneTrigger = false, bool notBlockedTrigger = false, bool attackBlockedTrigger = false, bool blockingTrigger = false) :
    Trigger(observer, id, source, once, tc), fromTc(fromTc), limitOnceATurn(limitOnceATurn), sourceUntapped(sourceUntapped), opponentPoisoned(opponentPoisoned),
    attackingTrigger(attackingTrigger), attackedAloneTrigger(attackedAloneTrigger), notBlockedTrigger(notBlockedTrigger),
    attackBlockedTrigger(attackBlockedTrigger), blockingTrigger(blockingTrigger)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        //general restrictions
        if (opponentPoisoned && !source->controller()->opponent()->isPoisoned())
            return 0;
        if (sourceUntapped  && source->isTapped() == 1)
            return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        //the follow cases are not "else'd" on purpose, triggers which are conjoined such as
        //"whenever this card attacks, or attacks and is not blocked, are supposed to gernerally
        //trigger only once MTG rule 509.a-d, from either/or..not else'ing the statements and
        //listing them in order allows just that, a return on an event before hitting the 
        //next trigger condiational.
        //when triggers are not conjoined you can simply add another combat trigger to the card as normal.
        //an attacking creature can not also be a blocking creature.
        WEventCardAttacked * attacked = dynamic_cast<WEventCardAttacked *> (event);
        //event when a card was declared an attacker.
        if (attacked && attackingTrigger && !attacked->card->didblocked)
        {
            if (!attacked->card->didattacked) 
                return 0;
            if (!tc->canTarget(attacked->card)) 
                return 0;
            return returnResult();
        }
        WEventCardAttackedAlone * attackedAlone = dynamic_cast<WEventCardAttackedAlone *> (event);
        //event when a card was declared an attacker, and attacked alone.
        if (attackedAlone && attackedAloneTrigger && !attackedAlone->card->didblocked)
        {
            if (!attackedAlone->card->didattacked) 
                return 0;
            if (!tc->canTarget(attackedAlone->card)) 
                return 0;
            return returnResult();
        }
        WEventCardBlocked * blocked = dynamic_cast<WEventCardBlocked *> (event);
        //event when a card was declared a blocker.
        if (blocked && blockingTrigger && !blocked->card->didattacked)
        {
            if(!blocked->card->didblocked)
                return 0;
            if (fromTc && !fromTc->canTarget(blocked->opponent)) 
                return 0;
            if (!tc->canTarget(blocked->card)) 
                return 0;
            return returnResult();
        }
        WEventCardAttackedNotBlocked * notblocked = dynamic_cast<WEventCardAttackedNotBlocked *> (event);
        //event when a card was declared an attacker, but the attack was not blocked.
        if (notblocked && notBlockedTrigger && !notblocked->card->didblocked)
        {
            if (!notblocked->card->didattacked) 
                return 0;
            if (notblocked->card->isBlocked()) 
                return 0;
            if (!tc->canTarget(notblocked->card))
                return 0;
            return returnResult();
        }
        WEventCardAttackedBlocked * attackblocked = dynamic_cast<WEventCardAttackedBlocked *> (event);
        //event when a card was declared an attacker, then it became "blocked".
        if (attackblocked && attackBlockedTrigger && !attackblocked->card->didblocked)
        {
            if (!attackblocked->card->didattacked) 
                return 0;
            if (!attackblocked->card->isBlocked()) 
                return 0;
            if (fromTc && !fromTc->canTarget(attackblocked->opponent)) 
                return 0;
            if (!tc->canTarget(attackblocked->card)) 
                return 0;
            return returnResult();
        }
        //default return is 0 || not triggered.
        return 0;
    }
    
    int returnResult()
    {
        triggeredTurn = game->turn;
        return 1;
    }
    
    ~TrCombatTrigger()
    {
        SAFE_DELETE(fromTc);
    }

    TrCombatTrigger * clone() const
    {
        TrCombatTrigger * a = NEW TrCombatTrigger(*this);
        a->fromTc = fromTc ? fromTc->clone() : NULL;
        return a;
    }
};

class TrplayerPoisoned: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    int plus;
    bool duplicate;
    bool half;
    TrplayerPoisoned(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, int plus = 0, bool duplicate = false, bool half = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent), plus(plus), duplicate(duplicate), half(half)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerPoisoned * e = dynamic_cast<WEventplayerPoisoned *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        if(plus > 0)
            e->player->poisonCount++;
        if(duplicate)
            e->player->poisonCount = e->player->poisonCount + e->nb_count;
        if(half){
            int amount = e->nb_count;
            if (amount % 2 == 1)
                amount++;
            amount = amount / 2;
            e->player->poisonCount = e->player->poisonCount - amount;
        }
        e->player->thatmuch = e->nb_count;
        this->source->thatmuch = e->nb_count;
        return 1;
    }

    TrplayerPoisoned * clone() const
    {
        return NEW TrplayerPoisoned(*this);
    }
};

class TrplayerEnergized: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    int plus;
    bool duplicate;
    bool half;
    TrplayerEnergized(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, int plus = 0, bool duplicate = false, bool half = false) :
        Trigger(observer, id, source, once, tc),thiscontroller(thiscontroller), thisopponent(thisopponent), plus(plus), duplicate(duplicate), half(half)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerEnergized * e = dynamic_cast<WEventplayerEnergized *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        if(plus > 0)
            e->player->energyCount++;
        if(duplicate)
            e->player->energyCount = e->player->energyCount + e->nb_count;
        if(half){
            int amount = e->nb_count;
            if (amount % 2 == 1)
                amount++;
            amount = amount / 2;
            e->player->energyCount = e->player->energyCount - amount;
        }
        e->player->thatmuch = e->nb_count;
        this->source->thatmuch = e->nb_count;
        return 1;
    }

    TrplayerEnergized * clone() const
    {
        return NEW TrplayerEnergized(*this);
    }
};

class TrplayerExperienced: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    int plus;
    bool duplicate;
    bool half;
    TrplayerExperienced(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, int plus = 0, bool duplicate = false, bool half = false) :
        Trigger(observer, id, source, once, tc),thiscontroller(thiscontroller), thisopponent(thisopponent), plus(plus), duplicate(duplicate), half(half)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerExperienced * e = dynamic_cast<WEventplayerExperienced *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        if(plus > 0)
            e->player->experienceCount++;
        if(duplicate)
            e->player->experienceCount = e->player->experienceCount + e->nb_count;
        if(half){
            int amount = e->nb_count;
            if (amount % 2 == 1)
                amount++;
            amount = amount / 2;
            e->player->experienceCount = e->player->experienceCount - amount;
        }
        e->player->thatmuch = e->nb_count;
        this->source->thatmuch = e->nb_count;
        return 1;
    }

    TrplayerExperienced * clone() const
    {
        return NEW TrplayerExperienced(*this);
    }
};

class TrplayerMonarch: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    TrplayerMonarch(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerMonarch * e = dynamic_cast<WEventplayerMonarch *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        return 1;
    }

    TrplayerMonarch * clone() const
    {
        return NEW TrplayerMonarch(*this);
    }
};

class TrplayerTempted: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    TrplayerTempted(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerTempted * e = dynamic_cast<WEventplayerTempted *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        return 1;
    }

    TrplayerTempted * clone() const
    {
        return NEW TrplayerTempted(*this);
    }
};

class TrplayerProliferated: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    TargetChooser * proliferateException; //added exception to avid a proliferation loop (eg. Tekuthal, Inquiry Dominus)
    TrplayerProliferated(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, TargetChooser * proliferateException = NULL) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent), proliferateException(proliferateException)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerProliferated * e = dynamic_cast<WEventplayerProliferated *> (event);
        if (!e) return 0;
        if (proliferateException && proliferateException->canTarget(e->source)) return 0; //If the source of proliferation belongs to exception it doesn't have effect (loop avoidance);   
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        return 1;
    }

    TrplayerProliferated * clone() const
    {
        return NEW TrplayerProliferated(*this);
    }
};

class TrplayerInitiative: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    TrplayerInitiative(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerInitiative * e = dynamic_cast<WEventplayerInitiative *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        return 1;
    }

    TrplayerInitiative * clone() const
    {
        return NEW TrplayerInitiative(*this);
    }
};

class TrplayerShuffled: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    bool limitOnceATurn;
    TrplayerShuffled(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventplayerShuffled * e = dynamic_cast<WEventplayerShuffled *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrplayerShuffled * clone() const
    {
        return NEW TrplayerShuffled(*this);
    }
};

//@clashedof(player) / @clashedfoeof(player) / @clashwonof(player): a player clashed (won only).
class TrPlayerClashed: public Trigger
{
public:
    bool thiscontroller, thisopponent, onlyWon;
    TrPlayerClashed(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, bool onlyWon = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent), onlyWon(onlyWon)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventClash * e = dynamic_cast<WEventClash *> (event);
        if (!e) return 0;
        if (onlyWon && !e->won) return 0;
        if (!tc->canTarget(e->player)) return 0;
        if (thiscontroller && e->player != source->controller())
            return 0;
        if (thisopponent && e->player == source->controller())
            return 0;
        return 1;
    }

    TrPlayerClashed * clone() const
    {
        return NEW TrPlayerClashed(*this);
    }
};

class TrcardDrawn: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    bool limitOnceATurn;
    TrcardDrawn(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool thiscontroller = false, bool thisopponent = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), thiscontroller(thiscontroller), thisopponent(thisopponent), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventcardDraw * e = dynamic_cast<WEventcardDraw *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->player)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrcardDrawn * clone() const
    {
        return NEW TrcardDrawn(*this);
    }
};

//a player had to draw from an empty library
class TrDrewNothing: public Trigger
{
public:
    TrDrewNothing(GameObserver* observer, int id, MTGCardInstance * source, bool once = false) :
        Trigger(observer, id, source, once)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventDrawNothing * e = dynamic_cast<WEventDrawNothing *> (event);
        return (e && e->player == source->controller()) ? 1 : 0;
    }

    TrDrewNothing * clone() const
    {
        return NEW TrDrewNothing(*this);
    }
};

class TrCardMutated: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardMutated(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardMutated * e = dynamic_cast<WEventCardMutated *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardMutated * clone() const
    {
        return NEW TrCardMutated(*this);
    }
};

//@augmented(tc): an augment card was combined with a host that matches tc (Unstable)
class TrCardAugmented: public Trigger
{
public:
    TrCardAugmented(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false) :
        Trigger(observer, id, source, once, tc)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardAugmented * e = dynamic_cast<WEventCardAugmented *> (event);
        if (!e) return 0;
        if (!tc->canTarget(e->card)) return 0;
        return 1;
    }

    TrCardAugmented * clone() const
    {
        return NEW TrCardAugmented(*this);
    }
};

class TrCardExplored: public Trigger
{
public:
    bool limitOnceATurn;
    int landMode; //0 = any explore, 1 = a land was revealed, 2 = a nonland was (Nicanzil, Current Conductor)
    TrCardExplored(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, int landMode = 0) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), landMode(landMode)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardExplored * e = dynamic_cast<WEventCardExplored *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (landMode == 1 && !e->exploredLand) return 0;
        if (landMode == 2 && e->exploredLand) return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardExplored * clone() const
    {
        return NEW TrCardExplored(*this);
    }
};

class TrCardBearerChosen: public Trigger
{
public:
    bool limitOnceATurn;
    bool checkBearerChanged;
    TrCardBearerChosen(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, bool checkBearerChanged = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), checkBearerChanged(checkBearerChanged)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardBearerChosen * e = dynamic_cast<WEventCardBearerChosen *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (checkBearerChanged && !e->bearerChanged)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardBearerChosen * clone() const
    {
        return NEW TrCardBearerChosen(*this);
    }
};

//Whenever an ability of a card matching tc is activated.
//  activated(tc)        - not a mana ability ("activate an ability that isn't a mana ability")
//  activatedany(tc)     - any ability, mana abilities included
//  activatedloyalty(tc) - loyalty abilities only
//  activatednotap(tc)   - any ability without {T} in its cost (Haunting Wind)
//  activatedpowerup(tc) - power-up abilities only (Marvel Boy, Noh-Varr)
//Who activated it is not recorded: select it by the zone owner, e.g. creature|opponentbattlefield.
class TrCardActivated: public Trigger
{
public:
    enum { NONMANA = 0, ANY = 1, LOYALTY = 2, NOTAP = 3, POWERUP = 4 };
    int mode;
    bool limitOnceATurn;
    MTGCardInstance * preCard; //the card as it was just before its costs were paid
    TrCardActivated(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, int mode, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), mode(mode), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
        preCard = NULL;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        if (WEventCardActivating * pre = dynamic_cast<WEventCardActivating *> (event))
        {
            preCard = (pre->card && tc->canTarget(pre->card)) ? pre->card : NULL;
            return 0;
        }
        WEventCardActivated * e = dynamic_cast<WEventCardActivated *> (event);
        if (!e) return 0;
        bool matchedBeforeCost = (preCard && preCard == e->card);
        preCard = NULL;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (mode == NONMANA && e->isMana) return 0;
        if (mode == LOYALTY && !e->isLoyalty) return 0;
        if (mode == NOTAP && e->hasTap) return 0;
        if (mode == POWERUP && !e->isPowerUp) return 0;
        if (!matchedBeforeCost && !tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardActivated * clone() const
    {
        return NEW TrCardActivated(*this);
    }
};

class TrCardBoasted: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardBoasted(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardBoasted * e = dynamic_cast<WEventCardBoasted *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardBoasted * clone() const
    {
        return NEW TrCardBoasted(*this);
    }
};

class TrCardDefeated: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardDefeated(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardDefeated * e = dynamic_cast<WEventCardDefeated *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardDefeated * clone() const
    {
        return NEW TrCardDefeated(*this);
    }
};

class TrCardSurveiled: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardSurveiled(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardSurveiled * e = dynamic_cast<WEventCardSurveiled *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        //a spell has left the stack when its window is closed: the player surveiled with it all the same
        const bool spell = e->card->hasType(Subtypes::TYPE_INSTANT) || e->card->hasType(Subtypes::TYPE_SORCERY);
        //Grim Bauble was sacrificed for it, Wary Watchdog died: they are gone when the window is closed, too
        const bool gone = !spell && !game->isInPlay(e->card);
        MTGPlayerCards * zones = e->card->controller()->game;
        if (!tc->canTarget(e->card) && !(spell && tc->targetsZone(zones->stack)) && !(gone && tc->targetsZone(zones->inPlay))) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardSurveiled * clone() const
    {
        return NEW TrCardSurveiled(*this);
    }
};

class TrCardForetold: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardForetold(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardForetold * e = dynamic_cast<WEventCardForetold *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardForetold * clone() const
    {
        return NEW TrCardForetold(*this);
    }
};

class TrCardTrained: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardTrained(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardTrained * e = dynamic_cast<WEventCardTrained *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardTrained * clone() const
    {
        return NEW TrCardTrained(*this);
    }
};

class TrCardScryed: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardScryed(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardScryed * e = dynamic_cast<WEventCardScryed *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        if(source)
            source->scryedCards = e->card->scryedCards;
        return 1;
    }

    TrCardScryed * clone() const
    {
        return NEW TrCardScryed(*this);
    }
};

class TrCardNinja: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardNinja(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardNinja * e = dynamic_cast<WEventCardNinja *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardNinja * clone() const
    {
        return NEW TrCardNinja(*this);
    }
};

//"@countered(filter)": a spell matching the filter was countered (Multani's Presence).
class TrCardCountered: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardCountered(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardCountered * e = dynamic_cast<WEventCardCountered *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardCountered * clone() const
    {
        return NEW TrCardCountered(*this);
    }
};

class TrCardDungeonCompleted: public Trigger
{
public:
    bool limitOnceATurn;
    int totaldng;
    string playerName;
    TrCardDungeonCompleted(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, int totaldng = 0, string playerName = "") :
    Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), totaldng(totaldng), playerName(playerName)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardDungeonCompleted * e = dynamic_cast<WEventCardDungeonCompleted *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (totaldng > 0 && totaldng != e->totaldng)
            return 0;
        if (playerName != "" && playerName != e->playerName)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardDungeonCompleted * clone() const
    {
        return NEW TrCardDungeonCompleted(*this);
    }
};

class TrCardRoomFullyUnlocked: public Trigger
{
public:
    bool limitOnceATurn;
    string playerName;
    TrCardRoomFullyUnlocked(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, string playerName = "") :
    Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), playerName(playerName)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventRoomFullyUnlocked * e = dynamic_cast<WEventRoomFullyUnlocked *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (playerName != "" && playerName != e->playerName)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardRoomFullyUnlocked * clone() const
    {
        return NEW TrCardRoomFullyUnlocked(*this);
    }
};

class TrCardRolledDie: public Trigger
{
public:
    bool limitOnceATurn;
    int rollresult;
    string playerName;
    TrCardRolledDie(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, int rollresult = 0, string playerName = "") :
    Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), rollresult(rollresult), playerName(playerName)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardRollDie * e = dynamic_cast<WEventCardRollDie *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (rollresult == -1 && e->card->dieNumFaces != e->card->lastRollResult)
            return 0;
        if (rollresult > 0 && rollresult != e->card->lastRollResult)
            return 0;
        if (playerName != "" && playerName != e->playerName)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardRolledDie * clone() const
    {
        return NEW TrCardRolledDie(*this);
    }
};

class TrCardFlippedCoin: public Trigger
{
public:
    bool limitOnceATurn;
    int flipresult;
    string playerName;
    TrCardFlippedCoin(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, int flipresult = -1, string playerName = "") :
    Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), flipresult(flipresult), playerName(playerName)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardFlipCoin * e = dynamic_cast<WEventCardFlipCoin *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if ((flipresult == 0 || flipresult == 1) && flipresult != e->card->lastFlipResult)
            return 0;
        if (flipresult == 2 && e->card->coinSide != e->card->lastFlipResult)
            return 0;
        if (flipresult == 3 && e->card->coinSide == e->card->lastFlipResult)
            return 0;
        if (playerName != "" && playerName != e->playerName)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardFlippedCoin * clone() const
    {
        return NEW TrCardFlippedCoin(*this);
    }
};

class TrTokenCreated: public Trigger
{
public:
    bool thiscontroller, thisopponent;
    bool limitOnceATurn;
    bool oneOrMore; //"if one or more tokens would be created": once per resolving effect (Donatello, the Brains)
    int lastBatch;
    int lastBatchTurn;
    TrTokenCreated(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        oneOrMore = false;
        lastBatch = -1;
        lastBatchTurn = -1;
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventTokenCreated * e = dynamic_cast<WEventTokenCreated *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        if (oneOrMore)
        {
            if (lastBatch == game->resolveCount && lastBatchTurn == game->turn) return 0;
            lastBatch = game->resolveCount;
            lastBatchTurn = game->turn;
        }
        triggeredTurn = game->turn;
        return 1;
    }

    TrTokenCreated * clone() const
    {
        return NEW TrTokenCreated(*this);
    }
};

class TrCardSacrificed: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardSacrificed(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardSacrifice * e = dynamic_cast<WEventCardSacrifice *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        //the first copy after the battlefield: a token is already gone from the graveyard, too, and a card may be back somewhere
        MTGCardInstance * check = e->card->next ? e->card->next : e->cardAfter;
        MTGGameZone * oldZone = check->currentZone;
        check->currentZone = check->previousZone;
        if (!tc->canTarget(check,true))
        {
            check->currentZone = oldZone;
            return 0;
        }
        check->currentZone = oldZone;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardSacrificed * clone() const
    {
        return NEW TrCardSacrificed(*this);
    }
};

class TrCardExploited: public Trigger
{
public:
    bool limitOnceATurn;
    TrCardExploited(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false) :
        Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCardExploited * e = dynamic_cast<WEventCardExploited *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        //the first copy after the battlefield: a token is already gone from the graveyard, too, and a card may be back somewhere
        MTGCardInstance * check = e->card->next ? e->card->next : e->cardAfter;
        MTGGameZone * oldZone = check->currentZone;
        check->currentZone = check->previousZone;
        if (!tc->canTarget(check,true))
        {
            check->currentZone = oldZone;
            return 0;
        }
        check->currentZone = oldZone;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardExploited * clone() const
    {
        return NEW TrCardExploited(*this);
    }
};

//A card leaves a graveyard, to any zone (cast from it, returned, exiled, shuffled away):
//  @leftmygraveyard(<types>)       - a card leaves YOUR graveyard
//  @leftopponentgraveyard(<types>) - a card leaves an opponent's graveyard
//  @leftanygraveyard(<types>)      - any graveyard
//<types> is a card selector without a zone (creature, *[instant;sorcery], artifact,creature).
//"oneormore": "whenever one or more cards leave" - one trigger per resolving effect, not one per card
//(Delve exiling five cards is one trigger), grouped by observer->resolveCount as for @discarded.
//"Whenever you expend N" (Bloomburrow): the mana you have spent this turn reaches N.
//@expend(N) watches the source's controller, @expendfoe(N) its opponent.
class TrExpend: public Trigger
{
public:
    int amount;
    bool foe;
    TrExpend(GameObserver* observer, int id, MTGCardInstance * source, int amount, bool foe, bool once = false) :
        Trigger(observer, id, source, once, NULL), amount(amount), foe(foe)
    {
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventExpend * e = dynamic_cast<WEventExpend *> (event);
        if (!e || !e->player || e->total != amount) return 0;
        Player * watched = foe ? source->controller()->opponent() : source->controller();
        return (e->player == watched) ? 1 : 0;
    }

    TrExpend * clone() const
    {
        return NEW TrExpend(*this);
    }
};

class TrCardLeftGraveyard: public Trigger
{
public:
    enum { MINE, OPPONENT, ANY };
    int whose;
    bool oneOrMore;
    bool limitOnceATurn;
    int lastBatch;
    int lastBatchTurn;
    TrCardLeftGraveyard(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, int whose, bool oneOrMore, bool once = false, bool limitOnceATurn = false) :
    Trigger(observer, id, source, once, tc), whose(whose), oneOrMore(oneOrMore), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
        lastBatch = -1;
        lastBatchTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventZoneChange * e = dynamic_cast<WEventZoneChange *> (event);
        if (!e || !e->card || !e->from || e->from == e->to) return 0;
        MTGCardInstance * c = e->card;
        Player * owner = c->owner;
        if (!owner || e->from != owner->game->graveyard) return 0;
        Player * you = source->controller();
        if (whose == MINE && owner != you) return 0;
        if (whose == OPPONENT && owner != you->opponent()) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn) return 0;
        if (tc && !tc->canTarget(c)) return 0;
        if (oneOrMore)
        {
            if (lastBatch == game->resolveCount && lastBatchTurn == game->turn) return 0;
            lastBatch = game->resolveCount;
            lastBatchTurn = game->turn;
        }
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardLeftGraveyard * clone() const
    {
        return NEW TrCardLeftGraveyard(*this);
    }
};

//duplicateability(<kind>[:<source types>[:<count>]]) - copy the nearest unresolved ability you
//control below this one on the stack (ActionStack::copyStackAbility). kind: any, activated, triggered.
class AADuplicateAbility: public MTGAbility
{
public:
    int kind;
    TargetChooser * sourceTc;
    int times;
    AADuplicateAbility(GameObserver* observer, int id, MTGCardInstance * source, int kind, TargetChooser * sourceTc, int times) :
    MTGAbility(observer, id, source), kind(kind), sourceTc(sourceTc), times(times)
    {
        oneShot = true;
    }
    int resolve()
    {
        if (!source || !game->mLayers || !game->mLayers->stackLayer())
            return 0;
        game->mLayers->stackLayer()->copyStackAbility(source->controller(), kind, sourceTc, times > 0 ? times : 1);
        return 1;
    }
    //Is there an ability on the stack this could copy? Activation is refused without one, so a
    //Strionic Resonator cannot be pointed at a spell (or an empty stack) and fizzle.
    bool hasCopyCandidate()
    {
        if (!source || !game->mLayers || !game->mLayers->stackLayer())
            return false;
        return game->mLayers->stackLayer()->findStackAbility(source->controller(), kind, sourceTc) != NULL;
    }
    const string getMenuText()
    {
        return "Copy ability";
    }
    AADuplicateAbility * clone() const
    {
        AADuplicateAbility * a = NEW AADuplicateAbility(*this);
        a->sourceTc = sourceTc ? sourceTc->clone() : NULL;
        return a;
    }
    ~AADuplicateAbility()
    {
        SAFE_DELETE(sourceTc);
    }
};

//stifleability(<kind>[:<source types>][:destroy]) - counter the nearest unresolved activated or triggered
//ability below this one on the stack (ActionStack::counterStackAbility). kind: any, activated, triggered.
//"Change the target of target activated ability with a single target" (Reroute: the player
//picks the new one) and "change a target of target spell or ability to this" (Mizzium Meddler).
//Like Stifle, it acts on the nearest item on the stack that qualifies. The new target must be one
//the item's own TargetChooser accepts.
class AARedirectStack: public ActivatedAbility
{
public:
    int kind;      //0: a spell or ability, 1: an activated ability, 2: any ability
    bool toSource; //the new target is this card
    bool singleTarget;
    AARedirectStack(GameObserver* observer, int id, MTGCardInstance * source, int kind, bool toSource, bool singleTarget);
    int resolve();
    const string getMenuText();
    AARedirectStack * clone() const;
};

//"Choose a counter on a permanent you control. Put a counter of that kind on target permanent you
//control if it doesn't have a counter of that kind on it" (Aven Courier): a menu of the kinds of
//counter on your permanents that the target lacks.
class AAAddCounterKind: public ActivatedAbility
{
public:
    AAAddCounterKind(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target);
    int resolve();
    const string getMenuText();
    AAAddCounterKind * clone() const;
};

//"Target card gains harmonize until end of turn. Its harmonize cost is equal to its mana cost"
//(Songcrafter Mage). MTGTempHarmonizeRule offers the cast.
class AAGrantHarmonize: public ActivatedAbility
{
public:
    AAGrantHarmonize(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target);
    int resolve();
    const string getMenuText();
    AAGrantHarmonize * clone() const;
};

//"Attach all Auras enchanting target permanent to another permanent with the same controller"
//(Glamer Spinners): asks for the new permanent, then AAShiftAurasTo moves them.
class AAShiftAuras: public ActivatedAbility
{
public:
    AAShiftAuras(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * from);
    int resolve();
    const string getMenuText();
    AAShiftAuras * clone() const;
};

//Moves every Aura enchanting "from" onto the chosen permanent (the prompt AAShiftAuras opens).
//An Aura that can't enchant it stays where it is.
class AAShiftAurasTo: public ActivatedAbility
{
public:
    MTGCardInstance * from;
    AAShiftAurasTo(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * from);
    int resolve();
    const string getMenuText();
    AAShiftAurasTo * clone() const;
};

//"Reselect which player or planeswalker target attacking creature is attacking" (Portal Mage):
//its target is the attacker; it asks for the defending player or one of their planeswalkers.
class AAReselectAttack: public ActivatedAbility
{
public:
    AAReselectAttack(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * attacker);
    int resolve();
    const string getMenuText();
    AAReselectAttack * clone() const;
};

//Makes "attacker" attack its target (a player or a planeswalker); the prompt AAReselectAttack opens.
class AASetAttackTarget: public ActivatedAbility
{
public:
    MTGCardInstance * attacker;
    AASetAttackTarget(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * attacker);
    int resolve();
    const string getMenuText();
    AASetAttackTarget * clone() const;
};

//Puts its target in place of the targets of one stack item; the prompt AARedirectStack opens.
class AASetStackTarget: public ActivatedAbility
{
public:
    Interruptible * item;
    AASetStackTarget(GameObserver* observer, int id, MTGCardInstance * source, Interruptible * item);
    int resolve();
    const string getMenuText();
    AASetStackTarget * clone() const;
};

class AAStifleAbility: public MTGAbility
{
public:
    int kind;
    TargetChooser * sourceTc;
    bool destroySource;
    AAStifleAbility(GameObserver* observer, int id, MTGCardInstance * source, int kind, TargetChooser * sourceTc, bool destroySource) :
    MTGAbility(observer, id, source), kind(kind), sourceTc(sourceTc), destroySource(destroySource)
    {
        oneShot = true;
    }
    int resolve()
    {
        if (!source || !game->mLayers || !game->mLayers->stackLayer())
            return 0;
        game->mLayers->stackLayer()->counterStackAbility(kind, sourceTc, destroySource);
        return 1;
    }
    const string getMenuText()
    {
        return "Counter ability";
    }
    AAStifleAbility * clone() const
    {
        AAStifleAbility * a = NEW AAStifleAbility(*this);
        a->sourceTc = sourceTc ? sourceTc->clone() : NULL;
        return a;
    }
    ~AAStifleAbility()
    {
        SAFE_DELETE(sourceTc);
    }
};

class TrCardDiscarded: public Trigger
{
public:
    bool limitOnceATurn;
    bool cycledTrigger;
    //"Whenever a player discards one or more cards" (Tinybones): one trigger per player per resolving effect,
    //not one per card. Discards made in the same game update share observer->resolveCount.
    bool oneOrMore;
    int lastBatch;
    int lastBatchTurn;
    Player * lastBatchPlayer;
    TrCardDiscarded(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, bool once = false, bool limitOnceATurn = false, bool cycledTrigger = false) :
    Trigger(observer, id, source, once, tc), limitOnceATurn(limitOnceATurn), cycledTrigger(cycledTrigger)
    {
        triggeredTurn = -1;
        oneOrMore = false;
        lastBatch = -1;
        lastBatchTurn = -1;
        lastBatchPlayer = NULL;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        MTGCardInstance * targetCard = NULL;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if(cycledTrigger)
        {
            WEventCardCycle * c = dynamic_cast<WEventCardCycle *> (event);
            if (!c) return 0;
            targetCard = c->card;
        }
        else
        {
            WEventCardDiscard * e = dynamic_cast<WEventCardDiscard *> (event);
            if (!e) return 0;
            targetCard = e->card;
        }
        if (!targetCard || !tc->canTarget(targetCard)) return 0;
        if (oneOrMore)
        {
            if (lastBatch == game->resolveCount && lastBatchTurn == game->turn && lastBatchPlayer == targetCard->owner)
                return 0;
            lastBatch = game->resolveCount;
            lastBatchTurn = game->turn;
            lastBatchPlayer = targetCard->owner;
        }
        triggeredTurn = game->turn;
        return 1;
    }

    TrCardDiscarded * clone() const
    {
        return NEW TrCardDiscarded(*this);
    }
};

class TrDamaged: public Trigger
{
public:
    TargetChooser * fromTc;
    int type;//this allows damagenoncombat and combatdamage to share this trigger
    bool sourceUntapped;
    bool limitOnceATurn;
    bool thiscontroller;
    bool thisopponent;
    bool together; //"whenever this is dealt damage": once for all that is dealt at the same time
    int counted; //the last combat damage it triggered for
    TrDamaged(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, TargetChooser * fromTc = NULL, int type = 0, bool sourceUntapped = false, bool limitOnceATurn = false, bool once = false, bool thiscontroller = false, bool thisopponent = false) :
        Trigger(observer, id, source, once, tc), fromTc(fromTc), type(type), sourceUntapped(sourceUntapped), limitOnceATurn(limitOnceATurn), thiscontroller(thiscontroller), thisopponent(thisopponent)
    {
        triggeredTurn = -1;
        together = false;
        counted = 0;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventDamage * e = dynamic_cast<WEventDamage *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (sourceUntapped  && source->isTapped() == 1)
            return 0;
        if (!tc->canTarget(e->damage->target)) return 0;
        if (fromTc && !fromTc->canTarget(e->damage->source)) return 0;
        if (type == 1 && e->damage->typeOfDamage != Damage::DAMAGE_COMBAT) return 0;
        if (type == 2 && e->damage->typeOfDamage == Damage::DAMAGE_COMBAT) return 0;
        if (e->damage->target->type_as_damageable == Damageable::DAMAGEABLE_PLAYER)
        {
            if(thiscontroller)
                if(e->damage->target != (Damageable *)source->controller())
                    return 0;
            if(thisopponent)
                if(e->damage->target == (Damageable *)source->controller())
                    return 0;
        }
        if (together && e->damage->together)
        {
            if (counted == e->damage->together)
            {
                game->mLayers->stackLayer()->addToAmount(source, e->damage->damage);
                return 0;
            }
            counted = e->damage->together;
        }
        e->damage->target->thatmuch = e->damage->damage;
        e->damage->source->thatmuch = e->damage->damage;
        this->source->thatmuch = e->damage->damage;
        if(e->damage->target->life < 0){
            e->damage->target->exceededDamage = e->damage->target->life;
            e->damage->source->exceededDamage = e->damage->target->life;
            this->source->exceededDamage = e->damage->target->life;
        } else {
            e->damage->target->exceededDamage = 0;
            e->damage->source->exceededDamage = 0;
            this->source->exceededDamage = 0;
        }
        triggeredTurn = game->turn;

        return 1;
    }

    ~TrDamaged()
    {
        SAFE_DELETE(fromTc);
    }

    TrDamaged * clone() const
    {
        TrDamaged * a = NEW TrDamaged(*this);
        a->fromTc = fromTc ? fromTc->clone() : NULL;
        return a;
    }
};

class TrLifeGained: public Trigger
{
public:
    TargetChooser * fromTc;
    int type;//this allows damagenoncombat and combatdamage to share this trigger
    bool sourceUntapped, thiscontroller, thisopponent;
    bool limitOnceATurn;
    TargetChooser * gainException; //added exception to avid a gainlife loop
    TrLifeGained(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, TargetChooser * fromTc = NULL, int type = 0, bool sourceUntapped = false, bool once = false, bool thiscontroller = false, bool thisopponent = false, bool limitOnceATurn = false, TargetChooser * gainException = NULL) :
        Trigger(observer, id, source, once , tc),  fromTc(fromTc), type(type), sourceUntapped(sourceUntapped), thiscontroller(thiscontroller), thisopponent(thisopponent), limitOnceATurn(limitOnceATurn), gainException(gainException)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventLife * e = dynamic_cast<WEventLife *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (sourceUntapped  && source->isTapped() == 1)
            return 0;
        if (!tc->canTarget(e->player)) return 0;
        //if (fromTc && !fromTc->canTarget(e->player)) return 0;
        if (fromTc && !fromTc->canTarget(e->source)) return 0; //Now it's possible to specify if a source can trigger or not the event of life gain
        if (gainException && gainException->canTarget(e->source)) return 0; //If the source of life gain belongs to exception it doesn't have effect (loop avoidance);   
        if (type == 1 && (e->amount > 0)) return 0;
        if (type == 0 && (e->amount < 0)) return 0;
        if(thiscontroller)
            if(e->player != source->controller())
                return 0;
        if(thisopponent)
            if(e->player == source->controller())
                return 0;
        e->player->thatmuch = abs(e->amount);
        this->source->thatmuch = abs(e->amount);
        triggeredTurn = game->turn;

        return 1;
    }

    ~TrLifeGained()
    {
        SAFE_DELETE(fromTc);
    }

    TrLifeGained * clone() const
    {
        TrLifeGained * a = NEW TrLifeGained(*this);
        a->fromTc = fromTc ? fromTc->clone() : NULL;
        return a;
    }
};

//vampire trigger
class TrVampired: public Trigger
{
public:
    TargetChooser * fromTc;
    bool limitOnceATurn;
    TrVampired(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, TargetChooser * fromTc = NULL, bool once = false, bool limitOnceATurn = false) :
    Trigger(observer, id, source, once, tc), fromTc(fromTc), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
        if (CardTargetChooser * thisCard = dynamic_cast<CardTargetChooser *>(fromTc)) //also when both creatures die at the same time (Wight)
            thisCard->setAllZones();
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventVampire * vamp = dynamic_cast<WEventVampire*>(event);
        if (!vamp)
            return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if(fromTc && !fromTc->canTarget(vamp->source))
            return 0;
        tc->setAllZones();
        //creature that were "vampired" only happens in battlefield, and event sent when they hit a grave.
        //setting allzones, as we don't care since we know the preexisting condiations cover the zones.
        if(!tc->canTarget(vamp->victem))
            return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    ~TrVampired()
    {
        SAFE_DELETE(fromTc);
    }

    TrVampired * clone() const
    {
        TrVampired * a = NEW TrVampired(*this);
        a->fromTc = fromTc ? fromTc->clone() : NULL;
        return a;
    }
};

//targetted trigger
class TrTargeted: public Trigger
{
public:
    TargetChooser * fromTc;
    int type;
    bool beforeCost; //"this spell costs {2} less if it targets", ward
    bool castOnly; //from(...castingzone): "whenever you CAST a spell that targets" - a copy is not cast
    bool limitOnceATurn;
    TrTargeted(GameObserver* observer, int id, MTGCardInstance * source, TargetChooser * tc, TargetChooser * fromTc = NULL, int type = 0, bool once = false, bool limitOnceATurn = false) :
    Trigger(observer, id, source, once, tc), fromTc(fromTc), type(type), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
        beforeCost = false;
        castOnly = false;
    }

    //a copy put on the stack is taken out of the stack's cards cast this turn (AACastCard's notCast)
    static bool wasCast(MTGCardInstance * spell)
    {
        if (!spell || !spell->currentZone)
            return true;
        const vector<MTGCardInstance *> & seen = spell->currentZone->cardsSeenThisTurn;
        return std::find(seen.begin(), seen.end(), spell) != seen.end();
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventTarget * e = dynamic_cast<WEventTarget *> (event);
        if (!e)
        {
            WEventPlayerTargeted * pe = dynamic_cast<WEventPlayerTargeted *> (event);
            if (!pe) return 0;
            if (limitOnceATurn && triggeredTurn == game->turn) return 0;
            if (!tc->canTarget(pe->player)) return 0;
            if (fromTc && (!pe->source || !fromTc->canTarget(pe->source))) return 0;
            triggeredTurn = game->turn;
            return 1;
        }
        if (e->stage == (beforeCost ? WEventTarget::CAST : WEventTarget::CHOSEN)) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (!tc->canTarget(e->card)) return 0;
        if (fromTc && !fromTc->canTarget(e->source)) return 0;
        if (castOnly && e->stage == WEventTarget::CAST && !wasCast(e->source)) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    ~TrTargeted()
    {
        SAFE_DELETE(fromTc);
    }

    TrTargeted * clone() const
    {
        TrTargeted * a = NEW TrTargeted(*this);
        a->fromTc = fromTc ? fromTc->clone() : NULL;
        return a;
    }
};

//A crime is committed (OTJ): a spell or ability is put on the stack targeting an opponent of its
//controller, anything that opponent controls, or a card in their graveyard. ActionStack::checkCrime
//sends one WEventCrime per spell or ability, so a spell with two such targets is one crime.
//  @committedcrime          - you commit a crime
//  @opponentcommittedcrime  - an opponent commits a crime (Patrolling Peacemaker)
//  @anycommittedcrime       - any player commits a crime (Tarnation)
class TrCommittedCrime: public Trigger
{
public:
    enum { YOU, OPPONENT, ANY };
    int who;
    bool limitOnceATurn;
    TrCommittedCrime(GameObserver* observer, int id, MTGCardInstance * source, bool once = false, bool limitOnceATurn = false, int who = YOU) :
    Trigger(observer, id, source, once), who(who), limitOnceATurn(limitOnceATurn)
    {
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCrime * e = dynamic_cast<WEventCrime *> (event);
        if (!e || !e->player) return 0;
        Player * you = source->controller();
        if (who == YOU && e->player != you) return 0;
        if (who == OPPONENT && e->player != you->opponent()) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn) return 0;
        triggeredTurn = game->turn;
        return 1;
    }

    TrCommittedCrime * clone() const
    {
        return NEW TrCommittedCrime(*this);
    }
};

//counter trigger
class TrCounter: public Trigger
{
public:
    Counter * counter;
    int type;
    bool duplicate;
    bool limitOnceATurn;
    TargetChooser * counterException; //added exception to avid a counter loop (eg. Doubling Season)
    TrCounter(GameObserver* observer, int id, MTGCardInstance * source, Counter * counter, TargetChooser * tc, int type = 0, bool once = false, bool duplicate = false, bool limitOnceATurn = false, TargetChooser * counterException = NULL) :
    Trigger(observer, id, source, once, tc), counter(counter), type(type), duplicate(duplicate), limitOnceATurn(limitOnceATurn), counterException(counterException)
    {
        triggeredTurn = -1;
        if (type == 0) //the last loyalty counter is gone, and the planeswalker with it: it still hears of its counters (Chandra, Fire Artisan)
            if (CardTargetChooser * thisCard = dynamic_cast<CardTargetChooser *>(tc))
                thisCard->setAllZones();
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventCounters * e = dynamic_cast<WEventCounters *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (type == 0 && !e->removed) return 0;
        if (type == 1 && !e->added) return 0;
        if (counterException && counterException->canTarget(e->source)) return 0; //If the source of counter gain/loss belongs to exception it doesn't have effect (loop avoidance);   
        if (counter && !(e->power == counter->power && e->toughness == counter->toughness && e->name == counter->name)) return 0;
        if (tc && !tc->canTarget(e->targetCard)) return 0;
        if (duplicate){
            if(type == 1)
                e->targetCard->counters->addCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            else
                e->targetCard->counters->removeCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
        }
        triggeredTurn = game->turn;
        return 1;
    }

    ~TrCounter()
    {
        SAFE_DELETE(counter);
    }

    TrCounter * clone() const
    {
        TrCounter * mClone = NEW TrCounter(*this);
        mClone->counter = NEW Counter(*this->counter);
        return mClone;
    }
};

//counter trigger
class TrTotalCounter: public Trigger
{
public:
    Counter * counter;
    int type;
    bool duplicate;
    bool half;
    int plus;
    bool nocost; //added to avoid trigger on counter cost payment (eg. Doubling Season)
    bool onlycost; //the reverse: only counters moved as a cost, ie activating a loyalty ability (Way of the Paradox)
    bool limitOnceATurn;
    TargetChooser * counterException; //added exception to avid a counter loop.
    TrTotalCounter(GameObserver* observer, int id, MTGCardInstance * source, Counter * counter, TargetChooser * tc, int type = 0, bool once = false, bool duplicate = false, bool half = false, int plus = 0, bool nocost = false, bool limitOnceATurn = false, TargetChooser * counterException = NULL) :
    Trigger(observer, id, source, once, tc), counter(counter), type(type), duplicate(duplicate), half(half), plus(plus), nocost(nocost), limitOnceATurn(limitOnceATurn), counterException(counterException)
    {
        onlycost = false;
        triggeredTurn = -1;
    }

    int triggerOnEventImpl(WEvent * event)
    {
        WEventTotalCounters * e = dynamic_cast<WEventTotalCounters *> (event);
        if (!e) return 0;
        if (limitOnceATurn && triggeredTurn == game->turn)
            return 0;
        if (type == 0 && !e->removed) return 0;
        if (type == 1 && !e->added) return 0;
        if (nocost && e->iscost) return 0;
        if (onlycost && !e->iscost) return 0;
        if (counterException && counterException->canTarget(e->source)) return 0; //If the source of counter gain/loss belongs to exception it doesn't have effect (loop avoidance);        
        if (counter && !(e->power == counter->power && e->toughness == counter->toughness && e->name == counter->name)) return 0;
        if (tc && !tc->canTarget(e->targetCard)) return 0;
        if (plus > 0){
            if(type == 1){
                for(int i = 0; i < plus; i++)
                    e->targetCard->counters->addCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            }
            else {
                for(int i = 0; i < plus; i++)
                    e->targetCard->counters->removeCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            }
            e->source->thatmuch = e->totalamount + plus;
            this->source->thatmuch = e->totalamount + plus;
        }
        else if (duplicate){
            if(type == 1) {
                for(int i = 0; i < e->totalamount; i++)
                    e->targetCard->counters->addCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            } else {
                for(int i = 0; i < e->totalamount; i++)
                    e->targetCard->counters->removeCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            }
            e->source->thatmuch = e->totalamount * 2;
            this->source->thatmuch = e->totalamount * 2;
        }
        else if (half){
            int amount = e->totalamount;
            if (amount % 2 == 1)
                amount++;
            amount = amount / 2;
            if(type == 1) {
                for(int i = 0; i < amount; i++)
                    e->targetCard->counters->removeCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            } else {
                for(int i = 0; i < amount; i++)
                    e->targetCard->counters->addCounter(e->name.c_str(),e->power,e->toughness,true,true,e->source);
            }
            e->source->thatmuch = e->totalamount - amount;
            this->source->thatmuch = e->totalamount - amount;
        } else {
            e->source->thatmuch = e->totalamount;
            this->source->thatmuch = e->totalamount;
        }
        triggeredTurn = game->turn;
        return 1;
    }

    ~TrTotalCounter()
    {
        SAFE_DELETE(counter);
    }

    TrTotalCounter * clone() const
    {
        TrTotalCounter * mClone = NEW TrTotalCounter(*this);
        mClone->counter = NEW Counter(*this->counter);
        return mClone;
    }
};

//Tutorial Messaging
class ATutorialMessage: public MTGAbility, public IconButtonsController
{
public:
    string mMessage;
    float mElapsed, mSH, mSW;
    JTexture * mBgTex;
    JQuad * mBg[9];
    bool mUserCloseRequest, mDontShow;
    bool mIsImage;
    int mLimit;

    ATutorialMessage(GameObserver* observer, MTGCardInstance * source, string message, int limit = 1);

    void Update(float dt);
    bool CheckUserInput(JButton key);
    void Render();
    string getOptionName();
    int alreadyShown();

    ATutorialMessage * clone() const;
    ~ATutorialMessage();

    //JGuiListener Implementation
    using JGuiObject::ButtonPressed;
    void ButtonPressed(int controllerId, int controlId);
};

//counters
class AACounter: public ActivatedAbility
{
public:
    string counterstring;
    int nb;
    int maxNb;
    int power;
    int toughness;
    string name;
    string menu;
    bool noevent;

    AACounter(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target,string counterstring, const char * _name, int power, int toughness, int nb, int maxNb = 0, bool noevent = false,
            ManaCost * cost = NULL);

    int resolve();
    const string getMenuText();
    AACounter * clone() const;
};

//counters
class AARemoveAllCounter: public ActivatedAbility
{
public:
    int nb;
    int power;
    int toughness;
    string name;
    string menu;
    bool all;

    AARemoveAllCounter(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, const char * _name, int power, int toughness, int nb,
            bool all,ManaCost * cost = NULL);

    int resolve();
    const string getMenuText();
    AARemoveAllCounter * clone() const;
};


class AAResetDamage: public ActivatedAbility
{
public:
    AAResetDamage(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, ManaCost * cost = NULL);
    int resolve();
    const string getMenuText();
    AAResetDamage * clone() const;
};

class AAFakeAbility: public ActivatedAbility
{
public:
    string named;
    AAFakeAbility(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target,string _newName, ManaCost * cost = NULL);
    int resolve();
    const string getMenuText();
    AAFakeAbility * clone() const;
};

//vote:<option> / firstvote:<option>: one vote for option on the card holding the vote (the real card
//behind an ability$! menu's dummy). firstvote clears the earlier tally first.
class AAVote: public ActivatedAbility
{
public:
    string option;
    bool reset;
    AAVote(GameObserver* observer, int id, MTGCardInstance * source, string option, bool reset);
    int resolve();
    const string getMenuText();
    AAVote * clone() const;
};

class AAEPIC: public ActivatedAbility
{
public:
    string named;
    bool FField;
    AAEPIC(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target,string _newName, ManaCost * cost = NULL, bool ffield = false );
    int resolve();
    const string getMenuText();
    AAEPIC * clone() const;
};

class AAFizzler: public ActivatedAbility
{
public:
    ActionStack::FizzleMode fizzleMode; // action to do after fizzling
    bool spellMover; // use fizzle to move spell to exile or hand (is not a real counter so nofizzle ability is not considerated).
    AAFizzler(GameObserver* observer, int _id, MTGCardInstance * card, Spell * _target, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAFizzler* clone() const;
};

/*
 Generic classes
 */

class ANewAffinity: public MTGAbility
{
public:
    string tcString;
    string manaString;
    ANewAffinity(GameObserver* observer, int _id, MTGCardInstance * _source, string Tc = "", string mana ="");
    void Update(float dt);
    int testDestroy();
    ANewAffinity * clone() const;
};

//if/ifnot Cond then EFFECT
class IfThenAbility: public InstantAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        InstantAbility::reach(refs);
        MTGAbility * parts[] = { delayedAbility, delayedElseAbility };
        for (int i = 0; i < 2; ++i)
            if (std::find(deletedpointers.begin(), deletedpointers.end(), parts[i]) == deletedpointers.end())
                refs.add(parts[i]);
    }
    MTGAbility * delayedAbility;
    MTGAbility * delayedElseAbility;
    int type;
    string Cond;
    IfThenAbility(GameObserver* observer, int _id,MTGAbility * delayedAbility = NULL,MTGAbility * delayedElseAbility = NULL, MTGCardInstance * _source=NULL, Targetable * target = NULL, int type = 1,string Cond = "");
    int resolve();
    const string getMenuText();
    IfThenAbility * clone() const;
    ~IfThenAbility();
};

//MayAbility: May do ...
class MayAbility: public MTGAbility, public NestedAbility
{
public:
    int triggered;
    bool must;
    bool autoResolve; //already picked from a MenuAbility: activate without a second prompt
    bool fromReveal; //an option of an open reveal/scry window: the one may that window does not wait for
    string Cond;
    //"choose one that hasn't been chosen": modeKey names this option; modeOnce is 1 for "this turn",
    //2 for "ever" (on this object), 0 for an ordinary option. A picked mode is recorded on the source.
    string modeKey;
    int modeOnce;
    bool modeAvailable();
    Player * previousInterrupter;
    MTGAbility * mClone;
    const MTGAbility * fromTrigger; //only to compare: "whenever .. you may .." that comes several times at once asks each time

    MayAbility(GameObserver* observer, int _id, MTGAbility * _ability, MTGCardInstance * _source, bool must = false, string restriction = "");

    void Update(float dt);

    const string getMenuText();
    int testDestroy();

    int isReactingToTargetClick(Targetable * card);

    int reactToTargetClick(Targetable * object);

    MayAbility * clone() const;
    ~MayAbility();

};

//MayAbility with custom menues.
class MenuAbility: public MayAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MayAbility::reach(refs);
        for (size_t i = 0; i < abilities.size(); ++i)
            refs.add(abilities[i]);
    }
    int triggered;
    bool removeMenu;
    bool must;
    bool processed;
    MTGAbility * mClone;
    ManaCost * toPay;
    vector<MTGAbility*>abilities;
    vector<ManaCost*>optionalCosts;
    Player * who;
    string newNameString;
    MenuAbility(GameObserver* observer, int _id, Targetable * target, MTGCardInstance * _source, bool must = false, vector<MTGAbility*>abilities = vector<MTGAbility*>(),Player * who = NULL,string _newName = "");
    bool CheckUserInput(JButton key);
    void Update(float dt);
    int resolve();
    const string getMenuText();
    int testDestroy();
    int isReactingToTargetClick(Targetable * card);
    int reactToTargetClick(Targetable * object);
    int reactToChoiceClick(Targetable * object,int choice,int control);
    int processAbility();
    MenuAbility * clone() const;
    ~MenuAbility();

};

//One entry of the simultaneous-trigger order menu (ActionStack::openTriggerOrderMenu): only a label,
//and the card to show beside the menu while the entry is highlighted.
class ATriggerOrderEntry: public MTGAbility
{
public:
    string label;
    ATriggerOrderEntry(GameObserver* observer, MTGCardInstance * menuCard, const string& label, MTGCardInstance * preview);
    int resolve() { return 1; }
    const string getMenuText() { return label; }
    ATriggerOrderEntry * clone() const;
};

//"Which trigger resolves first?" (CR 603.3b). Entry 0 keeps the order shown; any other entry makes
//that trigger resolve first among those left. The answer goes to ActionStack::triggerOrderPicked,
//which opens a new menu for the rest when there is still a choice to make.
class ATriggerOrderMenu: public MenuAbility
{
public:
    ATriggerOrderMenu(GameObserver* observer, int _id, MTGCardInstance * menuCard, vector<MTGAbility*> entries);
    void Update(float dt);
    int reactToChoiceClick(Targetable * object, int choice, int control);
    const string getMenuText() { return "Order triggers"; }
};

class AAProliferate: public ActivatedAbility
{
public:
    bool allcounters;
    bool notrigger;
    AAProliferate(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, ManaCost * cost = NULL);
    int resolve();
    const string getMenuText();
    AAProliferate * clone() const;
    ~AAProliferate();
};

class AADuplicateCounters: public ActivatedAbility
{
public:
    bool allcounters, single;
    AADuplicateCounters(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, ManaCost * cost = NULL);
    int resolve();
    const string getMenuText();
    AADuplicateCounters * clone() const;
    ~AADuplicateCounters();
};

class AARemoveSingleCounter: public ActivatedAbility
{
public:
    int nb;
    bool allcounters;
    AARemoveSingleCounter(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, ManaCost * cost = NULL, int nb = 1);
    int resolve();
    const string getMenuText();
    AARemoveSingleCounter * clone() const;
    ~AARemoveSingleCounter();
};

//movecounters: put every counter on the source onto the target - "put its counters on target creature"
//(Graft Surgeon). From a dies trigger the source still carries the counters it died with.
class AAMoveCounters: public ActivatedAbility
{
public:
    AAMoveCounters(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target);
    bool toSource; //movecounterstosource: from the target (or its last battlefield self) onto the source
    int resolve();
    const string getMenuText();
    AAMoveCounters * clone() const;
};

//MultiAbility : triggers several actions for a cost
class MultiAbility: public ActivatedAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        ActivatedAbility::reach(refs);
        for (size_t i = 0; i < abilities.size(); ++i)
            refs.add(abilities[i]);
    }
    vector<MTGAbility *> abilities;
    //Maintains abilities created by this instance, for cleanup
    vector<MTGAbility *> clones;
    virtual void forget(const std::set<ActionElement *> & gone)
    {
        ActivatedAbility::forget(gone);
        forgetIn(clones, gone);
    }

    MultiAbility(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, ManaCost * _cost);
    //One that works until the end of the turn is in the game, but it is not there to be used again: a click on the card it
    //came from offered it once more, for nothing (Moonbow Illusionist)
    virtual int isReactingToClick(MTGCardInstance * card, ManaCost * mana = NULL)
    {
        return forceDestroy == -1 ? 0 : ActivatedAbility::isReactingToClick(card, mana);
    }
    int Add(MTGAbility * ability);
    int resolve();
    int addToGame();
    int destroy();
    const string getMenuText();
    MultiAbility * clone() const;
    ~MultiAbility();
};

//Generic Activated Ability

class GenericActivatedAbility: public ActivatedAbility, public NestedAbility
{
public:
    MTGGameZone * activeZone;
    string newName;

    GenericActivatedAbility(GameObserver* observer, string newName,string castRestriction,int _id, MTGCardInstance * card, MTGAbility * a, ManaCost * _cost, string limit = "",MTGAbility * sideEffects = NULL,string usesBeforeSideEffects = "",
            int restrictions = 0, MTGGameZone * dest = NULL);
    GenericActivatedAbility(const GenericActivatedAbility& other);
    int resolve();
    const string getMenuText();
    int isReactingToClick(MTGCardInstance * card, ManaCost * mana = NULL);
    void Update(float dt);
    int testDestroy();
    GenericActivatedAbility * clone() const;
    ~GenericActivatedAbility();

};

//place a card in a specifc position of owners library from the top
class AALibraryPosition: public ActivatedAbility
{
public:
    AALibraryPosition(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL, unsigned int _position = 1);
    MTGAbility * andAbility;
    int resolve();
    unsigned int position;
    const string getMenuText();
    AALibraryPosition * clone() const;
    ~AALibraryPosition();
};

//place a card on the bottom of owners library
class AALibraryBottom: public ActivatedAbility
{
public:
    AALibraryBottom(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL);
    MTGAbility * andAbility;
    int resolve();
    const string getMenuText();
    AALibraryBottom * clone() const;
    ~AALibraryBottom();
};

//Copier. ActivatedAbility
class AACopier: public ActivatedAbility
{
public:
    bool isactivated;
    string options;
    vector<MTGAbility *> currentAbilities;
    MTGAbility * andAbility;
    AACopier(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL, string optionsList = "");
    int resolve();
    const string getMenuText();
    AACopier * clone() const;
    ~AACopier();
};
//phaseout
class AAPhaseOut: public ActivatedAbility
{
public:
    AAPhaseOut(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAPhaseOut * clone() const;
};
//AAImprint
class AAImprint: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    bool faceDown; //"imprint facedown": exile it face down (hideaway)
    AAImprint(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAImprint * clone() const;
    ~AAImprint();
};
//AAHaunt
class AAHaunt: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    AAHaunt(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAHaunt * clone() const;
    ~AAHaunt();
};
//AATrain
class AATrain: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    AATrain(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AATrain * clone() const;
    ~AATrain();
};
//AAConjure
class AAConjure: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    string cardNamed;
    string cardZone;
    MTGCardInstance * theNamedCard;
    AAConjure(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, ManaCost * _cost, string _namedCard, string _cardZone);
    MTGCardInstance * makeCard();
    int resolve();
    const string getMenuText();
    AAConjure * clone() const;
    ~AAConjure();
};
//AAForetell
class AAForetell: public ActivatedAbility
{
public:
    AAForetell(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAForetell * clone() const;
};
//cloning...this makes a token thats a copy of the target.
class AACloner: public ActivatedAbility
{
public:
    int who;
    string with;
    string types;
    string options;
    bool battleReady;
    list<int> awith;
    list<int> colors;
    list<int> typesToAdd;
    MTGAbility * andAbility;

    AACloner(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target = NULL, ManaCost * _cost = NULL, int who = 0,
            string abilitiesStringList = "", string typeslist = "", string optionsList = "");
    int resolve();
    const string getMenuText();
    virtual ostream& toString(ostream& out) const;
    AACloner * clone() const;
    ~AACloner();
};

// AAMover
class AAMover: public ActivatedAbility
{
public:
    bool necro;
    string destination;
    MTGAbility * andAbility;
    string named;
    bool undying;
    bool persist;
    AAMover(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, string dest,string _name, ManaCost * _cost = NULL, bool undying = false, bool persist = false);
    MTGGameZone * destinationZone(Targetable * target = NULL);
    int resolve();
    string overrideNamed(string destination = "");
    const string getMenuText();
    const char * getMenuText(TargetChooser * fromTc);
    AAMover * clone() const;
    ~AAMover();
};

// AARandomMover
class AARandomMover: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    string abilityTC;
    string fromZone;
    string toZone;
    AARandomMover(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, string tcs, string from, string to);
    MTGGameZone * destinationZone(Targetable * target = NULL,string zone = "");
    int resolve();
    const string getMenuText();
    AARandomMover * clone() const;
    ~AARandomMover();
};

// AAAtRandom: atrandom(<cards>) <effect> - apply <effect> to one card chosen at random among
// every card in play that <cards> matches (both battlefields). The chosen card is kept in
// source->storedCard, so a later part of the same line can read storedmanacost etc. (Yule Ooze).
class AAAtRandom: public ActivatedAbility
{
public:
    MTGAbility * effect;
    string abilityTC;
    AAAtRandom(GameObserver* observer, int _id, MTGCardInstance * _source, string tcs, MTGAbility * effect);
    int resolve();
    const string getMenuText();
    AAAtRandom * clone() const;
    ~AAAtRandom();
};

//-----------------------------------------------------------------------------------------------

class AABuryCard: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    string menu;
    AABuryCard(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target);
    int resolve();
    const string getMenuText();
    AABuryCard * clone() const;
    ~AABuryCard();
};

class AADestroyCard: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    AADestroyCard(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target);
    int resolve();
    const string getMenuText();
    AADestroyCard * clone() const;
    ~AADestroyCard();
};

class AASacrificeCard: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    bool isExploited;
    AASacrificeCard(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target);
    int resolve();
    const string getMenuText();
    AASacrificeCard * clone() const;
    ~AASacrificeCard();
};

class AADiscardCard: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    AADiscardCard(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target);
    int resolve();
    const string getMenuText();
    AADiscardCard * clone() const;
    ~AADiscardCard();
};

/* Generic Target Ability */
class GenericTargetAbility: public TargetAbility
{

public:
    int limitPerTurn;
    string limit;
    int counters;
    MTGGameZone * activeZone;
    string newName;
    MTGAbility * sideEffects;
    string usesBeforeSideEffects;
    string tcString;
    MTGAbility * after; //one time, after all the targets
    virtual void reach(CardRefs & refs);
    virtual void forget(const std::set<ActionElement *> & gone);

    bool choice; //no target by the rules, but chosen while something resolves (the card to discard): nobody can act before it happens
    GenericTargetAbility(GameObserver* observer, string newName, string castRestriction, int _id, MTGCardInstance * _source, TargetChooser * _tc, MTGAbility * a, ManaCost * _cost = NULL, string limit = "",MTGAbility * sideEffects = NULL,string usesBeforeSideEffects = "", int restrictions = 0, MTGGameZone * dest = NULL,string tcString ="");
    const string getMenuText();
    ~GenericTargetAbility();
    GenericTargetAbility * clone() const;
    int resolve();
    int isReactingToClick(MTGCardInstance * card, ManaCost * mana = NULL);
    void Update(float dt);
    int testDestroy();

};

//ninjutsu

class ANinja: public ActivatedAbility
{
public:
    bool ninjutsu;
    ANinja(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, bool ninjutsu = true) :
        ActivatedAbility(observer, _id, card), ninjutsu(ninjutsu)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if(!_target)
            return 0;
        MTGCardInstance * newcard = _target;
        Spell * spell = NULL;
        if(_target->currentZone != _target->controller()->game->battlefield){ // If the card is already in play no need to recast a spell (e.g. "Olivia, Crimson Bride").
            if(ninjutsu)
                _target->ninjutsuTurn = game->turn; //before it enters, so its own ETB can ask "sneaked" (Leonardo, Turncoat Kunoichi)
            MTGCardInstance * copy = _target->controller()->game->putInZone(_target, _target->currentZone, source->controller()->game->temp);
            spell = NEW Spell(game, copy);
            spell->resolve();
            newcard = spell->source;
        }
        newcard->summoningSickness = 0;
        newcard->tap();
        newcard->setAttacker(1);
        if(ninjutsu){
            newcard->ninjutsuTurn = game->turn;
            WEvent * e = NEW WEventCardNinja(newcard);
            game->receiveEvent(e);
        }
        SAFE_DELETE(spell);
        return 1;
    }

    const string getMenuText()
    {
        if(ninjutsu)
            return "Ninjutsu";
        return "Ready to Fight";
    }

    ANinja * clone() const
    {
        return NEW ANinja(*this);
    }
};

//remove from combat

class ACombatRemoval: public ActivatedAbility
{
public:
    bool undo; //removefromcombat(undo): it was not allowed to block ("can't block alone"), so what it blocked is not blocked
    ACombatRemoval(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, bool undo = false) :
        ActivatedAbility(observer, _id, card), undo(undo)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (_target)
        {
            if (undo)
                _target->setDefenser(NULL);
            _target->leaveCombat(); //what it blocked stays blocked
            _target->didattacked = 0;
            _target->didblocked = 0;
        }
        return 1;
    }

    const string getMenuText()
    {
        return "Remove From Combat";
    }

    ACombatRemoval * clone() const
    {
        return NEW ACombatRemoval(*this);
    }
};

//Drawer, allows to draw a card for a cost:

class AADrawer: public ActivatedAbilityTP
{
public:
    MTGAbility * andAbility;
    string nbcardsStr;
    bool noReplace;
    AADrawer(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, ManaCost * _cost,string nbcardsStr, int who =
            TargetChooser::UNSET, bool noReplace = false);
    int resolve();
    const string getMenuText();
    AADrawer * clone() const;
    ~AADrawer();
    int getNumCards();
};



class ACastRestriction: public AbilityTP
{
public:
    TargetChooser * restrictionsScope; //a minimalist TargetChooser object describing the cards impacted by the restriction (for example: lands)
    WParsedInt *value; //"maxPerTurn" value
    MaxPerTurnRestriction * existingRestriction; // a pointer to the restriction that is being modified or that has been created (for restriction deletion purpose)
    bool modifyExisting; //if set to true, means we want to modify an existing restriction, otherwise we create a new one
    int zoneId; // identifier of the zone id impacted by the restriction
    Player * targetPlayer; // Reference to the player impacted by the restriction (for restriction deletion purpose)

    ACastRestriction(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, TargetChooser * _restrictionsScope, WParsedInt * _value, bool _modifyExisting, int _zoneId, int who = TargetChooser::UNSET);
    int addToGame();
    int destroy();
    virtual void reach(CardRefs & refs);
    const string getMenuText();
    ACastRestriction * clone() const;
    ~ACastRestriction();
};


/* Trigger doubling: "If an ability of <scope> you control would trigger, that
   ability triggers an additional time" (Harmonic Prodigy, Sanctum of All,
   Panharmonicon...). A passive ability that simply advertises itself in the
   action layer; TriggeredAbility::extraTriggerCount() finds it and fires the
   trigger once more per matching doubler.
   NOTE: this is unrelated to Doubling Season, which doubles a *result* (tokens
   or counters) and is already handled in pure DSL. */
class ATriggerDoubler: public MTGAbility
{
public:
    TargetChooser * doubleScope; //whose triggered abilities get doubled
    //Optional cause(<kind>[:<cards>]): only triggers caused by that kind of event are doubled
    //("If an artifact or creature entering causes a triggered ability ... to trigger").
    enum { CAUSE_ANY, CAUSE_ENTERS, CAUSE_LEAVES, CAUSE_ENTERSORLEAVES, CAUSE_DIES, CAUSE_ATTACKS,
           CAUSE_COMBATDAMAGEPLAYER, CAUSE_DAMAGED, CAUSE_TARGETED, CAUSE_DRAW, CAUSE_LIFEGAIN, CAUSE_FACEUP };
    int causeKind;
    TargetChooser * causeTc; //the card the cause is about (NULL = any)
    //doubletrigger(mytgt): the creature this Equipment/Aura is attached to NOW (Wizard's Staff).
    //"mytgt" as a selector is fixed when the line is parsed, before the card is attached.
    bool scopeIsAttached;

    ATriggerDoubler(GameObserver* observer, int _id, MTGCardInstance * card, TargetChooser * _doubleScope);
    //true when a trigger belonging to triggerSource should fire an extra time. e is the event the
    //trigger fired on (NULL for state/phase triggers); etbCard is set on the enters-the-battlefield path.
    bool doubles(MTGCardInstance * triggerSource, WEvent * e = NULL, MTGCardInstance * etbCard = NULL);
    bool causeMatches(WEvent * e, MTGCardInstance * etbCard);
    const string getMenuText();
    ATriggerDoubler * clone() const;
    ~ATriggerDoubler();
};


class  AInstantCastRestrictionUEOT: public InstantAbilityTP
{
public:
    ACastRestriction * ability;


    AInstantCastRestrictionUEOT(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, TargetChooser * _restrictionsScope, WParsedInt * _value, bool _modifyExisting, int _zoneId, int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AInstantCastRestrictionUEOT * clone() const;
    ~AInstantCastRestrictionUEOT();
};

/*Gives life to target controller*/
class AALifer: public ActivatedAbilityTP
{
public:
    MTGAbility * andAbility;
    string life_s;
    bool siphon;
    AALifer(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target,string life_s, bool siphon = false, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AALifer * clone() const;
    ~AALifer();
    int getLife();
};

/*Player Wins Game*/
class AAWinGame: public ActivatedAbilityTP
{
public:
    string named; //the words of the card for a menu: "Don't pay and lose the game"
    AAWinGame(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, ManaCost * _cost = NULL, int who =
            TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAWinGame * clone() const;
};

/*Changes one of the basic abilities of target
 source : spell
 target : spell target (creature)
 modifier : 1 to add the ability, 0 to remove it
 _ability : Id of the ability, as described in mtgdefinitions
 */
class ABasicAbilityModifier : public MTGAbility
{
public:
    int modifier;
    int ability;
    bool value_before_modification;
    ABasicAbilityModifier(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, int _ability, int _modifier = 1) :
        MTGAbility(observer, _id, _source, _target), modifier(_modifier), ability(_ability)
    {
        aType = MTGAbility::STANDARDABILITYGRANT;
        abilitygranted = ability;
    }

    int addToGame()
    {
        value_before_modification = ((MTGCardInstance *) target)->basicAbilities.test(ability);

        assert(modifier < 2);
        ((MTGCardInstance *) target)->addKeyword(this, ability, modifier > 0);

        return MTGAbility::addToGame();
    }

    int destroy()
    {
         assert(modifier < 2);
        ((MTGCardInstance *) target)->endKeyword(this, ability, value_before_modification);

        return 1;
    }

    const string getMenuText()
    {
        return Constants::MTGBasicAbilities[ability];
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "ABasicAbilityModifier ::: modifier : " << modifier << " ; ability : " << ability
                << " ; value_before_modification : " << value_before_modification << " (";
        return MTGAbility::toString(out) << ")";
    }

    ABasicAbilityModifier * clone() const
    {
        return NEW ABasicAbilityModifier(*this);
    }
};

/*Instants that modifies a basic ability until end of turn */
class AInstantBasicAbilityModifierUntilEOT : public InstantAbility
{
public:
    bool stateBeforeActivation;
    int ability;
    int value;
    AInstantBasicAbilityModifierUntilEOT(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, int _ability, int value)
        : InstantAbility(observer, _id, _source, _target), ability(_ability), value(value)
        {
            aType = MTGAbility::STANDARDABILITYGRANT;
            abilitygranted = ability;
        }

        int addToGame()
        {
            MTGCardInstance * _target = dynamic_cast<MTGCardInstance *>(target);
            if (!_target)
            {
                //Banefire with a player as its target: players have no such abilities, and it wrote where something else was
                target = NULL;
                return InstantAbility::addToGame();
            }
            stateBeforeActivation = _target->basicAbilities.test(ability);

            assert(value < 2);
            _target->addKeyword(this, ability, value > 0);

            return InstantAbility::addToGame();
        }

        const string getMenuText()
        {
            return Constants::MTGBasicAbilities[ability];
        }

    int destroy()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (_target)
            _target->endKeyword(this, ability, stateBeforeActivation);
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "ABasicAbilityModifierUntilEOT ::: stateBeforeActivation : " << stateBeforeActivation << " ability : " << ability
                << " (";
        return InstantAbility::toString(out) << ")";
    }

    AInstantBasicAbilityModifierUntilEOT * clone() const
    {
        return NEW AInstantBasicAbilityModifierUntilEOT(*this);
    }
};

//Alteration of Ability until of turn (Aura)
class ABasicAbilityAuraModifierUntilEOT: public ActivatedAbility
{
public:
    AInstantBasicAbilityModifierUntilEOT * ability;
    ABasicAbilityAuraModifierUntilEOT(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, ManaCost * _cost,
            int _ability, int _value = 1) :
        ActivatedAbility(observer, _id, _source, _cost, 0)
    {
        target = _target;
        ability = NEW AInstantBasicAbilityModifierUntilEOT(observer, _id, _source, _target, _ability, _value);
        aType = MTGAbility::STANDARDABILITYGRANT;
        abilitygranted = _ability;
    }

    int isReactingToClick(MTGCardInstance *, ManaCost *)
    {
        //The upper level "GenericTargetAbility" takes care of the click so we always return 0 here
        return 0;
    }

    int resolve()
    {
        MTGAbility * a = ability->clone();
        a->target = target;
        a->addToGame();
        return 1;
    }

    int addToGame()
    {
        resolve();
        return ActivatedAbility::addToGame();
    }

    const string getMenuText()
    {
        return ability->getMenuText();
    }

    ABasicAbilityAuraModifierUntilEOT * clone() const
    {
        ABasicAbilityAuraModifierUntilEOT * a = NEW ABasicAbilityAuraModifierUntilEOT(*this);
        a->ability = ability->clone();
        return a;
    }

    ~ABasicAbilityAuraModifierUntilEOT()
    {
        SAFE_DELETE(ability);
    }
};

/*Gives life each time a spell matching CardDescriptor's criteria are match . Optionnal manacost*/
class ASpellCastLife: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(lastUsedOn);
        refs.add(lastChecked);
    }
    CardDescriptor trigger;
    ManaCost * cost;
    int life;
    MTGCardInstance * lastUsedOn;
    MTGCardInstance * lastChecked;
    ASpellCastLife(GameObserver* observer, int id, MTGCardInstance * _source, CardDescriptor _trigger, ManaCost * _cost, int _life) :
        MTGAbility(observer, id, _source), trigger(_trigger), cost(_cost), life(_life), lastUsedOn(NULL), lastChecked(NULL)
    {
        aType = MTGAbility::LIFER;
    }
    ASpellCastLife(GameObserver* observer, int id, MTGCardInstance * _source, int color, ManaCost * _cost, int _life) :
        MTGAbility(observer, id, _source), cost(_cost), life(_life), lastUsedOn(NULL), lastChecked(NULL)
    {
        trigger.setColor(color);
    }

    int isReactingToClick(MTGCardInstance * _card, ManaCost * = NULL)
    {
        if (_card == source && game->currentlyActing()->game->inPlay->hasCard(source))
        {
            if (game->currentlyActing()->getManaPool()->canAfford(cost,_card->has(Constants::ANYTYPEOFMANAABILITY)))
            {
                Interruptible * laststackitem = game->mLayers->stackLayer()->getAt(-1);
                if (laststackitem && laststackitem->type == ACTION_SPELL)
                {
                    Spell * spell = (Spell*) laststackitem;
                    if (spell->source != lastUsedOn && trigger.match(spell->source))
                    {
                        lastChecked = spell->source;
                        return 1;
                    }
                }
            }
        }
        return 0;
    }

    int reactToClick(MTGCardInstance * _card)
    {
        if (!isReactingToClick(_card)) return 0;
        game->currentlyActing()->getManaPool()->pay(cost);
        if(!game->currentlyActing()->inPlay()->hasAbility(Constants::CANTCHANGELIFE))
            game->currentlyActing()->life += life;
        lastUsedOn = lastChecked;
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "ASpellCastLife ::: trigger : ? " // << trigger
                << " ; cost : " << cost << " ; life : " << life << " ; lastUsedOn : " << lastUsedOn << " ; lastChecked : "
                << lastChecked << " (";
        return MTGAbility::toString(out) << ")";
    }

    ASpellCastLife * clone() const
    {
        return NEW ASpellCastLife(*this);
    }

    ~ASpellCastLife()
    {
        SAFE_DELETE(cost);
    }

};

//Allows to untap at any moment for an amount of mana
class AUnBlocker: public MTGAbility
{
public:
    ManaCost * cost;
    AUnBlocker(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, ManaCost * _cost) :
        MTGAbility(observer, id, _source, _target), cost(_cost)
    {
    }

    int isReactingToClick(MTGCardInstance * _card, ManaCost * = NULL)
    {
        if (_card == target && game->currentlyActing()->game->inPlay->hasCard(source) && _card->isTapped())
        {
            if (game->currentlyActing()->getManaPool()->canAfford(cost,_card->has(Constants::ANYTYPEOFMANAABILITY)))
            {
                return 1;
            }
        }
        return 0;
    }

    int reactToClick(MTGCardInstance * _card)
    {
        if (!isReactingToClick(_card)) return 0;
        game->currentlyActing()->getManaPool()->pay(cost);
        _card->attemptUntap();
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AUnBlocker ::: cost : " << cost << " (";
        return MTGAbility::toString(out) << ")";
    }

    AUnBlocker * clone() const
    {
        return NEW AUnBlocker(*this);
    }

};

//Protection From (creature/aura)
class AProtectionFrom: public MTGAbility
{
public:
    TargetChooser * fromTc;
    string tcstr;
    AProtectionFrom(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, TargetChooser *fromTc,string tcstr) :
        MTGAbility(observer, id, _source, _target), fromTc(fromTc),tcstr(tcstr)
    {

    }

    int addToGame()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        _target->addProtection(fromTc);
        return MTGAbility::addToGame();
    }

    int destroy()
    {
        ((MTGCardInstance *) target)->removeProtection(fromTc);
        return 1;
    }

    const string getMenuText()
    {
        setMenuText("Protection from " + tcstr);
        return menuText;
    }
    
    AProtectionFrom * clone() const
    {
        AProtectionFrom * a = NEW AProtectionFrom(*this);
        a->fromTc = fromTc->clone();
        return a;
    }

    ~AProtectionFrom()
    {
        SAFE_DELETE(fromTc);
    }

};

//cant be target of...
class ACantBeTargetFrom: public MTGAbility
{
public:
    TargetChooser * fromTc;
    ACantBeTargetFrom(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, TargetChooser *fromTc) :
        MTGAbility(observer, id, _source, _target), fromTc(fromTc)
    {

    }

    int addToGame()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        _target->addCantBeTarget(fromTc);
        return MTGAbility::addToGame();
    }

    int destroy()
    {
        ((MTGCardInstance *) target)->removeCantBeTarget(fromTc);
        return 1;
    }

    ACantBeTargetFrom * clone() const
    {
        ACantBeTargetFrom * a = NEW ACantBeTargetFrom(*this);
        a->fromTc = fromTc->clone();
        return a;
    }

    ~ACantBeTargetFrom()
    {
        SAFE_DELETE(fromTc);
    }

};
//Can't be blocked by...
class ACantBeBlockedBy: public MTGAbility
{
public:
    TargetChooser * fromTc;
    ACantBeBlockedBy(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, TargetChooser *fromTc) :
        MTGAbility(observer, id, _source, _target), fromTc(fromTc)
    {

    }

    int addToGame()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        _target->addCantBeBlockedBy(fromTc);
        return MTGAbility::addToGame();
    }

    int destroy()
    {
        ((MTGCardInstance *) target)->removeCantBeBlockedBy(fromTc);
        return 1;
    }

    ACantBeBlockedBy * clone() const
    {
        ACantBeBlockedBy * a = NEW ACantBeBlockedBy(*this);
        a->fromTc = fromTc->clone();
        return a;
    }

    ~ACantBeBlockedBy()
    {
        SAFE_DELETE(fromTc);
    }

};
//cant be the blocker of targetchooser
//Can't be blocked by...
class ACantBeBlockerOf: public MTGAbility
{
public:
    TargetChooser * fromTc;
    bool thisCard;
    ACantBeBlockerOf(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, TargetChooser *fromTc, bool aThis) :
        MTGAbility(observer, id, _source, _target), fromTc(fromTc),thisCard(aThis)
    {

    }

        int addToGame()
        {
            MTGCardInstance * _target = (MTGCardInstance *) target;
            if(!thisCard)
                _target->addCantBeBlockerOf(fromTc);
            else
                _target->addCantBeBlockerOfCard((MTGCardInstance*)source);
            return MTGAbility::addToGame();
        }

        int destroy()
        {
            if(!thisCard)
                ((MTGCardInstance *) target)->removeCantBeBlockerOf(fromTc);
            else
                ((MTGCardInstance *) target)->removeCantBeBlockerOfCard((MTGCardInstance*)source);
            return 1;
        }

    ACantBeBlockerOf * clone() const
    {
        ACantBeBlockerOf * a = NEW ACantBeBlockerOf(*this);
        if(fromTc)
            a->fromTc = fromTc->clone();
        return a;
    }

    ~ACantBeBlockerOf()
    {
        SAFE_DELETE(fromTc);
    }

};
//Alteration of Power and Toughness  (enchantments)
class APowerToughnessModifier: public MTGAbility
{
public:
    WParsedPT * wppt;
    string PT;
    bool nonstatic;
    bool cda;
    int triggers;
    //"until your next turn" (uynt): ends when its controller's next turn begins, not at end of
    //turn and not when the source leaves (Oko, Lorwyn Liege +1). Added by PTInstant through a
    //GenericAbilityMod, which leaves the removal to this testDestroy.
    bool uynt;
    int uyntTurn;
    int uyntControllerId;
    APowerToughnessModifier(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, WParsedPT * wppt,string PT, bool nonstatic) :
        MTGAbility(observer, id, _source, _target), wppt(wppt),PT(PT),nonstatic(nonstatic)
    {
        aType = MTGAbility::STANDARD_PUMP;
        cda = PT.find("cdaactive") != string::npos;
        triggers = 0;
        uynt = false;
        uyntTurn = 0;
        uyntControllerId = 0;
    }
    int testDestroy()
    {
        if (!uynt)
            return MTGAbility::testDestroy();
        if (game->turn > uyntTurn && game->currentPlayer->getId() == uyntControllerId)
            return 1;
        if (!target || !game->isInPlay((MTGCardInstance *) target))
            return 1;
        return 0;
    }
    
    void Update(float)
    {
        if(!nonstatic)
            return;
        if(game)
        {//bypass
            if(game->OpenedDisplay && (game->players[0]->game->reveal->cards.size()||game->players[1]->game->reveal->cards.size()))
                return;
        }
        if(source->isToken && !source->isInPlay(game) && cda)
        {
            this->forceDestroy = 1;
            return;
        }
        if (newPhase == MTG_PHASE_AFTER_EOT)
        {
            triggers = 0;
        }
        if(!cda || (cda && (((MTGCardInstance *) target)->isSettingBase < 1)))
        {
            if(((MTGCardInstance *) target)->isSwitchedPT)
                ((MTGCardInstance *) target)->switchPT(false);//revert

            ((MTGCardInstance *) target)->power -= wppt->power.getValue();
            ((MTGCardInstance *) target)->addToToughness(-wppt->toughness.getValue());
            if(PT.size())
                {
                    SAFE_DELETE(wppt);
                    char buffer[4];
                    sprintf(buffer, "%i", triggers);
                    string trg;
                    trg.append(buffer);
                    if(PT.find("numofactivation") != string::npos){
                        size_t pos = PT.find("numofactivation");
                        if(pos != string::npos)
                            PT.replace(pos, 15, trg);
                    }
                    if(PT.find("numofactivation") != string::npos){
                        size_t pos = PT.find("numofactivation");
                        if(pos != string::npos)
                            PT.replace(pos, 15, trg);
                    }
                    if(cda)
                        wppt = NEW WParsedPT(cReplaceString(PT, " cdaactive", ""),NULL,(MTGCardInstance *) source);
                    else
                        wppt = NEW WParsedPT(cReplaceString(PT, " nonstatic", ""),NULL,(MTGCardInstance *) source);
                }
            MTGCardInstance * _target = (MTGCardInstance *) target;
            _target->power += wppt->power.getValue();
            _target->addToToughness(wppt->toughness.getValue());

            if(_target->isSwitchedPT)
                _target->switchPT(true);//reaapply
        }
        if(cda)
        {//update but not apply
            if(PT.size())
                {
                    SAFE_DELETE(wppt);
                    char buffer[4];
                    sprintf(buffer, "%i", triggers);
                    string trg;
                    trg.append(buffer);
                    if(PT.find("numofactivation") != string::npos){
                        size_t pos = PT.find("numofactivation");
                        if(pos != string::npos)
                            PT.replace(pos, 15, trg);
                    }
                    if(PT.find("numofactivation") != string::npos){
                        size_t pos = PT.find("numofactivation");
                        if(pos != string::npos)
                            PT.replace(pos, 15, trg);
                    }
                    if(cda)
                        wppt = NEW WParsedPT(cReplaceString(PT, " cdaactive", ""),NULL,(MTGCardInstance *) source);
                    else
                        wppt = NEW WParsedPT(cReplaceString(PT, " nonstatic", ""),NULL,(MTGCardInstance *) source);
                }
            ((MTGCardInstance *) target)->origpower = wppt->power.getValue();
            ((MTGCardInstance *) target)->origtoughness = (wppt->toughness.getValue() + ((MTGCardInstance *) target)->life)-((MTGCardInstance *) target)->life;//what?
        }
    }
    int addToGame()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if(PT.size())
        {
            SAFE_DELETE(wppt);
            char buffer[4];
            sprintf(buffer, "%i", triggers);
            string trg;
            trg.append(buffer);
            if(PT.find("numofactivation") != string::npos){
                size_t pos = PT.find("numofactivation");
                if(pos != string::npos)
                    PT.replace(pos, 15, trg);
            }
            if(PT.find("numofactivation") != string::npos){
                size_t pos = PT.find("numofactivation");
                if(pos != string::npos)
                    PT.replace(pos, 15, trg);
            }
            if(cda)
                wppt = NEW WParsedPT(cReplaceString(PT, " cdaactive", ""),NULL,(MTGCardInstance *) source);
            else
                wppt = NEW WParsedPT(cReplaceString(PT, " nonstatic", ""),NULL,(MTGCardInstance *) source);
        }
        if(cda)
        {//Characteristic-defining abilities
            if(_target->isSwitchedPT)
            {
                _target->switchPT(false);
                _target->cdaPT(wppt->power.getValue(),wppt->toughness.getValue());
                _target->switchPT(true);
            }
            else
                _target->cdaPT(wppt->power.getValue(),wppt->toughness.getValue());

            _target->isCDA = true;
        }
        else
        {
            if(_target->isSwitchedPT)
            {
                _target->switchPT(false);
                _target->addptbonus(wppt->power.getValue(),wppt->toughness.getValue());
                _target->switchPT(true);
            }
            else
                _target->addptbonus(wppt->power.getValue(),wppt->toughness.getValue());
        }
        if (uynt)
        {
            uyntTurn = game->turn;
            uyntControllerId = source->controller()->getId();
        }
        if(_target->has(Constants::INDESTRUCTIBLE) && wppt->toughness.getValue() < 0 && _target->toughness <= 0)
            _target->toGrave(true); // The indestructible creatures can have different destination zone after death.

        return MTGAbility::addToGame();
    }
    int destroy()
    {
        if(cda)
        {
            /*??Do Nothing??*/;
        }
        else
        {
            MTGCardInstance * card = (MTGCardInstance *) target;
            if (card->isSwitchedPT)
                card->switchPT(false);
            card->removeptbonus(wppt->power.getValue(),wppt->toughness.getValue());
            if (card->isSwitchedPT)
                card->switchPT(true);
        }
        return 1;
    }
    const string getMenuText()
    {                
        if(PT.size())
        {
            SAFE_DELETE(wppt);
            char buffer[4];
            sprintf(buffer, "%i", triggers);
            string trg;
            trg.append(buffer);
            if(PT.find("numofactivation") != string::npos){
                size_t pos = PT.find("numofactivation");
                if(pos != string::npos)
                    PT.replace(pos, 15, trg);
            }
            if(PT.find("numofactivation") != string::npos){
                size_t pos = PT.find("numofactivation");
                if(pos != string::npos)
                    PT.replace(pos, 15, trg);
            }
            if(cda)
                wppt = NEW WParsedPT(cReplaceString(PT, " cdaactive", ""),NULL,(MTGCardInstance *) source);
            else
                wppt = NEW WParsedPT(cReplaceString(PT, " nonstatic", ""),NULL,(MTGCardInstance *) source);
        }
        sprintf(menuText, "%i/%i", wppt->power.getValue(), wppt->toughness.getValue());
        return menuText;
    }
    APowerToughnessModifier * clone() const
    {
        APowerToughnessModifier * a = NEW APowerToughnessModifier(*this);
        a->wppt = NEW WParsedPT(*(a->wppt));
        return a;
    }
    ~APowerToughnessModifier()
    {
        delete (wppt);
    }
};

class GenericInstantAbility: public InstantAbility, public NestedAbility
{
public:
    GenericInstantAbility(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, MTGAbility * ability) :
        InstantAbility(observer, _id, _source, _target), NestedAbility(ability)
    {
        ability->target = _target;
    }

    int addToGame()
    {
        if(!ability)
            return 1; //Fix a possible crash on mutate cards.
        ability->forceDestroy = -1;
        ability->target = target; //Might have changed since initialization
        ability->addToGame();
        return InstantAbility::addToGame();
    }

    int destroy();

    GenericInstantAbility * clone() const
    {
        GenericInstantAbility * a = NEW GenericInstantAbility(*this);
        a->ability = ability->clone();
        return a;
    }

    ~GenericInstantAbility()
    {
        SAFE_DELETE(ability);
    }
};

//this generic ability assumes that what is added will take care of its own removel.
class GenericAbilityMod: public InstantAbility, public NestedAbility
{
public:
    //Explicit emblems (issue #23): set when the line was  emblem("rules text")
    //<effect> . resolve() then drops a "<source> Emblem" card carrying that text
    //into the controller's command zone (the "C" box) so the emblem is visible.
    //Permanent by nature, so the card just persists (no lifetime hook). Multiple
    //activations make multiple cards (emblems aren't unique).
    bool isEmblem;
    MTGCardInstance * emblemSource;
    string emblemText;
    string emblemSuffix;   //picture id = <source id><suffix>; "99" unless emblem("text",tnum.N)
    bool emblemUntilEOT;   //the effect is ueot: the shown card leaves the command zone at end of turn
    //An emblem line's effect always lands on the hidden rules card (its source). A wrapper such
    //as "ifnot paid(flashback) then emblem ..." re-points target at the spell, which put Insult
    //// Injury's triggers on the spell itself (wagic#39).
    bool onRulesCard;
    bool emblem; //upstream: what it gives belongs to the player (the fork does this through onRulesCard)
    GenericAbilityMod(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, MTGAbility * ability) :
      InstantAbility(observer, _id, _source,_target), NestedAbility(ability), isEmblem(false), emblemSource(NULL), emblemSuffix("99"), emblemUntilEOT(false), onRulesCard(false), emblem(false)
      {
          ability->target = _target;
      }

      int addToGame()
      {
          InstantAbility::addToGame();
          return 1;
      }

      int resolve()
      {
          if (emblem) //a trigger puts its card here
              target = &game->ExtraRules[source->controller() == game->players[1] ? 1 : 0];
          MTGAbility * toAdd = ability->clone();
          toAdd->forceDestroy = -1;
          toAdd->target = onRulesCard ? (Targetable *) source : target;
          if(toAdd->getActionTc())
          {
              toAdd->reactToTargetClick(source);
              return 1;
          }
          toAdd->addToGame();
          //Emblem (issue #23): drop a "<source> Emblem" card carrying the
          //rules text into the controller's command zone (the "C" box). Only
          //explicitly-marked emblems reach here. Permanent => the card simply
          //persists (no removal hook). Type Emblem => never castable
          //(MTGPutInPlayRule guard).
          if (isEmblem && emblemSource)
          {
              Player * ctrl = emblemSource->controller();
              if (ctrl)
              {
                  Token * tok = NEW Token(emblemSource->name + " Emblem", emblemSource, 0, 0);
                  tok->addType(Subtypes::TYPE_EMBLEM);
                  if (!emblemText.empty())
                      tok->setText(emblemText);
                  //The Token ctor copies the source's (negated) id, which
                  //collides with whatever other token the same source card
                  //also creates. Disambiguate the same way tnum. does for
                  //regular tokens (AllAbilities.h ATokenCreator): append a
                  //fixed suffix to the source's own id and reparse, keeping
                  //the emblem's id in the same numeric neighborhood as
                  //whichever set-printing generated it (#23).
                  {
                      ostringstream emblemIdStr;
                      emblemIdStr << abs(tok->getId());
                      string customEmblemId = emblemIdStr.str() + emblemSuffix;
                      WParsedInt newEmblemId(customEmblemId, NULL, emblemSource);
                      tok->setMTGId(-newEmblemId.getValue());
                  }
                  tok->owner = ctrl;
                  tok->isToken = 1;
                  //"This turn" marker: MTGUnearthRule's end-of-turn sweep takes Emblem cards
                  //carrying unearth out of the command zone (wagic#39).
                  if (emblemUntilEOT)
                      tok->basicAbilities[(int)Constants::UNEARTH] = 1;
                  ctrl->game->commandzone->addCard(tok);
              }
          }
          return 1;
      }

      const string getMenuText()
      {
          return ability->getMenuText();
      }

      GenericAbilityMod * clone() const
      {
          GenericAbilityMod * a = NEW GenericAbilityMod(*this);
          a->ability = ability->clone();
          return a;
      }

      ~GenericAbilityMod()
      {
          SAFE_DELETE(ability);
      }
};
//generic addtogame
class GenericAddToGame: public InstantAbility, public NestedAbility
{
public:
    GenericAddToGame(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, MTGAbility * ability) :
      InstantAbility(observer, _id, _source,_target), NestedAbility(ability)
      {
          ability->target = _target;
      }

      int addToGame()
      {
          InstantAbility::addToGame();
          return 1;
      }

      int resolve()
      {
          MTGAbility * toAdd = ability->clone();
          toAdd->target = target;
          if(toAdd->getActionTc())
              return toAdd->reactToTargetClick(source);
          return toAdd->addToGame();
      }

      const string getMenuText()
      {
          return ability->getMenuText();
      }

      GenericAddToGame * clone() const
      {
          GenericAddToGame * a = NEW GenericAddToGame(*this);
          a->ability = ability->clone();
          return a;
      }

      ~GenericAddToGame()
      {
          SAFE_DELETE(ability);
      }
};
//Circle of Protections
class ACircleOfProtection: public TargetAbility
{
protected:
    map<ReplacementEffect*, int> current;
public:
    ACircleOfProtection(GameObserver* observer, int _id, MTGCardInstance * source, int _color) :
        TargetAbility(observer, _id, source, NEW SpellOrPermanentTargetChooser(source->owner->getObserver(), source, _color), NEW ManaCost(), 0)
    {
        getCost()->add(Constants::MTG_COLOR_ARTIFACT, 1);
        tc->targetter = NULL; //Circle of Protection doesn't use the word "source"
    }

    int resolve()
    {
        MTGCardInstance * _target = NULL;
        if (!(_target = tc->getNextCardTarget()))
        {
            Spell * starget = tc->getNextSpellTarget();
            if (starget) //neither a card nor a spell: it is gone
                _target = starget->source;
        }
        if (!_target) return 0;
        REDamagePrevention * re = NEW REDamagePrevention(this, NEW CardTargetChooser(game, _target, NULL), NEW PlayerTargetChooser(game, 0, 1,
                source->controller()));
        current[re] = 1;
        game->replacementEffects->add(re);
        return 1;
    }

    void clear()
    {
        for (map<ReplacementEffect*, int>::iterator it = current.begin(); it != current.end(); it++)
        {
            ReplacementEffect* re = (*it).first;
            game->replacementEffects->remove(re);
            delete re;
        }
        current.clear();
    }

    void Update(float dt)
    {
        if (newPhase != currentPhase && newPhase == MTG_PHASE_UNTAP) clear();
        TargetAbility::Update(dt);
    }

    ~ACircleOfProtection()
    {
        clear();
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "ACircleOfProtection ::: (";
        return TargetAbility::toString(out) << ")";
    }
    ACircleOfProtection * clone() const
    {
        return NEW ACircleOfProtection(*this);
    }
};

//Basic regeneration mechanism for a Mana cost
class AStandardRegenerate: public ActivatedAbility
{
public:
    AStandardRegenerate(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, ManaCost * _cost = NULL) :
        ActivatedAbility(observer, _id, _source, _cost, 0)
    {
        target = _target;
        aType = MTGAbility::STANDARD_REGENERATE;
    }

    int resolve()
    {

        MTGCardInstance * _target = (MTGCardInstance *) target;
        _target->regenerate();
        return 1;
    }

    const string getMenuText()
    {
        return "Regenerate";
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AStandardRegenerate ::: (";
        return ActivatedAbility::toString(out) << ")";
    }
    AStandardRegenerate * clone() const
    {
        return NEW AStandardRegenerate(*this);
    }
};

//Aura Enchantments that provide controller of target life or damages at a given phase of their turn
class ARegularLifeModifierAura: public MTGAbility
{
public:
    int life;
    int phase;
    int onlyIfTargetTapped;
    ARegularLifeModifierAura(GameObserver* observer, int id, MTGCardInstance * _source, MTGCardInstance * _target, int _phase, int _life,
            int _onlyIfTargetTapped = 0) :
        MTGAbility(observer, id, _source, _target), life(_life), phase(_phase), onlyIfTargetTapped(_onlyIfTargetTapped)
    {
    }

    void Update(float)
    {
        if (newPhase != currentPhase && newPhase == phase && game->currentPlayer == ((MTGCardInstance *) target)->controller())
        {
            if ((!onlyIfTargetTapped || ((MTGCardInstance *) target)->isTapped()) && (!game->currentPlayer->inPlay()->hasAbility(Constants::CANTCHANGELIFE)))
            {
                if (life > 0)
                {
                    game->currentPlayer->life += life;
                }
                else
                {
                    game->mLayers->stackLayer()->addDamage(source, game->currentPlayer, -life);
                }
            }
        }
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "ARegularLifeModifierAura ::: life : " << life << " ; phase : " << phase << " ; onlyIfTargetTapped : "
                << onlyIfTargetTapped << " (";
        return MTGAbility::toString(out) << ")";
    }
    ARegularLifeModifierAura * clone() const
    {
        return NEW ARegularLifeModifierAura(*this);
    }
};
//Generic Kird Ape
class AAsLongAs: public ListMaintainerAbility, public NestedAbility
{
public:
    MTGAbility * a;
    int includeSelf;
    int mini, maxi;
    bool miniFound, maxiFound, compareZone;
    int amount[2];
    AAsLongAs(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, TargetChooser * _tc, int _includeSelf,
        MTGAbility * ability, int mini = 0, int maxi = 0, bool miniFound = false, bool maxiFound = false, bool compareZone = false) :
    ListMaintainerAbility(observer, _id, _source, _target), NestedAbility(ability), mini(mini), maxi(maxi),miniFound(miniFound),maxiFound(maxiFound),compareZone(compareZone)
    {
        for (int j = 0; j < 2; j++)
            amount[j] = 0;
        tc = _tc;
        includeSelf = _includeSelf;
        tc->targetter = NULL;
        ability->source = source;
        ability->target = target;
        a = NULL;
    }

    void Update(float dt)
    {
        ListMaintainerAbility::Update(dt);
        if(!ability->oneShot) {
            SorterFunction();
        }
    }

    void findMatchingAmount()
    {
        int Value = 0;
        for (int i = 0; i < 2; i++)
        {
            Player * p = game->players[i];
            MTGGameZone * zones[] = { p->game->inPlay, p->game->graveyard, p->game->hand, p->game->library, p->game->exile, p->game->commandzone, p->game->sideboard };
            for (int k = 0; k < 7; k++)
            {
                MTGGameZone * zone = zones[k];
                Value = zone->countByCanTarget(tc);
            }
            amount[i] = Value;
        }
    }

    int SorterFunction()
    {
        updateTargets();
        int size = 0;
        size = (int) cards.size();
        if(compareZone)
            findMatchingAmount();
        //compare like tc zones to find a matching amount.
        //if any player has less/more of Tc targetable cards, ability is valid.
        /////////////////DO NOT REFACTOR THIS SECTION/////////////////////////////////////////
        //these were seperated becuase previous methods were far too confusing to understand//
        //////////////////////////////////////////////////////////////////////////////////////
        if (miniFound)
        {
            if (size > mini || (compareZone && (amount[0] > mini || amount[1] > mini))) 
            {
                addAbilityToGame();
            }
            else
            {
                removeAbilityFromGame();
            }
        }
        if (maxiFound)
        {
            if (size < maxi || (compareZone && (amount[0] < maxi || amount[1] < maxi))) 
            {
                addAbilityToGame();
            }
            else
            {
                removeAbilityFromGame();
            }
        }
        /////////////////////////////////////////////////////////////////////////
        cards.clear();
        players.clear();
        return 1;
    }

    int canBeInList(MTGCardInstance * card)
    {
        if(card->isPhased || source->isPhased)
            return 0;
        if ((includeSelf || card != source) && tc->canTarget(card)) 
            return 1;

        return 0;
    }
    //////////resolve is used when the aslongas is nested, or used on instants and sorceries/////////
    int resolve()
    {
        SorterFunction();
        if (ability->oneShot)
        {
            a = NULL; //allows to call the effect several times
        }
        return 1;
    }

    int addAbilityToGame()
    {
        if (a) return 0;
        a = ability->clone();
        if (a->oneShot)
        {
            a->resolve();
            SAFE_DELETE(a);
        }
        else
        {
            a->addToGame();
        }
        return 1;
    }

    int removeAbilityFromGame()
    {
        if (!a) return 0;
        game->removeObserver(a);
        a = NULL;
        return 1;
    }

    virtual void forget(const std::set<ActionElement *> & gone)
    {
        ListMaintainerAbility::forget(gone);
        if (a && gone.find(a) != gone.end())
            a = NULL;
    }

    int destroy()
    {
        removeAbilityFromGame(); //"this(A) aslongas(X) EFFECT": without A there is no EFFECT either
        return ListMaintainerAbility::destroy();
    }
    /////////////////section required/////////////////////
    int added(MTGCardInstance *)
    {
        return 1;
    }
    int added(Player *)
    {
        return 1;
    }
    int removed(MTGCardInstance *)
    {
        return 1;
    }
    ///////////////////////////////////////////////////////
    ~AAsLongAs()
    {
        SAFE_DELETE(ability);
    }

    const string getMenuText()
    {
        if(ability)
        {
            return ability->getMenuText();
        }
        else
        {
            return "Ability";
        }
    }

    AAsLongAs * clone() const
    {
        AAsLongAs * a = NEW AAsLongAs(*this);
        a->ability = ability->clone();
        return a;
    }
};

void untilTurnOf(MTGAbility * a, Player * p);

//Lords (Merfolk lord...) give power and toughness to OTHER creatures of their type, they can give them special abilities, regeneration
//"All creatures ... until your next turn": puts it into the game, where it ends by itself. false: a lasts for something else
bool addUntilNextTurn(MTGAbility * a, MTGCardInstance * source);

class ALord: public ListMaintainerAbility, public NestedAbility
{
public:
    int includeSelf;
    map<Damageable *, MTGAbility *> abilities;
    bool lastsForever; //one-shot all(...) whose continuous effect has no end of turn
    virtual void forget(const std::set<ActionElement *> & gone)
    {
        MTGAbility::forget(gone);
        forgetIn(abilities, gone);
    }

    ALord(GameObserver* observer, int _id, MTGCardInstance * card, TargetChooser * _tc, int _includeSelf, MTGAbility * a) :
        ListMaintainerAbility(observer, _id, card), NestedAbility(a)
    {
        tc = _tc;
        tc->targetter = NULL;
        includeSelf = _includeSelf;
        lastsForever = false;
        if(ability->aType == MTGAbility::STANDARD_PREVENT)
            aType = MTGAbility::STANDARD_PREVENT;
    }
     
    //returns true if it is me who created ability a attached to Damageable d
    bool isParentOf(Damageable * d, MTGAbility * a)
    {
        if (abilities.find(d) != abilities.end())
            return (abilities[d] == a);
        return false;
    }

    int canBeInList(Player *p)
    {
        if (tc->canTarget(p)) return 1;
        return 0;
    }

    int canBeInList(MTGCardInstance * card)
    {
        if(card->isPhased || source->isPhased)
        {
            removed(card);
            return 0;
        }
        if ((includeSelf || card != source) && tc->canTarget(card)) 
            return 1;
        return 0;
    }

    int resolve()
    {
        //TODO check if ability is oneShot ?
        updateTargets();
        cards.clear();
        players.clear();
        return 1;
    }

    int _added(Damageable * d)
    {
        MTGAbility * a = ability->clone();
        a->target = d;
        if (a->oneShot)
        {
            a->resolve();
            SAFE_DELETE(a);
        }
        else
        {
            if (d->type_as_damageable == Damageable::DAMAGEABLE_MTGCARDINSTANCE)
            {
                untilTurnOf(a, source->controller()); //"until your next turn" (Kardur) is not that of the changed card's controller
                //Repoint the whole ability tree, not just the wrapper: the
                //nested effect's source is what damage/deathtouch/lifelink
                //rules inspect (upstream issue #1142).
                MTGAbility::propagateSource(a, (MTGCardInstance *) d);
            }
            if (oneShot && addUntilNextTurn(a, source))
                return 1;
            if (oneShot && lastsForever)
            {
                //all(...) loseabilities forever: stays on the card it was given to (its source is
                //that card now), instead of the wrapper below ending it at end of turn (Curious Colossus)
                a->addToGame();
            }
            else if (oneShot)
            {
                MTGAbility * wrapper = NEW GenericInstantAbility(game, 1, source, d, a);
                wrapper->addToGame();
            }
            else
            {
                a->forcedAlive = 1;
                a->addToGame();
                abilities[d] = a;
            }
        }
        return 1;
    }

    int added(MTGCardInstance * card)
    {
        return _added(card);
    }

    int added(Player * p)
    {
        return _added(p);
    }

    int removed(MTGCardInstance * card)
    {
        if (abilities.find(card) != abilities.end()
            && !(forceDestroy == -1 && forcedAlive == 1)) //only embelms have forcedestroy = -1 and forcedalive = 1
        { 
            abilities[card]->forcedAlive = 0;
            game->removeObserver(abilities[card]);
            abilities.erase(card);
        }
        return 1;
    }

    ~ALord()
    {
        SAFE_DELETE(ability);
    }

    const string getMenuText()
    {
        //Special case for move
        if (AAMover * move = dynamic_cast<AAMover *>(ability))
            return move->getMenuText(tc);

        return ability->getMenuText();
    }

    ALord * clone() const
    {
        ALord * a = NEW ALord(*this);
        a->ability = ability->clone();
        return a;
    }
};
////////////////////////////////////////////////////////////////////////////////////////////////////
// "<this> has all activated abilities of <selector>" - Necrotic Ooze, Myr Welder,
// Conspicuous Snoop, Drana and Linvala and a dozen more.
//
// Both halves of this already existed and had never been put together. ATransformer
// takes a list of ability LINES, parses each one with the receiving card as its source,
// repoints the nested source pointers and remembers the results so it can tear them down
// again - that is what newability[...] is. The cloner does the same with a whole
// magicText. What was missing is only where the list of lines comes from: here it is
// another card's own magicText, read at runtime.
//
// ListMaintainerAbility supplies the other half. It rescans every zone its TargetChooser
// admits and calls added()/removed() as membership changes, so a graveyard (Necrotic
// Ooze), an exile pile (Myr Welder) and the top card of a library (Conspicuous Snoop)
// all work without a line of extra code, and a donor leaving takes its abilities with it.
//
// Which lines count as activated is decided by the parser, not by reading the text:
// anything that does not parse to an ActivatedAbility is dropped. Mana abilities come
// along for free because AManaProducer is an ActivatedAbility too, which is the whole
// point of Manascape Refractor and Mirran Safehouse.
class AAllActivatedAbilitiesOf: public ListMaintainerAbility
{
public:
    map<MTGCardInstance *, vector<MTGAbility *> > granted;
    string tcString;
    bool nonMana; //"except mana abilities" - Sharkey, Tyrant of the Shire

    AAllActivatedAbilitiesOf(GameObserver* observer, int _id, MTGCardInstance * card, TargetChooser * _tc, string _tcString, bool _nonMana = false);
    ~AAllActivatedAbilitiesOf();

    int canBeInList(MTGCardInstance * card);
    int added(MTGCardInstance * card);
    int removed(MTGCardInstance * card);
    void dropGrant(MTGCardInstance * donor);
    int destroy();
    const string getMenuText() { return "Borrowed abilities"; }
    AAllActivatedAbilitiesOf * clone() const;
};
////////////////////////////////////////////////////////////////////////////////////////////////////
//a different lord for auras and enchantments. http://code.google.com/p/wagic/issues/detail?id=244
void dontAskAgain(MTGAbility * a); //Blade of Shared Souls asked "become a copy?" after each small change of the creature

class ATeach: public ListMaintainerAbility, public NestedAbility
{
public:
    int includeSelf;
    map<Damageable *, MTGAbility *> skills;
    virtual void forget(const std::set<ActionElement *> & gone)
    {
        MTGAbility::forget(gone);
        forgetIn(skills, gone);
    }

    ATeach(GameObserver* observer, int _id, MTGCardInstance * card, TargetChooser * _tc, int, MTGAbility * a) :
        ListMaintainerAbility(observer, _id, card), NestedAbility(a)
    {
        tc = _tc;
        tc->targetter = NULL;
        includeSelf = 0;
        aType = MTGAbility::STANDARD_TEACH;
    }

        int canBeInList(MTGCardInstance * card)
        {
            if(card->isPhased || source->isPhased)
                return 0;
            if(tc->canTarget(card) && card != tc->source)
            {
                if ((tc->source->hasSubtype(Subtypes::TYPE_AURA) || tc->source->hasSubtype(Subtypes::TYPE_EQUIPMENT) || tc->source->hasSubtype("instant")
                    || tc->source->hasSubtype("sorcery")) && card == tc->source->target ) 
                    return 1;
                if(tc->source->hasSubtype(Subtypes::TYPE_CREATURE))
                {
                    for(size_t myChild = 0; myChild < tc->source->parentCards.size();++myChild)
                    {
                        if(tc->source->parentCards[myChild] == card)
                            return 1;
                    }
                }
            }
            return 0;
        }

    int resolve()
    {
        updateTargets();
        cards.clear();
        players.clear();
        return 1;
    }

    int added(MTGCardInstance * card)
    {
        return _added(card);
    }

    int removed(MTGCardInstance * card)
    {
        if (skills.find(card) != skills.end())
        {
            if(!game->removeObserver(skills[card]))
            {
                skills[card]->destroy();
            }
            if(skills[card])
                skills.erase(card);
        }
        return 1;
    }

    int _added(Damageable * d)
    {
        MTGAbility * a = ability->clone();

        if (a->source->hasSubtype(Subtypes::TYPE_AURA) || a->source->hasSubtype(Subtypes::TYPE_EQUIPMENT) || a->source->hasSubtype("instant")
                || a->source->hasSubtype("sorcery"))
        {
            a->target = a->source->target;
        }
        else
        {
            if(tc->source->hasSubtype(Subtypes::TYPE_CREATURE))
                a->target = d;
            else
                return 0;
        }

        if (a->oneShot)
        {
            a->resolve();
            SAFE_DELETE(a);
        }
        else
        {
            if (d->type_as_damageable == Damageable::DAMAGEABLE_MTGCARDINSTANCE)
            {
                untilTurnOf(a, source->controller()); //"until your next turn" (Kardur) is not that of the changed card's controller
                //Repoint the whole ability tree, not just the wrapper: the
                //nested effect's source is what damage/deathtouch/lifelink
                //rules inspect (upstream issue #1142).
                MTGAbility::propagateSource(a, (MTGCardInstance *) d);
            }
            if (oneShot)
            {
                MTGAbility * wrapper = NEW GenericInstantAbility(game, 1, source, d, a);
                wrapper->addToGame();
            }
            else
            {
                if (renewing)
                    dontAskAgain(a);
                skills[d] = a;
                a->addToGame();
            }
        }
        return 1;
    }
    ~ATeach()
    {
        SAFE_DELETE(ability);
    }

    ATeach * clone() const
    {
        ATeach * a =  NEW ATeach(*this);
        a->ability = ability->clone();
        return a;
    }

};
//

/* assign a creature to block a target */
class AABlock: public InstantAbility
{
public:
    AABlock(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    AABlock * clone() const;
};

/* assign a creature as a pair to target */
class PairCard: public InstantAbility
{
public:
    PairCard(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    PairCard * clone() const;
};
//pick a card to dredge
class dredgeCard: public InstantAbility
{
public:
    dredgeCard(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    dredgeCard * clone() const;
};
/* create a parent child association between cards */
class AAConnect: public InstantAbility
{
public:
    AAConnect(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    AAConnect * clone() const;
};

//equipment
class AEquip: public TargetAbility
{
private:
    bool isAttach;
    vector<MTGAbility *> currentAbilities;

public:
    bool isReconfiguration;
    virtual void forget(const std::set<ActionElement *> & gone)
    {
        TargetAbility::forget(gone);
        forgetIn(currentAbilities, gone); //one that ended by itself, like the "may" of Runed Crown
    }
    AEquip(GameObserver* observer, int _id, MTGCardInstance * _source, ManaCost * _cost = NULL,
        int restrictions = ActivatedAbility::AS_SORCERY);
    
    int unequip();
    int equip(MTGCardInstance * equipped);
    int mutate(MTGCardInstance * mutated);

    int resolve();
    const string getMenuText();

    int testDestroy();
    int destroy();

    AEquip * clone() const;
};

class ATokenCreator: public ActivatedAbility
{
public:
    list<int> abilities;
    list<int> types;
    list<int> colors;
    int power, toughness;
    int tokenId;
    string _cardName;
    string name;
    string sabilities;
    string starfound;
    WParsedInt * multiplier;
    int who;
    bool aLivingWeapon;
    string spt;
    bool battleReady;
    //attachtoit: an Aura token enters attached to the creating spell's target
    //("Create a Monster Role token attached to it" - Monstrous Rage).
    bool attachToIt;
    Targetable * attachTarget;
    MTGCardInstance * myToken;
    vector<MTGAbility *> currentAbilities;
    MTGAbility * andAbility;
    Player * tokenReciever;
    string cID;
    //by id
    ATokenCreator(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable *, ManaCost * _cost, int tokenId,string starfound, WParsedInt * multiplier = NULL,
        int who = 0, bool aLivingWeapon = false) :
    ActivatedAbility(observer, _id, _source, _cost, 0), tokenId(tokenId), starfound(starfound),multiplier(multiplier), who(who),aLivingWeapon(aLivingWeapon)
    {
        //Every constructor must say what it is. Only the by-construction one did, so a token
        //made by id or by name read aType=0, and AEquip::equip - which skips oneShot
        //STANDARD_TOKENCREATORs - handed an equipment's job-select token line to the game as a
        //costless activated ability (White Mage's Staff made free Heroes, 2026-09-11).
        aType = MTGAbility::STANDARD_TOKENCREATOR;
        if (!multiplier) this->multiplier = NEW WParsedInt(1);
        MTGCard * card = MTGCollection()->getCardById(tokenId);
        if (card) name = card->data->getName();
        battleReady = false;
        attachToIt = false;
        attachTarget = NULL;
        andAbility = NULL;
        cID = "";
    }
    //by name, card still require valid card.dat info, this just makes the primitive code far more readable. token(Eldrazi scion) instead of token(-1234234)...
    ATokenCreator(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable *, ManaCost * _cost, string cardName, string starfound, WParsedInt * multiplier = NULL,
        int who = 0, bool aLivingWeapon = false) :
        ActivatedAbility(observer, _id, _source, _cost, 0), _cardName(cardName), starfound(starfound), multiplier(multiplier), who(who), aLivingWeapon(aLivingWeapon)
    {
        //Every constructor must say what it is. Only the by-construction one did, so a token
        //made by id or by name read aType=0, and AEquip::equip - which skips oneShot
        //STANDARD_TOKENCREATORs - handed an equipment's job-select token line to the game as a
        //costless activated ability (White Mage's Staff made free Heroes, 2026-09-11).
        aType = MTGAbility::STANDARD_TOKENCREATOR;
        if (!multiplier) this->multiplier = NEW WParsedInt(1);
        MTGCard * card = MTGCollection()->getCardByName(_cardName, _source->setId); // Try to retrieve token id from the same set of source card (e.g. Urza's Saga).
        if (card) {
            tokenId = card->getId();
            name = card->data->getName();
        }
        battleReady = false;
        attachToIt = false;
        attachTarget = NULL;
        andAbility = NULL;
        cID = "";
    }
    //by construction
    ATokenCreator(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable *, ManaCost * _cost, string sname, string stypes, int _power, int _toughness,
        string sabilities, string starfound, WParsedInt * multiplier = NULL, int _who = 0, bool aLivingWeapon = false, string spt = "", string tnum = "") :
    ActivatedAbility(observer, _id, _source, _cost, 0), sabilities(sabilities), starfound(starfound), multiplier(multiplier), who(_who), aLivingWeapon(aLivingWeapon), spt(spt)
    {
        power = _power;
        toughness = _toughness;
        name = sname;
        tokenId = 0;
        aType = MTGAbility::STANDARD_TOKENCREATOR;
        battleReady = false;
        attachToIt = false;
        attachTarget = NULL;
        andAbility = NULL;
        cID = tnum;
        if (!multiplier) this->multiplier = NEW WParsedInt(1);
        //TODO this is a copy/past of other code that's all around the place, everything should be in a dedicated parser class;

        for (int j = 0; j < Constants::NB_BASIC_ABILITIES; j++)
        {
            size_t found = sabilities.find(Constants::MTGBasicAbilities[j]);
            if (found != string::npos)
            {
                abilities.push_back(j);
            }
        }

        if(sabilities.find("battleready") != string::npos)
            battleReady = true;

        if(sabilities.find("chosencolor") != string::npos)
        {
            colors.push_back(source->chooseacolor);
        }

        for (int j = 0; j < Constants::NB_Colors; j++)
        {
            size_t found = sabilities.find(Constants::MTGColorStrings[j]);
            if (found != string::npos)
            {
                colors.push_back(j);
            }
        }

        string s = stypes;
        while (s.size())
        {
            size_t found = s.find(" ");
            if (found != string::npos)
            {
                string toCheck = s.substr(0, found);
                if(toCheck.find("chosentype") != string::npos || toCheck.find("Chosentype") != string::npos)
                {
                    toCheck = source->chooseasubtype;
                }
                int id = MTGAllCards::findType(toCheck);
                types.push_back(id);
                s = s.substr(found + 1);
            }
            else
            {
                if(s.find("chosentype") != string::npos || s.find("Chosentype") != string::npos)
                {
                    s = source->chooseasubtype;
                }
                int id = MTGAllCards::findType(s);
                types.push_back(id);
                s = "";
            }
        }
    }

    int resolve()
    {
        if(!starfound.empty())
        {
            SAFE_DELETE(multiplier);
            multiplier = NEW WParsedInt(starfound, NULL, (MTGCardInstance *)source);
        }
        if(!spt.empty())
        {
            vector<string> powertoughness = split( spt, '/');
            WParsedInt * NewPow = NEW WParsedInt(powertoughness[0].c_str(),NULL,source);
            WParsedInt * NewTou = NEW WParsedInt(powertoughness[1].c_str(),NULL,source);
            power = NewPow->getValue();
            toughness = NewTou->getValue();
            SAFE_DELETE(NewPow);
            SAFE_DELETE(NewTou);
        }
        for (int i = 0; i < Tokenizer(); ++i)
        {
            if (tokenId)
            {
                MTGCard * card = MTGCollection()->getCardById(tokenId);
                setTokenOwner();
                myToken = NEW MTGCardInstance(card, tokenReciever->game);
            }
            else
            {
                myToken = NEW Token(name, source, power, toughness);
                if(cID.size() > 1 && cID[0] == '=')
                {
                    //",tnum.=N": take card N's token picture (Nt.jpg in N's set) instead of the
                    //creating card's. For a token made through a granted ability (teach/lord:
                    //Spawning Grounds' land makes the Beast), the source is the land, whose id
                    //can never have the right picture. 2026-11-25.
                    WParsedInt artID(cReplaceString(cID.substr(1)," ",""), NULL, source);
                    int artId = abs(artID.getValue());
                    myToken->setMTGId(-artId);
                    //N is a registered token (-N, e.g. a Dog token added for Jinnie Fay) or a card whose
                    //token picture is staged at Nt.jpg in its own set.
                    MTGCard * artCard = MTGCollection()->getCardById(-artId);
                    if (!artCard)
                        artCard = MTGCollection()->getCardById(artId);
                    if (artCard)
                        myToken->setId = artCard->setId;
                }
                else if(!cID.empty())
                {
                    string customId = "";
                    ostringstream tokID;
                    tokID << abs(myToken->getId());
                    customId.append(""+tokID.str()+cID);
                    customId = cReplaceString(customId," ","");
                    WParsedInt newID(customId, NULL, source);
                    myToken->setMTGId(-newID.getValue());
                }
                list<int>::iterator it;
                for (it = types.begin(); it != types.end(); it++)
                {
                    myToken->addType(*it);
                }
                for (it = colors.begin(); it != colors.end(); it++)
                {
                    myToken->setColor(*it);
                }
                for (it = abilities.begin(); it != abilities.end(); it++)
                {
                    myToken->basicAbilities[*it] = 1;
                }
            }
            string tokenText = "";
            if(sabilities.find("token(") == string::npos)
            {
                tokenText = "(";
                size_t endAbility = sabilities.find(")");
                string words = sabilities.substr(0,endAbility);
                tokenText.append(words);
                string sourcename = ((MTGCardInstance*)source)->name;
                tokenText.append(") source: ");
                tokenText.append( sourcename);
                myToken->setText(tokenText);
            }
            setTokenOwner();
            tokenReciever->game->temp->addCard(myToken);
            Spell * spell = NEW Spell(game, myToken);
            spell->source->owner = tokenReciever;
            spell->source->lastController = tokenReciever;
            spell->source->isToken = 1;
            spell->source->fresh = 1;
            spell->source->entersBattlefield = 1;
            if (attachToIt && spell->source->hasSubtype(Subtypes::TYPE_AURA))
            {
                //Host, in order: the target this ability resolves with (a trigger's target is
                //chosen after parsing, so attachTarget, stored at parse time, misses it), the
                //parse-time target, the spell's own target, and last the source itself - "create
                //a Role token attached to it" on a permanent's own enter trigger.
                MTGCardInstance * src = (MTGCardInstance *)source;
                MTGCardInstance * candidates[4] = { dynamic_cast<MTGCardInstance *>(target),
                    dynamic_cast<MTGCardInstance *>(attachTarget), src->target, src };
                for (int c = 0; c < 4; c++)
                {
                    MTGCardInstance * host = candidates[c];
                    if (!host || (host == src && c < 3))
                        continue;
                    if (host->currentZone == host->controller()->game->battlefield)
                    {
                        spell->source->target = host;
                        break;
                    }
                }
            }
            if(spell->source->getMTGId() == 0)
            {//fix missing art: if token creator is put inside ability$!!$ who, then try to get the stored source card
                if(((MTGCardInstance*)source)->storedSourceCard)
                {
                    spell->source->setId = ((MTGCardInstance*)source)->storedSourceCard->setId;
                    spell->source->setMTGId(-((MTGCardInstance*)source)->storedSourceCard->getMTGId());
                }
            }
            spell->resolve();
            spell->source->tokCard = spell->source->clone(); // tokCard has to be assigned after Spell resolves in order to avoid the pointer is dereferenced. #ISSUE 1040
            myToken = spell->source;
            if(aLivingWeapon)
            {
                livingWeaponToken(spell->source);
            }
            if(battleReady)
            {
                battleReadyToken(spell->source);
            }
            //andability
            if(andAbility)
            {
                //backup andAbility for copier and cloner
                spell->source->TokenAndAbility = andAbility->clone();
                MTGAbility * andAbilityClone = andAbility->clone();
                andAbilityClone->target = spell->source;
                if(andAbility->oneShot)
                {
                    andAbilityClone->resolve();
                    SAFE_DELETE(andAbilityClone);
                }
                else
                {
                    andAbilityClone->addToGame();
                }
            }
            if(sabilities.find("notrigger") == string::npos){ // check if the @tokencreated trigger has to be activated or not
                WEvent * e = NEW WEventTokenCreated(myToken);
                spell->getObserver()->receiveEvent(e); // triggers the @tokencreated event for any other listener.
            }
            delete spell;
        }
        return 1;
    }

    int Tokenizer()//tokenizer
    {
        int tokenize = 1;
        if (source->controller()->game->battlefield->hasAbility(Constants::TOKENIZER))
        {
            int nbcards = source->controller()->game->battlefield->nb_cards;
            for (int j = 0; j < nbcards; j++)
            {
                if (source->controller()->game->battlefield->cards[j]->has(Constants::TOKENIZER))
                    tokenize *= 2;
            }
            return multiplier->getValue()*tokenize;
        }
        else
            return multiplier->getValue();
    }
   
    void setTokenOwner()
    {
        switch(who)
        {
        case TargetChooser::CONTROLLER:
            tokenReciever = source->controller();
            break;
        case TargetChooser::OPPONENT:
            tokenReciever = source->controller()->opponent();
            break;
        case TargetChooser::TARGET_CONTROLLER:
            if(target)
            {
                tokenReciever = ((MTGCardInstance*)target)->controller();
                break;
            }
        case TargetChooser::TARGETED_PLAYER:
            {
                tokenReciever = source->playerTarget ? source->playerTarget : source->controller(); //never without a player
                break;
            }
        default:
            tokenReciever = source->controller();
            break;
        }
    }
    
    void livingWeaponToken(MTGCardInstance * card)
    {
        for (size_t i = 1; i < game->mLayers->actionLayer()->mObjects.size(); i++)
        {
            MTGAbility * a = ((MTGAbility *) game->mLayers->actionLayer()->mObjects[i]);
            if (a->aType == MTGAbility::STANDARD_EQUIP && a->source == source)
            {
                AEquip* ae = dynamic_cast<AEquip*>(a);
                ae->unequip();
                ae->equip(card);  
            }
        }
    }

    void battleReadyToken(MTGCardInstance * card)
    {
        card->summoningSickness = 0;
        card->tap();
        card->setAttacker(1);
    }

    const string getMenuText()
    {
        setMenuText("Create " + name);
        return menuText;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "ATokenCreator ::: abilities : ?" // << abilities
                << " ; types : ?" // << types
                << " ; colors : ?" // << colors
                << " ; power : " << power << " ; toughness : " << toughness << " ; name : " << name << " ; who : " << who << " (";
        return ActivatedAbility::toString(out) << ")";
    }

    ATokenCreator * clone() const
    {
        ATokenCreator * a = NEW ATokenCreator(*this);
        a->multiplier = NEW WParsedInt(*(multiplier));
        return a;
    }

    ~ATokenCreator()
    {
        SAFE_DELETE(multiplier);
    }

};

//targetable abilities which are added to targeted players game.
class ATargetedAbilityCreator: public ActivatedAbility
{
public:
    string name;
    string sabilities;
    int who;
    MTGCardInstance * myDummy;
    Player * abilityReciever;
    //The card the parent spell or ability targets (the factory passes it in; MTGAbility::target
    //stays the source here). Read by "!$ owner" and handed to the dummy for the menu's abilities.
    MTGCardInstance * cardTarget;
    ATargetedAbilityCreator(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost,string _name, string abilityToAdd, int who = 0) :
    ActivatedAbility(observer, _id, _source, _cost, 0),name(_name),sabilities(abilityToAdd), who(who), myDummy(NULL), abilityReciever(NULL)
    {
        cardTarget = dynamic_cast<MTGCardInstance *>(_target);
        if (cardTarget == _source)
            cardTarget = NULL;
        if (_target && who == TargetChooser::TARGET_CONTROLLER)
            target = _target; //Torment of Venom: it is not the spell's own controller that chooses
    }

    int resolve()
    {
        setAbilityOwner();
        myDummy = NEW MTGCardInstance();
        setAbilityOwner();
        myDummy->setObserver(abilityReciever->getObserver());
        myDummy->owner = abilityReciever;
        myDummy->lastController = abilityReciever;
        myDummy->storedSourceCard = source;
        //The card this ability's spell or trigger targets, for "mytgt" inside the menu
        //(Lost Days: the target's owner chooses where it goes).
        if (cardTarget)
            myDummy->target = cardTarget;
        vector<string>magictextlines = split(sabilities,'_');
        if(magictextlines.size())
        {
            string newMagicText = "";
            for(unsigned int i = 0; i < magictextlines.size(); i++)
            {
                newMagicText.append(magictextlines[i]);
                newMagicText.append("\n");
            }
            myDummy->magicText = newMagicText;
        }
        else
        myDummy->magicText = sabilities;
        abilityReciever->game->garbage->addCard(myDummy);
        Spell * spell = NEW Spell(game, myDummy);
        spell->resolve();
        myDummy = spell->source;
        spell->source->owner = abilityReciever;
        delete spell;
        return 1;
    }

    void setAbilityOwner()
    {
        switch(who)
        {
        case TargetChooser::CONTROLLER:
            abilityReciever = source->controller();
            break;
        case TargetChooser::OPPONENT:
            abilityReciever = source->controller()->opponent();
            break;
        case TargetChooser::TARGET_CONTROLLER:
            if(MTGCardInstance * card = dynamic_cast<MTGCardInstance*>(target))
            {
                abilityReciever = card->controller();
                break;
            }
        case TargetChooser::TARGETED_PLAYER:
            {
                abilityReciever = source->playerTarget;
                break;
            }
        //"!$ owner": the owner of the targeted card answers (Lost Days).
        case TargetChooser::OWNER:
            {
                abilityReciever = cardTarget ? cardTarget->owner : source->owner;
                break;
            }
        default:
            abilityReciever = source->controller()->opponent();
            break;
        }
        if (!abilityReciever) //no player was chosen
            abilityReciever = source->controller()->opponent();
    }
    
    const string getMenuText()
    {
        if(name.size())
            return name.c_str();
        return "Ability";
    }

    ATargetedAbilityCreator * clone() const
    {
        ATargetedAbilityCreator * a = NEW ATargetedAbilityCreator(*this);
        return a;
    }

    ~ATargetedAbilityCreator()
    {
    }

};
///
//a paired lord
class APaired: public MTGAbility, public NestedAbility
{
public:
    MTGAbility * a;
    bool removed; //see removeFromGame
    MTGAbility * b;
    APaired(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, MTGAbility * ability) :
        MTGAbility(observer, _id, _source, _target), NestedAbility(ability)
    {
        removed = false;
        ability->source = source;
        ability->target = target;
        a = NULL;
        b = NULL;
    }

    //A transforms that ends takes its abilities away through here, but this wrapper stays in the
    //action layer until the next testDestroy. Its Update() ran once more before that and gave the
    //effect back for good: equipment left its "during your turn" bonus on the creature it moved off.
    int removeFromGame()
    {
        removed = true;
        return removeAbilityFromGame();
    }

    int addToGame()
    {
        removed = false;
        return MTGAbility::addToGame();
    }

    void Update(float)
    {
        if (removed)
            return;
        resolve();
    }

    int resolve()
    {
        if (source->myPair)
        {
            addAbilityToGame();
        }
        else
        {
            removeAbilityFromGame();
        }
        if (ability->oneShot) a = NULL; //allows to call the effect several times
        return 1;
    }

    int addAbilityToGame()
    {
        if (a && b) return 0;
        a = ability->clone();
        b = ability->clone();
        a->source = source;
        a->target = source;
        b->source = source->myPair;
        b->target = source->myPair;
        if (a->oneShot)
        {
            a->resolve();
            b->resolve();
            SAFE_DELETE(a);
            SAFE_DELETE(b);
        }
        else
        {
            a->addToGame();
            b->addToGame();
        }
        return 1;
    }

    int destroy()
    {
        return removeAbilityFromGame();
    }

    int removeAbilityFromGame()
    {
        if (!a && !b) return 0;
        game->removeObserver(a);
        a = NULL;
        game->removeObserver(b);
        b = NULL;
        return 1;
    }

    ~APaired()
    {
        SAFE_DELETE(ability);
    }

    APaired * clone() const
    {
        APaired * a =  NEW APaired(*this);
        a->ability = ability->clone();
        return a;
    }
};

//Foreach (plague rats...)
class AForeach: public ListMaintainerAbility, public NestedAbility
{
public:
    int includeSelf;
    int mini;
    int maxi;
    map<Damageable *, MTGAbility *> abilities;
    virtual void forget(const std::set<ActionElement *> & gone)
    {
        MTGAbility::forget(gone);
        forgetIn(abilities, gone);
    }
    //what is done once for a card is not done again because the card changed: an animated land changes all the time, and
    //Infinite Hourglass made its offer to pay again and again without end
    virtual bool isRenewed() { return !ability->oneShot && !dynamic_cast<InstantAbility *>(ability); }
    AForeach(GameObserver* observer, int _id, MTGCardInstance * card, Damageable * _target, TargetChooser * _tc, int _includeSelf, MTGAbility * a,
            int mini = 0, int maxi = 0) :
        ListMaintainerAbility(observer, _id, card, _target), NestedAbility(a), mini(mini), maxi(maxi)
    {
        tc = _tc;
        tc->targetter = NULL;
        includeSelf = _includeSelf;
        ability->target = _target;
        aType = MTGAbility::FOREACH;
        naType = ability->aType;
    }

        int canBeInList(MTGCardInstance * card)
        {
            if(card->isPhased || source->isPhased)
                return 0;
            if ((includeSelf || card != source) && tc->canTarget(card)) return 1;
            return 0;
        }

    int added(MTGCardInstance * card)
    {
        if (mini && cards.size() <= (size_t) mini) return 0;
        if (maxi && cards.size() >= (size_t) maxi) return 0;

        MTGAbility * a = ability->clone();
        a->target = target;
        if (a->oneShot)
        {
            a->resolve();
            SAFE_DELETE(a);
        }
        else
        {
            a->addToGame();
            abilities[card] = a;
        }
        return 1;
    }

    int removed(MTGCardInstance * card)
    {
        if (abilities.find(card) != abilities.end())
        {
            game->removeObserver(abilities[card]);
            abilities.erase(card);
            return 1;
        }
        return 0;
    }

    const string getMenuText()
    {
        return ability->getMenuText();
    }

    AForeach * clone() const
    {
        AForeach * a = NEW AForeach(*this);
        a->ability = ability->clone();
        return a;
    }

    int resolve()
    {
        //TODO check if ability is oneShot ?
        updateTargets();
        cards.clear();
        players.clear();
        return 1;
    }

    int checkActivation()
    {
        checkCards.clear();
        checkTargets();
        return checkCards.size();
    }

    ~AForeach()
    {
        SAFE_DELETE(ability);
    }

};

class AThis: public MTGAbility, public NestedAbility
{
public:
    MTGAbility * a;
    bool removed; //see removeFromGame
    ThisDescriptor * td;
    string restrictionCheck;
    bool keepWatching; //"while" in the line: keep checking the condition after a trigger resolves it
    AThis(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, ThisDescriptor * _td, MTGAbility * ability, string restriction = "") :
        MTGAbility(observer, _id, _source, _target), NestedAbility(ability)
    {
        td = _td;
        restrictionCheck = restriction;
        keepWatching = false;
        removed = false;
        ability->source = source;
        ability->target = target;
        a = NULL;
        SAFE_DELETE(tc);
    }

    //A transforms that ends takes its abilities away through here, but this wrapper stays in the
    //action layer until the next testDestroy. Its Update() ran once more before that and gave the
    //effect back for good: equipment left its "during your turn" bonus on the creature it moved off.
    int removeFromGame()
    {
        removed = true;
        return removeAbilityFromGame();
    }

    int destroy()
    {
        removed = true;
        removeAbilityFromGame();
        return MTGAbility::destroy();
    }

    int addToGame()
    {
        removed = false;
        return MTGAbility::addToGame();
    }

    void Update(float)
    {
        if (removed)
            return;
        resolve();
    }

    //Would the condition let the effect happen right now? (No side effects.)
    bool conditionHolds()
    {
        if (td)
            return td->match(source) > 0;
        AbilityFactory abf(game);
        return abf.parseCastRestrictions(source, source->controller(), restrictionCheck) != 0;
    }

    int resolve()
    {
        int match = 0;
        if (td)
        {
            match = td->match(source);
        }
        else
        {//restriction check instead of Targetchooser
            AbilityFactory abf(target->getObserver());
            int checkCond = abf.parseCastRestrictions(source, source->controller(), restrictionCheck);
            if (checkCond)
                match = 1;
        }
        if (match > 0)
        {
            addAbilityToGame();
        }
        else
        {
            removeAbilityFromGame();
        }
        if (ability->oneShot) a = NULL; //allows to call the effect several times
        return 1;
    }

    //A this(...) condition in a triggered ability's effect is an "if" checked once, as the trigger
    //resolves. The started ability then lives and ends on its own (a targeted must MayAbility
    //deletes itself once its target is picked), so the pointer to it is dropped at once.
    int resolveOnce()
    {
        a = NULL;
        resolve();
        a = NULL;
        return 1;
    }

    int addAbilityToGame()
    {
        if (a) return 0;
        a = ability->clone();
        if (a->oneShot)
        {
            a->resolve();
            SAFE_DELETE(a);
        }
        else
        {
            a->addToGame();
        }
        return 1;
    }

    int removeAbilityFromGame()
    {
        if (!a) return 0;
        game->removeObserver(a);
        a = NULL;
        return 1;
    }

    ~AThis()
    {
        SAFE_DELETE(ability);
        SAFE_DELETE(td);
    }

    AThis * clone() const
    {
        AThis * a =  NEW AThis(*this);
        a->ability = ability->clone();
        if(a->td)
        a->td = td->clone();
        return a;
    }
};

class AThisForEach: public MTGAbility, public NestedAbility
{
public:
    ThisDescriptor * td;
    bool removed; //see removeFromGame
    vector<MTGAbility *> abilities;
    AThisForEach(GameObserver* observer, int _id, MTGCardInstance * _source, Damageable * _target, ThisDescriptor * _td, MTGAbility * ability) :
        MTGAbility(observer, _id, _source, _target), NestedAbility(ability)
    {
        td = _td;
        removed = false;
        ability->source = source;
        ability->target = target;
        SAFE_DELETE(tc);
        aType = FOREACH;
    }

    //A transforms that ends takes its abilities away through here, but this wrapper stays in the
    //action layer until the next testDestroy. Its Update() ran once more before that and gave the
    //effect back for good: equipment left its "during your turn" bonus on the creature it moved off.
    int removeFromGame()
    {
        removed = true;
        return removeAbilityFromGame();
    }

    int destroy()
    {
        removed = true;
        removeAbilityFromGame();
        return MTGAbility::destroy();
    }

    int addToGame()
    {
        removed = false;
        return MTGAbility::addToGame();
    }

    void Update(float)
    {
        if (removed)
            return;
        resolve();
    }

    int resolve()
    {
        //TODO check if ability is oneShot ?
        int matches;
        matches = td->match(source);
        if (matches > 0)
        {
            if (abilities.size() > (size_t)matches)
            {
                removeAbilityFromGame();
            }
            // i will equal abilities size, then we increment from there
            //abilities size was previously being subtracted from matches
            //tho since it was a nonstatic number, it would stop adding abilities prematurely.
            //What is done once per counter doubles them each time (Evolution Vat, Primordial Hydra): after twenty turns that is a
            //million counters, one after the other, and the game stood still. A thousand at a time is enough to win.
            if (ability->oneShot && matches > 1000)
                matches = 1000;
            for (size_t i = abilities.size(); i < (size_t)matches; i++)
            {
                addAbilityToGame();
            }
        }
        else if (abilities.size())
            removeAbilityFromGame(); //the last counter is gone, too
        return 1;
    }

    int addAbilityToGame()
    {
        MTGAbility * a = ability->clone();
        a->target = target;
        if (a->oneShot)
        {
            a->resolve();
            SAFE_DELETE(a);
        }
        else
        {
            a->addToGame();
            abilities.push_back(a);
            //abilities[abilities.size()] = a;
        }
        return 1;
    }

    int removeAbilityFromGame()
    {
        for (int i = abilities.size(); i > 0; i--)
        {
            game->removeObserver(abilities[i - 1]);
        }
        abilities.clear();
        return 1;
    }

    ~AThisForEach()
    {
        SAFE_DELETE(ability);
        SAFE_DELETE(td);

        if (abilities.size())
        {
            removeAbilityFromGame();
        }
    }

    const string getMenuText()
    {
        return ability->getMenuText();
    }

    AThisForEach * clone() const
    {
        AThisForEach * a =  NEW AThisForEach(*this);
        a->ability = ability->clone();
        a->td = td->clone();
        return a;
    }
};

//Extra for Bestow cards
class AAuraIncreaseReduce: public AbilityTP
{
public:
    virtual void reach(CardRefs & refs)
    {
        AbilityTP::reach(refs);
        refs.add(manaReducer);
    }
    MTGCardInstance * manaReducer;
    int amount;
    int color;
    AAuraIncreaseReduce(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int amount, int color, int who = TargetChooser::UNSET);
    int addToGame();
    int destroy();
    int testDestroy();
    const string getMenuText();
    AAuraIncreaseReduce * clone() const;
    //~AAuraIncreaseReduce();
};

//Modify Hand
class AModifyHand: public AbilityTP
{
public:
    string hand;
    AModifyHand(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, string hand, int who = TargetChooser::UNSET);
    int addToGame();
    int destroy();
    const string getMenuText();
    AModifyHand * clone() const;
    //~AModifyHand();

};

//set a players hand size
class AASetHand: public ActivatedAbilityTP
{
public:
    int hand;

    AASetHand(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int hand, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AASetHand * clone() const;

};

//lifeset
class AALifeSet: public ActivatedAbilityTP
{
public:
    WParsedInt * life;

    AALifeSet(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, WParsedInt * life, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AALifeSet * clone() const;
    ~AALifeSet();

};

class AADamager: public ActivatedAbilityTP
{
public:
    MTGAbility * andAbility;
    string d;
    bool redirected;

    AADamager(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, string d, ManaCost * _cost = NULL,
             int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    int getDamage();
    AADamager * clone() const;
    ~AADamager();
};

//prevent next damage
class AADamagePrevent: public ActivatedAbilityTP
{
public:
    int preventing;

    AADamagePrevent(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int preventing, ManaCost * _cost = NULL, int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AADamagePrevent * clone() const;
    ~AADamagePrevent();
};

//poison removel
class AAAlterPoison: public ActivatedAbilityTP
{
public:
    int poison;

    AAAlterPoison(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int poison, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterPoison * clone() const;
    ~AAAlterPoison();
};

//Energy Counter
class AAAlterEnergy: public ActivatedAbilityTP
{
public:
    int energy;
    string energyStr; //the amount as written, evaluated at resolution ("thatmuch" is only known then)

    AAAlterEnergy(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int energy, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterEnergy * clone() const;
    ~AAAlterEnergy();
};

//Experience Counter
class AAAlterExperience: public ActivatedAbilityTP
{
public:
    int experience;

    AAAlterExperience(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int energy, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterExperience * clone() const;
    ~AAAlterExperience();
};

//Alter a player's DFT speed (0..4)
class AAAlterSpeed: public ActivatedAbilityTP
{
public:
    int speed;

    AAAlterSpeed(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int speed, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterSpeed * clone() const;
    ~AAAlterSpeed();
};

//Boast Event
class AABoastEvent: public ActivatedAbilityTP
{
public:
    MTGCardInstance * card;

    AABoastEvent(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AABoastEvent * clone() const;
    ~AABoastEvent();
};

//Surveil Event
class AASurveilEvent: public ActivatedAbilityTP
{
public:
    MTGCardInstance * card;

    AASurveilEvent(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AASurveilEvent * clone() const;
    ~AASurveilEvent();
};

//Explores Event
class AAExploresEvent: public ActivatedAbilityTP
{
public:
    MTGCardInstance * card;

    AAExploresEvent(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAExploresEvent * clone() const;
    ~AAExploresEvent();
};

//Ring bearer has been chosen
class AARingBearerChosen : public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    AARingBearerChosen(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();

    const string getMenuText();
    AARingBearerChosen * clone() const;
    ~AARingBearerChosen();
};

//Dungeon Completed
class AAAlterDungeonCompleted: public ActivatedAbilityTP
{
public:
    int dungeoncounter;

    AAAlterDungeonCompleted(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int dungeoncounter, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterDungeonCompleted * clone() const;
    ~AAAlterDungeonCompleted();
};

//Door Unlocked (Duskmourn Rooms): adds DoorN counter to source; fires
//WEventRoomFullyUnlocked when both Door1 and Door2 counters are present.
class AAAlterDoorUnlocked: public ActivatedAbility
{
public:
    int doorNumber;

    AAAlterDoorUnlocked(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, int doorNumber, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAAlterDoorUnlocked * clone() const;
    ~AAAlterDoorUnlocked();
};

//Yidaro Counter
class AAAlterYidaroCount: public ActivatedAbilityTP
{
public:
    int yidarocount;

    AAAlterYidaroCount(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int yidarocount, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterYidaroCount * clone() const;
    ~AAAlterYidaroCount();
};

//Ring Temptations
class AAAlterRingTemptations: public ActivatedAbilityTP
{
public:
    int temptations;
    MTGAbility * andAbility;
    AAAlterRingTemptations(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int temptations = 1, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterRingTemptations * clone() const;
    ~AAAlterRingTemptations();
};

//"Damage can't be prevented this turn"
class AAShieldsDown: public ActivatedAbility
{
public:
    AAShieldsDown(GameObserver* observer, int _id, MTGCardInstance * _source);
    int resolve();
    const string getMenuText();
    AAShieldsDown * clone() const;
};

//Monarch
class AAAlterMonarch: public ActivatedAbilityTP
{
public:

    AAAlterMonarch(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterMonarch * clone() const;
    ~AAAlterMonarch();
};

//"That player can't gain life for the rest of the game" (Screaming Nemesis)
class AACantGainLifeForGame: public ActivatedAbilityTP
{
public:

    AACantGainLifeForGame(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AACantGainLifeForGame * clone() const;
    ~AACantGainLifeForGame();
};

//Initiative
class AAAlterInitiative: public ActivatedAbilityTP
{
public:

    AAAlterInitiative(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterInitiative * clone() const;
    ~AAAlterInitiative();
};

//Surveil Offset
class AAAlterSurveilOffset: public ActivatedAbilityTP
{
public:
    int surveilOffset;

    AAAlterSurveilOffset(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int surveilOffset, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterSurveilOffset * clone() const;
    ~AAAlterSurveilOffset();
};

//Devotion Offset
class AAAlterDevotionOffset: public ActivatedAbilityTP
{
public:
    int devotionOffset;

    AAAlterDevotionOffset(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, int devotionOffset, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAAlterDevotionOffset * clone() const;
    ~AAAlterDevotionOffset();
};

/* Standard Damager, can choose a NEW target each time the price is paid */
class TADamager: public TargetAbility
{
public:

    TADamager(GameObserver* observer, int id, MTGCardInstance * card, ManaCost * _cost, string d, TargetChooser * _tc = NULL) :
        TargetAbility(observer, id, card, _tc, _cost, 0)
    {
        if (!tc) tc = NEW DamageableTargetChooser(game, card);
        ability = NEW AADamager(game, id, card, NULL, d);
    }

    TADamager * clone() const
    {
        return NEW TADamager(*this);
    }
};

//bestow
class ABestow : public ActivatedAbility
{
public:
    MTGCardInstance * _card;
    ABestow(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    ABestow * clone() const;
};

/* Can tap a target for a cost */
class AATapper: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    bool _sendNoEvent;
    AATapper(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL, bool _sendNoEvent = true);
    int resolve();
    const string getMenuText();
    AATapper * clone() const;
    ~AATapper();
};

/* Can untap a target for a cost */
class AAUntapper: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    AAUntapper(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAUntapper * clone() const;
    ~AAUntapper();
};

/*announce card X*/
//The menu entry shown when an "up to N target" spell is clicked again with nothing chosen.
class AACastWithNoTargets : public ActivatedAbility
{
public:
    AACastWithNoTargets(GameObserver* observer, int id, MTGCardInstance * card) : ActivatedAbility(observer, id, card, NULL, 0) {}
    int resolve()
    {
        TargetChooser * tc = game->targetChooser;
        if (!tc || tc->getNbTargets() || game->isCardWaiting() != source)
            return 0;
        tc->forceTargetListReadyByPlayer = 1;
        return game->cardClick(source, 0, false);
    }
    const string getMenuText() { return "Cast with no targets"; }
    AACastWithNoTargets * clone() const { return NEW AACastWithNoTargets(*this); }
};

class AAWhatsX : public ActivatedAbility
{
public:
    int value;
    MTGAbility * costRule;
    bool kicks; //the number is a multikicker count (setKicks), not X
    AAWhatsX(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * source, int value = 0, MTGAbility * costRule = NULL, bool kicks = false);
    int resolve();
    const string getMenuText()
    {
        if (kicks)
            sprintf(menuText, value == 1 ? "Pay it once" : "Pay it %i times", value);
        else
        sprintf(menuText, "%i", value);
        return menuText;
    };
    AAWhatsX * clone() const;
};

/* set max level up on a levelup creature this is an Ai hint ability, no effect for players.*/
class AAWhatsMax: public ActivatedAbility
{
public:
    int value;

    AAWhatsMax(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * source, ManaCost * _cost = NULL, int value = 0);
    int resolve();
    AAWhatsMax * clone() const;
};
//counts a targetchooser for use later by other effects
class AACountObject : public ActivatedAbility
{
public:
    string value;

    AACountObject(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * source, ManaCost * _cost = NULL, string value ="");
    int resolve();
    AACountObject * clone() const;
};
//counts a targetchooser for use later by other effects
class AACountObjectB : public ActivatedAbility
{
public:
    string value;

    AACountObjectB(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * source, ManaCost * _cost = NULL, string value ="");
    int resolve();
    AACountObjectB * clone() const;
};
/* Can prevent a card from untapping next untap */
class AAFrozen: public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    bool freeze;
    AAFrozen(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, bool tap, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAFrozen * clone() const;
    ~AAFrozen();
};
/* ghetto new target*/
class AANewTarget: public ActivatedAbility
{
public:
    bool retarget;
    bool reequip;
    bool newhook;
    int mutation;
    bool fromplay;
    bool untap;
    AANewTarget(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL, bool retarget = false, bool reequip = false, bool newhook = false, int mutation = 0, bool fromplay = false, bool untap = false);
    int resolve();
    const string getMenuText();
    AANewTarget * clone() const;
};
/* Augment (Unstable): "combinehost". The source is an augment card (in hand, graveyard or exile);
   the target is a host creature. The augment card goes onto the battlefield under the host as a
   hidden component (the same parent/child pile mutate uses), and the host becomes the combined
   creature: names joined, power and toughness added, the augment's types, colours and keywords
   added, and each of the augment's autoaugment= trigger halves completed with the host's
   enters effect. */
class AAAugment: public ActivatedAbility
{
public:
    AAAugment(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAAugment * clone() const;
    //the host's enters effects: its auto= lines that are not triggers, activated abilities or statics
    static vector<string> hostEffects(MTGCardInstance * host);
    //"Half-Squirrel, Half-" + "Eager Beaver" -> "Half-Squirrel, Half-Eager Beaver"; "Ninja" + "Mer Man" -> "Ninja Mer Man"
    static string combinedName(const string& augmentName, const string& hostName);
};
/* An augment component (source) follows its host: when the host leaves the battlefield the
   component goes to its owner's zone of the same kind (graveyard, hand, library, exile...).
   ParentChildRule would do part of this, but it only exists once a card asks for connectrule. */
class AAugmentFollow: public MTGAbility
{
public:
    MTGCardInstance * host;
    AAugmentFollow(GameObserver* observer, int id, MTGCardInstance * component, MTGCardInstance * host);
    int receiveEvent(WEvent * event);
    AAugmentFollow * clone() const;
};
/* morph*/
class AAMorph: public ActivatedAbility
{
public:
    vector<MTGAbility *> currentAbilities;
    bool face;
    AAMorph(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, ManaCost * _cost = NULL);
    int resolve();
    int testDestroy();
    const string getMenuText();
    AAMorph * clone() const;
};

class AAMeldFrom : public ActivatedAbility
{
public:
    string _MeldedName;
    AAMeldFrom(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, string MeldedName = "");
    int resolve();

    const string getMenuText();
    AAMeldFrom * clone() const;
};
/* meld*/
class AAMeld : public ActivatedAbility
{
public:
    MTGAbility * andAbility;
    string _MeldedName;
    AAMeld(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target,string MeldedName = "");
    int resolve();

    const string getMenuText();
    AAMeld * clone() const;
    ~AAMeld();
};

/* doubleside */
class AATurnSide : public ActivatedAbility
{
public:
    string _SideName;
    AATurnSide(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, string SideName = "");
    int resolve();

    const string getMenuText();
    AATurnSide * clone() const;
};

/* flip*/
class AAFlip: public InstantAbility
{
public:
    MTGAbility * andAbility;
    vector<MTGAbility *> currentAbilities;
    string flipStats;
    bool isflipcard;
    bool forcedcopy;
    string forcetype;
    bool backfromcopy;
    AAFlip(GameObserver* observer, int id, MTGCardInstance * card, MTGCardInstance * _target, string flipStats, bool isflipcard = false, bool forcedcopy = false, string forcetype = "", bool backfromcopy = false);
    int resolve();
    int testDestroy();
    const string getMenuText();
    AAFlip * clone() const;
    ~AAFlip();
};
/* dynamic ability build*/
class AADynamic: public ActivatedAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        ActivatedAbility::reach(refs);
        refs.add(OriginalSrc);
        refs.add(storedTarget);
    }
enum
{
DYNAMIC_SOURCE_AMOUNT = 1,
DYNAMIC_MYTGT_AMOUNT = 2,
DYNAMIC_MYSELF_AMOUNT = 3,
DYNAMIC_MYFOE_AMOUNT = 4,
DYNAMIC_NB_AMOUNT = 5,

DYNAMIC_ABILITY_TYPE_POWER = 0,
DYNAMIC_ABILITY_TYPE_TOUGHNESS = 1,
DYNAMIC_ABILITY_TYPE_MANACOST = 2,
DYNAMIC_ABILITY_TYPE_COLORS = 3,
DYNAMIC_ABILITY_TYPE_AGE = 4,
DYNAMIC_ABILITY_TYPE_CHARGE = 5,
DYNAMIC_ABILITY_TYPE_ONEONECOUNTERS = 6,
DYNAMIC_ABILITY_TYPE_THATMUCH = 7,
DYNAMIC_ABILITY_TYPE_NB = 8,

DYNAMIC_ABILITY_EFFECT_STRIKE = 0,
DYNAMIC_ABILITY_EFFECT_DRAW = 1,
DYNAMIC_ABILITY_EFFECT_LIFEGAIN = 2,
DYNAMIC_ABILITY_EFFECT_PUMPPOWER = 3,
DYNAMIC_ABILITY_EFFECT_PUMPTOUGHNESS = 4,
DYNAMIC_ABILITY_EFFECT_PUMPBOTH = 5,
DYNAMIC_ABILITY_EFFECT_LIFELOSS = 6,
DYNAMIC_ABILITY_EFFECT_DEPLETE = 7,
DYNAMIC_ABILITY_EFFECT_COUNTERSONEONE = 8,
DYNAMIC_ABILITY_EFFECT_NB = 9,

DYNAMIC_ABILITY_WHO_EACHOTHER = 1,
DYNAMIC_ABILITY_WHO_ITSELF = 2,
DYNAMIC_ABILITY_WHO_TARGETCONTROLLER = 3,
DYNAMIC_ABILITY_WHO_TARGETOPPONENT = 4,
DYNAMIC_ABILITY_WHO_TOSOURCE = 5,
DYNAMIC_ABILITY_WHO_SOURCECONTROLLER = 6,
DYNAMIC_ABILITY_WHO_SOURCEOPPONENT = 7,
DYNAMIC_ABILITY_WHO_ABILITYCONTROLLER = 8,
DYNAMIC_ABILITY_WHO_NB = 9,

};
int type;
int effect;
int who;
int sourceamount;
int targetamount;
int amountsource;
bool eachother;
bool tosrc;
MTGCardInstance * OriginalSrc;
MTGCardInstance * storedTarget;
MTGAbility * storedAbility;
MTGAbility * clonedStored;
MTGAbility * mainAbility;
string menu;

    AADynamic(GameObserver* observer, int id, MTGCardInstance * card, Damageable * _target,int type = 0,int effect = 0,int who = 0,int amountsource = 1,MTGAbility * storedAbility = NULL, ManaCost * _cost = NULL);
    int resolve();
    int activateMainAbility(MTGAbility * toActivate,MTGCardInstance * source , Damageable * target);
    int activateStored();
    const string getMenuText();
    AADynamic * clone() const;
    ~AADynamic();
};

/* switch power and toughness of target */
class ASwapPT: public InstantAbility
{
public:
    ASwapPT(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source, _target)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (_target)
        {
            while (_target->next)
                _target = _target->next; //This is for cards such as rampant growth
            
            if(!_target->isSwitchedPT)
            {
                _target->isSwitchedPT = true;
                _target->switchPT(true);
            }
            else
            {
                _target->isSwitchedPT = false;
                _target->switchPT(false);
            }
        }
        return 1;
    }

    int destroy()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (_target)
        {
            while (_target->next)
                _target = _target->next; //This is for cards such as rampant growth
            
            if(_target->isSwitchedPT)
            {
                _target->isSwitchedPT = false;
                _target->switchPT(false);
            }
        }
        return 1;
    }

    const string getMenuText()
    {
        return "Swap power and toughness";
    }
    ASwapPT * clone() const
    {
        return NEW ASwapPT(*this);
    }
};

class AAExchangeLife: public ActivatedAbilityTP
{
public:
    AAExchangeLife(GameObserver* observer, int _id, MTGCardInstance * _source, Targetable * _target, ManaCost * _cost = NULL,
             int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAExchangeLife * clone() const;

};

// Add life of gives damage if a given zone has more or less than [condition] cards at the beginning of [phase]
//Ex : the rack, ivory tower...
class ALifeZoneLink: public MTGAbility
{
public:
    int phase;
    int condition;
    int life;
    int controller;
    int nbcards;
    MTGGameZone * zone;
    ALifeZoneLink(GameObserver* observer, int _id, MTGCardInstance * card, int _phase, int _condition, int _life = -1, int _controller = 0,
            MTGGameZone * _zone = NULL) :
        MTGAbility(observer, _id, card)
    {
        phase = _phase;
        condition = _condition;
        controller = _controller;
        life = _life;
        zone = _zone;
        if (zone == NULL)
        {
            if (controller)
            {
                zone = game->currentPlayer->game->hand;
            }
            else
            {
                zone = game->opponent()->game->hand;
            }
        }
    }

    void Update(float)
    {
        if (newPhase != currentPhase && newPhase == phase && !game->currentPlayer->inPlay()->hasAbility(Constants::CANTCHANGELIFE))
        {
            if ((controller && game->currentPlayer == source->controller()) || (!controller && game->currentPlayer
                    != source->controller()))
            {
                if ((condition < 0 && zone->nb_cards < -condition) || (condition > 0 && zone->nb_cards > condition))
                {
                    int diff = zone->nb_cards - condition;
                    if (condition < 0) diff = -condition - zone->nb_cards;
                    if (life > 0)
                    {
                        game->currentPlayer->life += life * diff;
                    }
                    else
                    {
                        game->mLayers->stackLayer()->addDamage(source, game->currentPlayer, -life * diff);
                    }
                }
            }
        }
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "ALifeZoneLink ::: phase : " << phase << " ; condition : " << condition << " ; life : " << life
                << " ; controller : " << controller << " ; nbcards : " << nbcards << " (";
        return MTGAbility::toString(out) << ")";
    }
    ALifeZoneLink * clone() const
    {
        return NEW ALifeZoneLink(*this);
    }
};

//Creatures that cannot attack if opponent has not a given type of land, and die if controller has not this type of land
//Ex : pirate ship...
class AStrongLandLinkCreature: public MTGAbility
{
public:
    char land[20];
    AStrongLandLinkCreature(GameObserver* observer, int _id, MTGCardInstance * _source, const char * _land) :
        MTGAbility(observer, _id, _source)
    {
        sprintf(land, "%s", _land);
    }

    void Update(float)
    {
        if (newPhase != currentPhase && (newPhase == MTG_PHASE_COMBATBEGIN || newPhase == MTG_PHASE_COMBATATTACKERS))
        {
            if (source->controller()->opponent()->game->inPlay->hasType(land))
            {
                source->basicAbilities[(int)Constants::CANTATTACK] = 0;
            }
            else
            {
                source->basicAbilities[(int)Constants::CANTATTACK] = 1;
            }
        }
        Player * player = source->controller();
        if (!player->game->inPlay->hasType(land))
        {
            player->game->putInGraveyard(source);
        }
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AStrongLandLinkCreature ::: land : " << land << " (";
        return MTGAbility::toString(out) << ")";
    }
    AStrongLandLinkCreature * clone() const
    {
        return NEW AStrongLandLinkCreature(*this);
    }
};

//Steal control of a target
class AControlStealAura: public MTGAbility
{
public:
    Player * originalController;
    AControlStealAura(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        MTGAbility(observer, _id, _source, _target)
    {
        originalController = _target->controller();
        Player * thief = game->currentlyActing();
        MTGCardInstance * copy = _target->changeController(thief);
        copy->takeControl(this, thief, originalController);
        target = copy;
        source->target = copy;
    }

    int destroy()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        Player * p = _target->controller();
        const bool deciding = _target->thieves.size() && _target->thieves.back().first == this;
        Player * next = _target->endControl(this);
        if (deciding && next != p && p && p->game->inPlay->hasCard(_target))
        { //if the target is still in game -> spell was destroyed
            _target->changeController(next);
        }
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AControlStealAura ::: originalController : " << originalController << " (";
        return MTGAbility::toString(out) << ")";
    }
    AControlStealAura * clone() const
    {
        return NEW AControlStealAura(*this);
    }
};
//bloodthirst ability------------------------------------------
class ABloodThirst: public MTGAbility
{
public:
    int amount;
    ABloodThirst(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int amount) :
        MTGAbility(observer, id, source, target), amount(amount)
    {
    }

    int addToGame()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (_target->controller()->opponent()->damaged() > 0)
            _target->counters->addPlusOnes(amount, _target);
        return MTGAbility::addToGame();
    }

    ABloodThirst * clone() const
    {
        return NEW ABloodThirst(*this);
    }

    ~ABloodThirst()
    {
    }
};

//activated abilities cost more or less: abilitycost(kind,amount,cards), the kind is equip, cycling, loyalty or any
class AAbilityCost: public MTGAbility
{
public:
    string kind;
    string cards;
    int amount;
    TargetChooser * tc;

    AAbilityCost(GameObserver* observer, int id, MTGCardInstance * source, string kind, int amount, string cards);
    int changeFor(ActivatedAbility * ability);
    virtual void reach(CardRefs & refs);
    AAbilityCost * clone() const;
    ~AAbilityCost();
};

//counters the abilities of the opponent that wait on the stack: all of them, or the next one to resolve
class AACounterAbilities: public ActivatedAbility
{
public:
    bool all;
    AACounterAbilities(GameObserver* observer, int id, MTGCardInstance * source, bool all);
    int resolve();
    const string getMenuText();
    AACounterAbilities * clone() const;
};

//damage to its controller and their other permanents goes to this card
class ARedirectDamage: public MTGAbility
{
public:
    REDamageRedirection * re;
    bool playerOnly; //Pariah: the damage to its controller, to the enchanted creature
    ARedirectDamage(GameObserver* observer, int id, MTGCardInstance * source, bool playerOnly = false);
    int addToGame();
    int destroy();
    ARedirectDamage * clone() const;
    ~ARedirectDamage();
};

//reduce or increase manacost of target by color:amount------------------------------------------
//abilitycostless(N[,nonmana]) - on its target card: activated abilities of that card cost {N} less,
//never below one mana (Training Grounds, Heartstone, Zirda). N is read when the cost is paid, so
//abilitycostless(power) follows Agatha's power. nonmana leaves mana abilities alone.
class AAbilityCostLess: public MTGAbility
{
public:
    string amount;
    bool nonMana;
    bool equipTarget; //abilitycostless(N,eqptarget): equip abilities that target this card cost less (Fervent Champion)
    MTGCardInstance * granter; //the card the effect comes from: a lord repoints source to each card it covers
    AAbilityCostLess(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, string amount, bool nonMana, bool equipTarget = false);
    int currentAmount();
    int addToGame();
    int destroy();
    const string getMenuText();
    AAbilityCostLess * clone() const;
};

class AAlterCost: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(manaReducer);
    }
MTGCardInstance * manaReducer;
    int amount;
    int tempAmount;
    int type;
    string changing; //a number that changes, counted again after a draw or a new phase
    bool applied, countAgain;
    void apply();
    void undo();
    int counted();
    int receiveEvent(WEvent * event);
    void Update(float dt);
    AAlterCost(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int amount, int type);
    int addToGame();
    //changecost(colorless:-powertotalinplay) recompute: the formula is kept and re-read every update,
    //so the discount follows the board (Volcanic Salvo). A plain number never changes.
    string amountExpr;
    void applyAmount(MTGCardInstance * card, int amt, bool add);
    int destroy();
    int testDestroy();
    void refreshCost(MTGCardInstance * card = NULL);
    void increaseTheCost(MTGCardInstance * card = NULL);
    void decreaseTheCost(MTGCardInstance * card = NULL);
    AAlterCost * clone() const;
    ~AAlterCost();
};

//------------------------------------
class ATransformer: public MTGAbility
{
public:
    list<int> abilities;
    list<int> types;
    list<int> colors;
    list<int> oldcolors;
    list<int> oldtypes;
    vector<int> dontremove;
    bool removemc;
    bool removeAllColors;
    bool addNewColors;
    bool remove;
    bool removeCreatureSubtypes;
    bool removeTypes;
    bool removeAllSubtypes;
    string menu;
    
    string newpower;
    bool newpowerfound;
    string newtoughness;
    bool newtoughnessfound;

    map<Damageable *, vector<MTGAbility *> > newAbilities;
    virtual void forget(const std::set<ActionElement *> & gone);
    vector<string> newAbilitiesList;
    bool newAbilityFound;
    bool asked; //its questions ("may ...") were asked before: not again each time the card changes a little
    bool aForever;
    bool UYNT;
    bool UENT;
    int myCurrentTurn;
    int controllerId;
    string menutext; //this overrides the previous.
    ATransformer(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, string stypes, string sabilities,string newpower, bool newpowerfound,string newtoughness, bool newtoughnessfound,vector<string> newAbilitiesList, bool newAbilityFound = false, bool aForever = false, bool UYNT = false, bool UENT = false, string menutext = "");
    int addToGame();
    int reapplyCountersBonus(MTGCardInstance * rtarget= NULL, bool powerapplied=false, bool toughnessapplied=false);
    int testDestroy();
    int destroy();
    const string getMenuText();
    ATransformer * clone() const;
    ~ATransformer();
};

//Adds types/abilities/changes color to a card (generally until end of turn)
class ATransformerInstant: public InstantAbility
{
public:
    ATransformer * ability;
    string newpower;
    bool newpowerfound;
    string newtoughness;
    bool newtoughnessfound;
    vector<string> newAbilitiesList;
    map<Damageable *, vector<MTGAbility *> > newAbilities;
    virtual void forget(const std::set<ActionElement *> & gone);
    bool newAbilityFound;
    bool aForever;
    bool UYNT;
    bool UENT;
    string menu;

    ATransformerInstant(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, string types = "", string abilities = "",string newpower = "", bool newpowerfound = false, string newtoughness = "", bool newtoughnessfound = false, vector<string>newAbilitiesList = vector<string>(), bool newAbilityFound = false, bool aForever = false, bool UYNT = false, bool UENT = false, string menutext = "");
    int resolve();
    const string getMenuText();
    ATransformerInstant * clone() const;
    ~ATransformerInstant();
};

//Adds types/abilities/changes color to a card (generally until end of turn)
class PTInstant: public InstantAbility
{
public:
    APowerToughnessModifier * ability;
    WParsedPT * wppt;
    string s;
    bool nonstatic;
    int lastTriggeredTurn;
    WParsedPT * newWppt;
    bool uynt; //"until your next turn" rather than until end of turn
    PTInstant(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, WParsedPT * wppt, string s = "", bool nonstatic = false);
    int resolve();
    const string getMenuText();
    PTInstant * clone() const;
    ~PTInstant();
};

//ExaltedAbility (Shards of Alara)
class AExalted: public TriggeredAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        TriggeredAbility::reach(refs);
        refs.add(luckyWinner);
    }
    int power, toughness;
    MTGCardInstance * luckyWinner;
    AExalted(GameObserver* observer, int _id, MTGCardInstance * _source, int _power = 1, int _toughness = 1) :
        TriggeredAbility(observer, _id, _source), power(_power), toughness(_toughness)
    {
        luckyWinner = NULL;
    }

    int triggerOnEvent(WEvent * event)
    {
        if (WEventPhaseChange* pe = dynamic_cast<WEventPhaseChange*>(event))
        {
            if (luckyWinner && MTG_PHASE_AFTER_EOT == pe->from->id)
            {
                luckyWinner = NULL;
            }

            if (MTG_PHASE_COMBATATTACKERS == pe->from->id)
            {
                int nbattackers = 0;
                MTGGameZone * z = source->controller()->game->inPlay;
                int nbcards = z->nb_cards;
                for (int i = 0; i < nbcards; ++i)
                {
                    MTGCardInstance * c = z->cards[i];
                    if (c->attacker)
                    {
                        nbattackers++;
                        luckyWinner = c;
                    }
                }
                if (nbattackers == 1)
                    return 1;
                else
                    luckyWinner = NULL;
            }
        }
        return 0;
    }

    int resolve()
    {
        if (!luckyWinner) return 0;
        PTInstant * a = NEW PTInstant(game, this->GetId(), source, luckyWinner,NEW WParsedPT(1,1));
        GenericInstantAbility * wrapper = NEW GenericInstantAbility(game, 1, source,luckyWinner, a);
        wrapper->addToGame();
        luckyWinner = NULL;
        return 1;
    }

    const string getMenuText()
    {
        return "Exalted";
    }

    AExalted * clone() const
    {
        return NEW AExalted(*this);
    }
};

//switch p/t ueot
class ASwapPTUEOT: public InstantAbility
{
public:
    ASwapPT * ability;
    ASwapPTUEOT(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target);
    int resolve();
    const string getMenuText();
    ASwapPTUEOT * clone() const;
    ~ASwapPTUEOT();
};

class APreventDamageTypes: public MTGAbility
{
public:
    string to, from;
    REDamagePrevention * re;
    int type;
    int millPrevented;
    string ofEach; //empty: all of the damage
    MTGAbility * whenPrevented;
    virtual void reach(CardRefs & refs);
    virtual void forget(const std::set<ActionElement *> & gone);

    APreventDamageTypes(GameObserver* observer, int id, MTGCardInstance * source, string to, string from, int type = 0);
    int addToGame();
    int destroy();
    APreventDamageTypes * clone() const;
    ~APreventDamageTypes();
};
//prevent counters
class ACounterShroud: public MTGAbility
{
public:
    TargetChooser * csTc;
    Counter * counter;
    RECountersPrevention * re;
    ACounterShroud(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target,TargetChooser * tc, Counter * counter = NULL);
    int addToGame();
    int destroy();
    ACounterShroud * clone() const;
    ~ACounterShroud();
};
//track an effect using counters.
class ACounterTracker: public MTGAbility
{
public:
    string scounter;
    int removed;
    ACounterTracker(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, string scounter = "");
    int addToGame();
    int destroy();
    int testDestroy();
    ACounterTracker * clone() const;
    ~ACounterTracker();
};
//Remove all abilities from target
class ALoseAbilities: public MTGAbility
{
public:
    vector <MTGAbility *> storedAbilities;
    //Keyword abilities (flying, vigilance...) this effect switched off, put back on destroy.
    vector <int> clearedKeywords;
    virtual void reach(CardRefs & refs);
    virtual void forget(const std::set<ActionElement *> & gone);
    ALoseAbilities(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target);
    int addToGame();
    int destroy();
    ALoseAbilities * clone() const;
};

//Remove subtypes (of a given type) from target
class ALoseSubtypes: public MTGAbility
{
public:
    int parentType;
    bool specificType; // added to remove a specific type (e.g. "Conversion").
    vector <int> storedSubtypes;
    ALoseSubtypes(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int parentType, bool specificType = false);
    int addToGame();
    int destroy();
    ALoseSubtypes * clone() const;
};

//Adds types/abilities/P/T to a card (until end of turn)
class APreventDamageTypesUEOT: public InstantAbility
{
public:
    APreventDamageTypes * ability;
    vector<APreventDamageTypes *> clones;
    int type;
    APreventDamageTypesUEOT(GameObserver* observer, int id, MTGCardInstance * source, string to, string from, int type = 0);
    int resolve();
    int destroy();
    const string getMenuText();
    APreventDamageTypesUEOT * clone() const;
    ~APreventDamageTypesUEOT();
};

//vanishing
class AVanishing: public MTGAbility
{
public:
    int timeLeft;
    int amount;
    string counterName;
    int next;

    AVanishing(GameObserver* observer, int _id, MTGCardInstance * card, ManaCost * _cost, int restrictions = 0,int amount = 0,string counterName = "");
    void Update(float dt);
    int resolve();
    const string getMenuText();
    AVanishing * clone() const;
    ~AVanishing();
};

//Produce Mana when tapped for mana...
class AProduceMana: public MTGAbility
{
public:
    string ManaDescription;
    string mana[5];

    AProduceMana(GameObserver* observer, int _id, MTGCardInstance * _source, string _ManaDescription);
    int receiveEvent(WEvent * event);
    int produce();
    const string getMenuText();
    //virtual ostream& toString(ostream& out) const;
    AProduceMana * clone() const;
    ~AProduceMana();
};

//Produce Mana when a mana is engaged...
class AEngagedManaAbility: public MTGAbility
{
public:
    string colorname;
    AEngagedManaAbility(GameObserver* observer, int _id, MTGCardInstance * _source, string _colorname) :
    MTGAbility(observer, _id, _source)
    {
        colorname = _colorname;
    }
    int receiveEvent(WEvent * event)
    {
        if(WEventEngageMana * isManaProduced = dynamic_cast<WEventEngageMana *> (event))
        {
            //"any": one mana for each tapping (Mana Flare), "each": one for each mana (Mana Reflection), a color: one if there is some of it
            const bool more = colorname == "any" ? isManaProduced->first : colorname == "each"
                || (isManaProduced->firstOfColor && isManaProduced->color == Constants::GetColorStringIndex(colorname));
            if ((isManaProduced->card == source) && more)
            {
                source->controller()->getManaPool()->add(isManaProduced->color,1,source,true);
            }
        }
        return 1;
    }
    AEngagedManaAbility * clone() const
    {
        return NEW AEngagedManaAbility(*this);
    }
};

//Upkeep Cost
class AUpkeep: public ActivatedAbility, public NestedAbility
{
public:
    int paidThisTurn;
    int phase;
    int once;
    bool Cumulative;
    int currentage;
    ManaCost * backupMana;

    AUpkeep(GameObserver* observer, int _id, MTGCardInstance * card, MTGAbility * a, ManaCost * _cost, int restrictions = 0, int _phase =
        MTG_PHASE_UPKEEP, int _once = 0, bool Cumulative = false);
    int receiveEvent(WEvent * event);
    void Update(float dt);
    int isReactingToClick(MTGCardInstance * card, ManaCost * mana = NULL);
    int resolve();
    const string getMenuText();
    virtual ostream& toString(ostream& out) const;
    AUpkeep * clone() const;
    ~AUpkeep();
};

//phase based actions
class APhaseAction: public MTGAbility
{
public:
    string psMenuText;
    int abilityId;
    string sAbility;
    int phase;
    MTGAbility * ability;
    bool forcedestroy;
    bool next;
    bool myturn;
    bool opponentturn;
    bool once;
    bool checkexile;
    bool begun;
    Player * abilityOwner;

    APhaseAction(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * target, string sAbility, int restrictions = 0, int _phase =
        MTG_PHASE_UPKEEP, bool forcedestroy = false, bool next = true, bool myturn = true, bool opponentturn = true, bool once = false, bool checkexile = false);
    void Update(float dt);
    int resolve();
    const string getMenuText();
    APhaseAction * clone() const;
    ~APhaseAction();
};

//Adds types/abilities/P/T to a card (until end of turn)
class APhaseActionGeneric: public InstantAbility
{
public:
    string sAbility;
    APhaseAction * ability;
    APhaseActionGeneric(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * target, string sAbility, int restrictions = 0, int _phase =
            MTG_PHASE_UPKEEP, bool forcedestroy = false, bool next = true, bool myturn = false, bool opponentturn = false, bool once = false, bool checkexile = false);
    int resolve();
    const string getMenuText();
    APhaseActionGeneric * clone() const;
    ~APhaseActionGeneric();

};

//AAttackSetCost
class AAttackSetCost: public MTGAbility
{
public:
    string number;
    bool pw;
    AAttackSetCost(GameObserver* observer, int _id, MTGCardInstance * _source, string number, bool pw = false);
    void Update(float dt);
    int addToGame();
    int destroy();
    const string getMenuText();
    AAttackSetCost * clone() const;
};

//ABlockSetCost
class ABlockSetCost: public MTGAbility
{
public:
    string number;
    ABlockSetCost(GameObserver* observer, int _id, MTGCardInstance * _source, string number);
    void Update(float dt);
    int addToGame();
    int destroy();
    const string getMenuText();
    ABlockSetCost * clone() const;
};

//ASeize
class ASeize: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(Seized);
    }
    MTGCardInstance * Seized;
    Player * previousController;
    bool resolved;
    ASeize(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target);
    void Update(float dt);
    void resolveSeize();
    int resolve();
    int receiveEvent(WEvent * event);
    const string getMenuText();
    ASeize * clone() const;
    ~ASeize();
private:
    void returntoOwner(MTGCardInstance *_target);
};

//SeizeWrapper
class ASeizeWrapper: public InstantAbility
{
public:
    ASeize * ability;
    MTGAbility * andAbility;
    ASeizeWrapper(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target);
    int resolve();
    const string getMenuText();
    ASeizeWrapper * clone() const;
    ~ASeizeWrapper();

};

//AShackle
class AShackle: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(Shackled);
    }
    MTGCardInstance * Shackled;
    Player * previousController;
    bool resolved;
    AShackle(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target);
    void Update(float dt);
    void resolveShackle();
    int resolve();
    const string getMenuText();
    AShackle * clone() const;
    ~AShackle();
private:
    void returntoOwner(MTGCardInstance *_target);
};

//ShackleWrapper
class AShackleWrapper: public InstantAbility
{
public:
    AShackle * ability;
    AShackleWrapper(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target);
    int resolve();
    const string getMenuText();
    AShackleWrapper * clone() const;
    ~AShackleWrapper();

};

//Grant
class AGrant : public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(Blessed);
    }
    MTGCardInstance * Blessed;
    bool resolved;
    MTGAbility * Granted;
    MTGAbility * toGrant;
    AGrant(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target, MTGAbility * toGrant);
    void Update(float dt);
    void resolveGrant();
    int resolve();
    const string getMenuText();
    AGrant * clone() const;
    ~AGrant();
private:
    void removeGranted(MTGCardInstance *_target);
};

//GrantWrapper
class AGrantWrapper : public InstantAbility
{
public:
    AGrant * ability;
    MTGAbility * Granted;
    AGrantWrapper(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target, MTGAbility * toGrant);
    int resolve();
    const string getMenuText();
    AGrantWrapper * clone() const;
    ~AGrantWrapper();

};

//ABlink
class ABlink: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(Blinked);
    }
    bool blinkueot;
    bool blinkForSource;
    bool blinkhand;
    MTGCardInstance * Blinked;
    bool resolved;
    int madeInEndStepOf; //the turn: "the next end step" is not the one it was made in
    bool untilItLeaves; //"exile it until this leaves the battlefield" (Banisher Priest), not "when this leaves, return it" (Oblivion Ring)
    MTGAbility * stored;
    ABlink(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target, bool blinkueot = false, bool blinkForSource = false, bool blinkhand = false, MTGAbility * stored = NULL);
    void Update(float dt);
    void resolveBlink();
    int resolve();
    const string getMenuText();
    ABlink * clone() const;
    ~ABlink();
private:
    void returnCardIntoPlay(MTGCardInstance *_target);
};

//blinkinstant
class ABlinkGeneric: public InstantAbility
{
public:
    bool blinkueot;
    bool blinkForSource;
    bool blinkhand;
    ABlink * ability;
    MTGAbility * stored;
    ABlinkGeneric(GameObserver* observer, int _id, MTGCardInstance * card, MTGCardInstance * _target, bool blinkueot=false, bool blinkForSource = false, bool blinkhand = false, MTGAbility * stored = NULL);
    int resolve();
    const string getMenuText();
    ABlinkGeneric * clone() const;
    ~ABlinkGeneric();

};

class AManaPoolSaver: public MTGAbility
{
public:
    string Color;
    bool OtherPlayer;
    bool RemovePool;
    AManaPoolSaver(GameObserver* observer, int id, MTGCardInstance * source, string Color = "", bool otherPlayer = false, bool removePool = false);
    int addToGame();
    int destroy();
    AManaPoolSaver * clone() const;
    ~AManaPoolSaver();
};

class ADrawReplacer: public MTGAbility
{
public:
    REDrawReplacement * re;
    MTGAbility * replacer;
    bool OtherPlayer;
    ADrawReplacer(GameObserver* observer, int id, MTGCardInstance * source, MTGAbility * _replace = NULL, bool otherPlayer = false);
    int addToGame();
    int destroy();
    ADrawReplacer * clone() const;
    ~ADrawReplacer();
};
/*
 Specific Classes
 */

// 1092 Specific to Aladdin's Lamp
class AAladdinsLamp: public TargetAbility
{
public:
    CardDisplay cd;
    int nbcards;
    int init;

    AAladdinsLamp(GameObserver* observer, int id, MTGCardInstance * card) :
        TargetAbility(observer, id, card), cd(1, game, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2, NULL)
    {
        setCost(NEW ManaCost(), true);
        getCost()->x();
        int zones[] = { MTGGameZone::MY_LIBRARY };
        tc = NEW TargetZoneChooser(game, zones, 1, source);
        nbcards = 0;
        init = 0;
    }

    void Update(float dt)
    {
        if (waitingForAnswer)
        {
            if (!init)
            {
                cd.resetObjects();
                int wished = game->currentlyActing()->getManaPool()->getConvertedCost();
                game->currentlyActing()->getManaPool()->pay(getCost());
                nbcards = 0;
                MTGGameZone * library = game->currentlyActing()->game->library;
                while (nbcards < wished)
                {
                    cd.AddCard(library->cards[library->nb_cards - 1 - nbcards]);
                    nbcards++;
                }
                init = 1;
                Render(dt);
            }
            cd.Update(dt);

            //      cd.CheckUserInput(dt);
        }
    }

    using TargetAbility::Render;
    void Render(float)
    {
        if (waitingForAnswer)
        {
            cd.Render();
        }
    }

    int fireAbility()
    {
        source->tap();
        MTGLibrary * library = game->currentlyActing()->game->library;
                MTGHand * hand = game->currentlyActing()->game->hand;
        MTGCardInstance * card = library->removeCard(tc->getNextCardTarget());
        //library->shuffleTopToBottom(nbcards - 1);
        hand->addCard(card);
        init = 0;
        return 1;
    }

    int resolve()
    {
        return 1;
    }
    ;

    virtual ostream& toString(ostream& out) const
    {
        out << "AAladdinsLamp ::: cd : " << cd << " ; nbcards  : " << nbcards << " ; init : " << init << " (";
        return TargetAbility::toString(out) << ")";
    }
    AAladdinsLamp * clone() const
    {
        return NEW AAladdinsLamp(*this);
    }
};

// Armageddon Clock
class AArmageddonClock: public MTGAbility
{
public:
    int counters;
    ManaCost cost;
    AArmageddonClock(GameObserver* observer, int id, MTGCardInstance * _source) :
        MTGAbility(observer, id, _source)
    {
        counters = 0;
        std::vector<int16_t> _cost;
        _cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        _cost.push_back(4);
        cost = ManaCost(_cost, 1);
    }

    void Update(float)
    {
        if (newPhase != currentPhase)
        {
            if (newPhase == MTG_PHASE_UPKEEP && game->currentPlayer->game->inPlay->hasCard(source))
            {
                counters++;
            }
            else if (newPhase == MTG_PHASE_DRAW && counters > 0 && game->currentPlayer->game->inPlay->hasCard(source))
            { //End of upkeep = beginning of draw
                game->mLayers->stackLayer()->addDamage(source, game->players[0],
                        counters);
                game->mLayers->stackLayer()->addDamage(source, game->players[1],
                        counters);
            }
        }
    }
    int isReactingToClick(MTGCardInstance * _card, ManaCost * = NULL)
    {
        if (counters > 0 && _card == source && currentPhase == MTG_PHASE_UPKEEP)
        {
            if (game->currentlyActing()->getManaPool()->canAfford(&cost,_card->has(Constants::ANYTYPEOFMANAABILITY)))
            {
                return 1;
            }
        }
        return 0;
    }

    int reactToClick(MTGCardInstance * _card)
    {
        if (!isReactingToClick(_card)) return 0;
        game->currentlyActing()->getManaPool()->pay(&cost);
        counters--;
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AArmageddonClock ::: counters : " << counters << " ; cost : " << cost << " (";
        return MTGAbility::toString(out) << ")";
    }
    AArmageddonClock * clone() const
    {
        return NEW AArmageddonClock(*this);
    }
};

//1102: Conservator
class AConservator: public MTGAbility
{
public:
    int canprevent;
    ManaCost cost;
    AConservator(GameObserver* observer, int _id, MTGCardInstance * _source) :
        MTGAbility(observer, _id, _source)
    {
        canprevent = 0;
        std::vector<int16_t> _cost;
        _cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        _cost.push_back(2);
        cost = ManaCost(_cost, 1);
    }

    int alterDamage(Damage * damage)
    {
        if (canprevent && damage->target == source->controller())
        {
            if (damage->damage >= canprevent)
            {
                damage->damage -= canprevent;
                canprevent = 0;
            }
            else
            {
                canprevent -= damage->damage;
                damage->damage = 0;
            }
        }
        return 1;
    }
    int alterDamage()
    {
        if (canprevent)
        {
            ActionStack * stack = game->mLayers->stackLayer();
            for (int i = stack->mObjects.size() - 1; i >= 0; i--)
            {
                if (!canprevent) return 1;
                Interruptible * current = ((Interruptible *) stack->mObjects[i]);
                if (current->type == ACTION_DAMAGE && current->state == NOT_RESOLVED)
                {
                    Damage * damage = (Damage *) current;
                    alterDamage(damage);
                }
                else if (current->type == ACTION_DAMAGES && current->state == NOT_RESOLVED)
                {
                    DamageStack * damages = (DamageStack *) current;
                    for (int j = damages->mObjects.size() - 1; j >= 0; j--)
                    {
                        alterDamage(((Damage *) damages->mObjects[j]));
                    }
                }
            }
        }
        return 1;
    }

    void Update(float)
    {
        alterDamage();
    }

    int isReactingToClick(MTGCardInstance * _card, ManaCost * = NULL)
    {
        if (_card == source && game->currentlyActing()->game->inPlay->hasCard(source) && !_card->isTapped())
        {
            if (game->currentlyActing()->getManaPool()->canAfford(&cost,_card->has(Constants::ANYTYPEOFMANAABILITY)))
            {
                return 1;
            }
        }
        return 0;
    }

    int reactToClick(MTGCardInstance * _card)
    {
        if (!isReactingToClick(_card)) return 0;
        game->currentlyActing()->getManaPool()->pay(&cost);
        source->tap();
        canprevent = 2;
        alterDamage();
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AConservator ::: canprevent : " << canprevent << " ; cost : " << cost << " (";
        return MTGAbility::toString(out) << ")";
    }
    AConservator * clone() const
    {
        return NEW AConservator(*this);
    }
};

//Kjeldoran Frostbeast
class AKjeldoranFrostbeast: public MTGAbility
{
public:
    MTGCardInstance * opponents[20];
    int nbOpponents;
    AKjeldoranFrostbeast(GameObserver* observer, int _id, MTGCardInstance * _source) :
        MTGAbility(observer, _id, _source)
    {
        nbOpponents = 0;
    }

    void Update(float)
    {
        if (newPhase != currentPhase)
        {
            if (newPhase == MTG_PHASE_COMBATEND)
            {
                nbOpponents = 0;
                MTGCardInstance * opponent = source->getNextOpponent();
                while (opponent)
                {
                    opponents[nbOpponents] = opponent;
                    nbOpponents++;
                    opponent = source->getNextOpponent(opponent);
                }
                if (source->isInPlay(game))
                {
                    for (int i = 0; i < nbOpponents; i++)
                    {
                        opponents[i]->destroy();
                    }
                }
            }
        }
    }

    int testDestroy()
    {
        if (!game->isInPlay(source) && currentPhase != MTG_PHASE_UNTAP)
        {
            return 0;
        }
        else
        {
            return MTGAbility::testDestroy();
        }
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AKjeldoranFrostbeast ::: opponents : " << opponents << " ; nbOpponents : " << nbOpponents << " (";
        return MTGAbility::toString(out) << ")";
    }
    AKjeldoranFrostbeast * clone() const
    {
        return NEW AKjeldoranFrostbeast(*this);
    }
};

//1143 Animate Dead
class AAnimateDead: public MTGAbility
{
public:
    AAnimateDead(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        MTGAbility(observer, _id, _source, _target)
    {
        MTGCardInstance * card = _target;

        //Put the card in play again, with all its abilities !
        //AbilityFactory af;
        MTGCardInstance * copy = card && card->currentZone == card->controller()->game->graveyard ?
            source->controller()->game->putInZone(card, card->controller()->game->graveyard, source->controller()->game->temp) : NULL;
        if (!copy) //put on a creature that is already in play (Boonweaver Giant): it can't enchant that
        {
            target = NULL;
            return;
        }
        Spell * spell = NEW Spell(game, copy);
        spell->resolve();
        target = spell->source;
        card = spell->source;
        card->power--;
        card->life = card->toughness;
        delete spell;
    }

    int destroy()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (!card)
            return 1;
        card->power++;
        card->controller()->game->putInZone(card, card->controller()->game->inPlay, card->owner->game->graveyard);
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AAnimateDead ::: (";
        return MTGAbility::toString(out) << ")";
    }
    AAnimateDead * clone() const
    {
        return NEW AAnimateDead(*this);
    }
};

//1159 Erg Raiders
class AErgRaiders: public MTGAbility
{
public:
    int attackedThisTurn;
    AErgRaiders(GameObserver* observer, int _id, MTGCardInstance * _source) :
        MTGAbility(observer, _id, _source)
    {
        attackedThisTurn = 1;
    }

        void Update(float)
        {
            if (newPhase != currentPhase)
            {
                Player * controller = source->controller();
                if(newPhase == MTG_PHASE_ENDOFTURN)
                {
                    if(!attackedThisTurn && game->currentPlayer == source->controller() && !source->fresh)
                        game->mLayers->stackLayer()->addDamage(source, controller, 2);
                }
                else if (newPhase == MTG_PHASE_UNTAP)
                {

                    if (game->currentPlayer == controller)
                    {
                        attackedThisTurn = 0;
                    }
                }
            }
        }
    
    int receiveEvent(WEvent * event)
    {
        WEventCardAttacked * attacked = dynamic_cast<WEventCardAttacked *> (event);
        if (attacked && !attacked->card->didblocked && attacked->card == source)
        {
            attackedThisTurn = 1;
            return 1;
        }
        return 0;
    }

    AErgRaiders * clone() const
    {
        return NEW AErgRaiders(*this);
    }
};

//Fastbond
class AFastbond: public TriggeredAbility
{
public:

    TargetChooser * counter;
    MaxPerTurnRestriction * landsRestriction;
    int landsPlayedThisTurn;
    AFastbond(GameObserver* observer, int _id, MTGCardInstance * card) :
        TriggeredAbility(observer, _id, card)
    {

        counter = NEW TypeTargetChooser(game, "land");
        landsPlayedThisTurn = source->controller()->game->inPlay->seenThisTurn(counter, Constants::CAST_ALL);
        PlayRestrictions * restrictions = source->controller()->game->playRestrictions;
        landsRestriction = restrictions->getMaxPerTurnRestrictionByTargetChooser(counter);
        restrictions->removeRestriction(landsRestriction);

    }

    void Update(float dt)
    {
        if (newPhase != currentPhase && newPhase == MTG_PHASE_UNTAP)
        {
            landsPlayedThisTurn = 0;
        }
        TriggeredAbility::Update(dt);
    }

    int trigger()
    {
        int landsPlayedThisTurnUpdated = source->controller()->game->inPlay->seenThisTurn(counter, Constants::CAST_ALL);
        if (landsPlayedThisTurnUpdated > 1 && landsPlayedThisTurnUpdated > landsPlayedThisTurn)
        {
            landsPlayedThisTurn = landsPlayedThisTurnUpdated;
            return 1;
        }
        return 0;
    }

    int resolve()
    {
        game->mLayers->stackLayer()->addDamage(source, source->controller(), 1);
        game->mLayers->stackLayer()->resolve();
        return 1;
    }

    int destroy()
    {
        PlayRestrictions  * restrictions = source->controller()->game->playRestrictions;
        if(restrictions->getMaxPerTurnRestrictionByTargetChooser(counter))
            return 1;

        restrictions->addRestriction(landsRestriction);
            return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        return TriggeredAbility::toString(out) << ")";
    }
    AFastbond * clone() const
    {
        return NEW AFastbond(*this);
    }

    ~AFastbond()
    {
        delete counter;
    }
};

//1117 Jandor's Ring
class AJandorsRing: public ActivatedAbility
{
public:
    AJandorsRing(GameObserver* observer, int _id, MTGCardInstance * _source) :
        ActivatedAbility(observer, _id, _source, NEW ManaCost())
    {
        getCost()->add(Constants::MTG_COLOR_ARTIFACT, 2);
        getCost()->addExtraCost(NEW TapCost);
    }

    int isReactingToClick(MTGCardInstance * card, ManaCost * mana = NULL)
    {
        if (!source->controller()->game->library->lastCardDrawn || !source->controller()->game->hand->hasCard(source->controller()->game->library->lastCardDrawn) || !source->controller()->game->library->lastCardDrawn->fresh) return 0;
        return ActivatedAbility::isReactingToClick(card, mana);
    }

    int resolve()
    {
        if (!source->controller()->game->library->lastCardDrawn || !source->controller()->game->hand->hasCard(source->controller()->game->library->lastCardDrawn) || !source->controller()->game->library->lastCardDrawn->fresh) return 0;
        source->controller()->game->putInGraveyard(source->controller()->game->library->lastCardDrawn);
        game->mLayers->stackLayer()->addDraw(source->controller());
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AJandorsRing ::: (";
        return ActivatedAbility::toString(out) << ")";
    }
    AJandorsRing * clone() const
    {
        return NEW AJandorsRing(*this);
    }
};

//Power Leak
class APowerLeak: public TriggeredAbility
{
public:
    int damagesToDealThisTurn;
    ManaCost cost;
    APowerLeak(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        TriggeredAbility(observer, _id, _source, _target)
    {
        cost.add(Constants::MTG_COLOR_ARTIFACT, 1);
        damagesToDealThisTurn = 0;
    }

    void Update(float dt)
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (newPhase != currentPhase && newPhase == MTG_PHASE_UPKEEP && _target->controller() == game->currentPlayer)
        {
            damagesToDealThisTurn = 2;
        }
        TriggeredAbility::Update(dt);
    }

    int isReactingToClick(MTGCardInstance * card, ManaCost * = NULL)
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (damagesToDealThisTurn && currentPhase == MTG_PHASE_UPKEEP && card == source && _target->controller()
                == game->currentPlayer)
        {
            if (game->currentPlayer->getManaPool()->canAfford(&cost,card->has(Constants::ANYTYPEOFMANAABILITY))) return 1;
        }
        return 0;
    }

    int reactToclick(MTGCardInstance *)
    {
        game->currentPlayer->getManaPool()->pay(&cost);
        damagesToDealThisTurn--;
        return 1;
    }

    int trigger()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (newPhase != currentPhase && newPhase == MTG_PHASE_DRAW && _target->controller() == game->currentPlayer)
        {
            if (damagesToDealThisTurn) return 1;
        }
        return 0;
    }

    int resolve()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        game->mLayers->stackLayer()->addDamage(source, _target->controller(), damagesToDealThisTurn);
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "APowerLeak ::: damagesToDealThisTurn : " << damagesToDealThisTurn << " ; cost : " << cost << " (";
        return TriggeredAbility::toString(out) << ")";
    }
    APowerLeak * clone() const
    {
        return NEW APowerLeak(*this);
    }
};

//1176 Sacrifice
class ASacrifice: public InstantAbility
{
public:
    ASacrifice(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (_target->isInPlay(game))
        {
            game->currentlyActing()->game->putInGraveyard(_target);
            int x = _target->getManaCost()->getConvertedCost();
            game->currentlyActing()->getManaPool()->add(Constants::MTG_COLOR_BLACK, x);
        }
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "ASacrifice ::: (";
        return InstantAbility::toString(out) << ")";
    }
    ASacrifice * clone() const
    {
        return NEW ASacrifice(*this);
    }
};

//1288 EarthBind
class AEarthbind: public ABasicAbilityModifier
{
public:
    AEarthbind(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        ABasicAbilityModifier(observer, _id, _source, _target, Constants::FLYING, 0)
    {
        if (value_before_modification)
        {
            Damageable * _target = (Damageable *) target;
            game->mLayers->stackLayer()->addDamage(source, _target, 2);
        }
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AEarthbind ::: (";
        return ABasicAbilityModifier::toString(out) << ")";
    }
    AEarthbind * clone() const
    {
        return NEW AEarthbind(*this);
    }
};

//1291 Fireball
class AFireball: public InstantAbility
{
public:
    AFireball(GameObserver* observer, int _id, MTGCardInstance * card, Spell * spell, int x) :
        InstantAbility(observer, _id, card)
    {
        int nbtargets = spell->getNbTargets();
        int totaldamage = x + 1 - nbtargets;
        int individualdamage = 0;
        if (nbtargets) individualdamage = totaldamage / nbtargets;
        Damageable * _target = spell->getNextDamageableTarget();
        while (_target)
        {
            game->mLayers->stackLayer()->addDamage(source, _target, individualdamage);
            _target = spell->getNextDamageableTarget(_target);
        }
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AFireball ::: (";
        return InstantAbility::toString(out) << ")";
    }
    AFireball * clone() const
    {
        return NEW AFireball(*this);
    }
};

//1351 Island Sanctuary
class AIslandSanctuary: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        for (size_t i = 0; i < effectedCards.size(); ++i)
            refs.add(effectedCards[i]);
    }
    int initThisTurn;
    vector<MTGCardInstance*> effectedCards;
    AIslandSanctuary(GameObserver* observer, int _id, MTGCardInstance * _source) :
        MTGAbility(observer, _id, _source)
    {
        initThisTurn = 0;
    }

    void Update(float)
    {
        if (currentPhase == MTG_PHASE_UNTAP && game->currentPlayer == source->controller())
        {
            initThisTurn = 0;
            for(unsigned int i = 0; i < effectedCards.size(); i++)
            effectedCards.at(i)->basicAbilities[(int)Constants::CANTATTACK] = 0;
            effectedCards.clear();
        }
        if (initThisTurn && currentPhase == MTG_PHASE_COMBATBEGIN && game->currentPlayer != source->controller())
        {
            MTGGameZone * zone = game->currentPlayer->game->inPlay;
            for (int i = 0; i < zone->nb_cards; i++)
            {
                MTGCardInstance * card = zone->cards[i];
                if (!card->has(Constants::FLYING) && !card->has(Constants::ISLANDWALK) && !card->has(Constants::CANTATTACK))
                {
                    card->basicAbilities[(int)Constants::CANTATTACK] = 1;
                    effectedCards.push_back(card);
                }
            }
        }
    }

    int isReactingToClick(MTGCardInstance * card, ManaCost * = NULL)
    {
        if (card == source && game->currentPlayer == card->controller())
        {
        
            Interruptible * action = game->mLayers->stackLayer()->getAt(-1);
            AADrawer * draw = dynamic_cast <AADrawer *> (action);
            if (draw && draw->aType == MTGAbility::STANDARD_DRAW) 
            return 1;
        }
        return 0;
    }

    int reactToClick(MTGCardInstance * card)
    {
        if (!isReactingToClick(card)) return 0;
        game->mLayers->stackLayer()->Remove(game->mLayers->stackLayer()->getAt(-1));
        initThisTurn = 1;
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AIslandSanctuary ::: initThisTurn : " << initThisTurn << " (";
        return MTGAbility::toString(out) << ")";
    }
    AIslandSanctuary * clone() const
    {
        return NEW AIslandSanctuary(*this);
    }
};

//remove or add a phase.
class APhaseAlter: public TriggeredAbility
{
public:
    Targetable * targetPlayerWho;
    bool adding;
    bool applied;
    Player * who;
    string phaseToAlter;
    int phasetoAlter;
    string targetingString;
    string after;
    bool aNext;
    APhaseAlter(GameObserver* observer, int _id, MTGCardInstance * card,Targetable * targetPlayer, bool _adding,string _phaseToAlter,string targeting, bool _aNext,string _after = "") :
        TriggeredAbility(observer, _id, card),targetPlayerWho(targetPlayer),adding(_adding),phaseToAlter(_phaseToAlter),targetingString(targeting),after(_after),aNext(_aNext)
    {
            applied = false;
            who = NULL;
            phasetoAlter = PhaseRing::phaseStrToInt(phaseToAlter);
    }

        int triggerOnEvent(WEvent * event)
        {
            if(!who)
            {
                Player * targetedPlayer = dynamic_cast<Player*>(target);
                if (targetingString.find("targetedplayer") != string::npos && targetedPlayer)
                {
                    who = targetedPlayer;
                }
                else if (targetingString.find("targetedplayer") != string::npos)
                    who = source->playerTarget; //the trigger of an Aura on a player
                if (targetingString.find("controller") != string::npos)
                    who = source->controller();
                if (targetingString.find("opponent") != string::npos)
                    who = source->controller()->opponent();
                if (targetingString.find("targetcontroller") != string::npos)
                    who = source->target?source->target->controller():source->controller();
                if (targetingString.find("owner") != string::npos)
                    who = source->owner;
            }

            if (after == "postbattle")
            {
                if(game->getCurrentGamePhase() < MTG_PHASE_COMBATEND)
                    after = "secondmain";
                else
                    after = "this";
            }

            if (after == "this")//apply it right now.
            {
                if(!applied)
                    if (who == game->currentPlayer)
                    {
                        after = game->phaseRing->phaseIntToStr(game->oldGamePhase);
                        addTheEffect(game->currentPlayer->getId());
                        return 1;
                    }
            }

            if (WEventPhasePreChange* pe = dynamic_cast<WEventPhasePreChange*>(event))
            {
                if (MTG_PHASE_CLEANUP == pe->to->id)
                {
                    if( aNext && applied && who != game->currentPlayer)
                    {
                        forceDestroy = 1;
                    }
                }
                if(adding)
                {
                    if(!applied)
                        if (PhaseRing::phaseStrToInt(after) == pe->to->id && who == game->currentPlayer)
                        {
                            pe->eventChanged = true;
                            return 1;
                        }
                }
                else if (PhaseRing::phaseStrToInt(phaseToAlter) == pe->to->id && who == game->currentPlayer)
                {
                    pe->eventChanged = true;
                    return 1;
                }
            }
            return 0;
        }

    int resolve()
    {
        for (int i = 0; i < 2; i++)
        {
            if(who == game->players[i] && game->currentPlayer == game->players[i])
            {
                addTheEffect(i);
            }
        }
        return 1;
    }
    void addTheEffect(int i)
    {
        int turnSteps = game->phaseRing->turn.size();
        if(adding && !applied)
        {
            if(phaseToAlter == "combatphases")
            {
                game->phaseRing->addCombatAfter(game->players[i], PhaseRing::phaseStrToInt(after));
            }
            else if(phaseToAlter == "combatphaseswithmain")
            {
                game->phaseRing->addCombatAfter(game->players[i], PhaseRing::phaseStrToInt(after),true);
            }
            else
                game->phaseRing->addPhaseAfter(PhaseRing::phaseStrToInt(phaseToAlter), game->players[i], PhaseRing::phaseStrToInt(after));
        }
        else if(!adding)
            game->phaseRing->removePhase(PhaseRing::phaseStrToInt(phaseToAlter));
        int turnAfterChange = game->phaseRing->turn.size();
        if(turnSteps != turnAfterChange)
            applied = true;
        return;
    }

    void removeTheEffect(int i)//readd this!!!!!!!!!!!!!
    {
        if(applied)
        {
            if(adding)
                game->phaseRing->removePhase(PhaseRing::phaseStrToInt(phaseToAlter));
            else
                game->phaseRing->addPhaseAfter(PhaseRing::phaseStrToInt(phaseToAlter), game->players[i], PhaseRing::phaseStrToInt(after));
            applied = false;
        }
        return;
    }

    int testDestroy()
    {
        if(forceDestroy != -1)
            return 1;
        if(!(source->hasType(Subtypes::TYPE_INSTANT)||source->hasType(Subtypes::TYPE_SORCERY)) && !source->isInPlay(game))
            return 1;
        return 0;
    }

    int destroy()
    {
        for (int i = 0; i < 2; i++)
        {
            if(who == game->players[i] && game->currentPlayer == game->players[i])
            {
                removeTheEffect(i);
            }
        }
        return 1;
    }

    const string getMenuText()
    {
        return "Phase Alter";
    }

    APhaseAlter * clone() const
    {
        return NEW APhaseAlter(*this);
    }
};
//Generic Millstone
class AADepleter: public ActivatedAbilityTP
{
public:
    MTGAbility * andAbility;
    string nbcardsStr;
    bool toexile;
    bool colorrepeat;
    bool namerepeat;
    AADepleter(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target,string nbcardsStr, ManaCost * _cost = NULL,
    int who = TargetChooser::UNSET, bool toexile = false, bool colorrepeat = false, bool namerepeat = false);
    int resolve();
    const string getMenuText();
    AADepleter * clone() const;
    ~AADepleter();
};


//AACascade
class AACascade: public ActivatedAbility
{
public:
    string nbcardsStr;
    MTGCardInstance * castingThis;
    vector<MTGCardInstance*>selectedCards;
    vector<MTGCardInstance *>oldOrder;
    vector<MTGCardInstance *>newOrder;
    AACascade(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, string nbcardsStr, ManaCost * _cost = NULL);
    int resolve();
    void toCastCard(MTGCardInstance * card);
    const string getMenuText();
    AACascade * clone() const;
};

//Generic skip turn/extra turn
//Discover N (Lost Caverns of Ixalan): exile from the top until a nonland card with mana value
//N or less, then cast it free or put it in hand; the rest go to the bottom. Cascade's shape,
//but cascade hardcodes its threshold to the SOURCE's mana value, which discover does not use.
//explore:N - the TARGET creature (or the source, with no target) explores N times. _EXPLORES_ can
//only make its own source explore; this is for "target creature you control explores".
class AAExplore: public ActivatedAbility
{
public:
    int times;
    string menuText;
    MTGCardInstance * binThis;
    AAExplore(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, int times, string menuText = "", MTGCardInstance * binThis = NULL, ManaCost * _cost = NULL);
    int resolve();
    void offerChoice(MTGCardInstance * explorer, MTGCardInstance * revealed, int remaining);
    const string getMenuText();
    AAExplore * clone() const;
};

//millchoose(N,filter) - mill N, then you may put ONE milled card matching filter into your hand, chosen
//from a menu naming the milled cards ("from among them"). Issue #45.
class AAMillChoose: public ActivatedAbility
{
public:
    string countStr;
    string filter;
    string destination; //"myhand" (default) or "mylibrary" (top of library)
    AAMillChoose(GameObserver* observer, int _id, MTGCardInstance * _source, string countStr, string filter, string destination = "myhand", ManaCost * _cost = NULL);
    int resolve();
    const string getMenuText();
    AAMillChoose * clone() const;
};

class AADiscover: public ActivatedAbility
{
public:
    string amountStr;
    MTGCardInstance * castingThis;
    vector<MTGCardInstance *>selectedCards;
    int who; //who discovers: the source's controller unless told otherwise (Zoyowa's Justice)
    AADiscover(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, string amountStr, ManaCost * _cost = NULL, int who = TargetChooser::UNSET);
    int resolve();
    void offerChoice(MTGCardInstance * card);
    const string getMenuText();
    AADiscover * clone() const;
};

//Generic skip turn/extra turn
class AAModTurn: public ActivatedAbilityTP
{
public:
    string nbTurnStr;

    AAModTurn(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target,string nbTurnStr, ManaCost * _cost = NULL,
            int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAModTurn * clone() const;
};

//Shuffle
class AAShuffle: public ActivatedAbilityTP
{
public:
    MTGAbility * andAbility;
    AAShuffle(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, ManaCost * _cost = NULL, int who =
            TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AAShuffle * clone() const;
    ~AAShuffle();
};

//Mulligan
class AAMulligan: public ActivatedAbilityTP
{
public:
    AAMulligan(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, ManaCost * _cost = NULL, int who =
            TargetChooser::UNSET);
    bool mulliganWindowOpen();
    int isReactingToClick(MTGCardInstance * card, ManaCost * mana = NULL);
    int resolve();
    const string getMenuText();
    AAMulligan * clone() const;
};

//Remove Mana From ManaPool
class AARemoveMana: public ActivatedAbilityTP
{
public:
    ManaCost * mManaDesc;
    bool mRemoveAll;
    bool forceclean;
    AARemoveMana(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target, string ManaDesc, int who = TargetChooser::UNSET, bool forceclean = false);
    int resolve();
    const string getMenuText();
    AARemoveMana * clone() const;
    ~AARemoveMana();
};

//Random Discard
class AARandomDiscarder: public ActivatedAbilityTP
{
public:
    string nbcardsStr;

    AARandomDiscarder(GameObserver* observer, int _id, MTGCardInstance * card, Targetable * _target,string nbcardsStr, ManaCost * _cost = NULL,
             int who = TargetChooser::UNSET);
    int resolve();
    const string getMenuText();
    AARandomDiscarder * clone() const;
};

//Rampage ability
class ARampageAbility: public MTGAbility
{
public:
    int nbOpponents;
    int PowerModifier;
    int ToughnessModifier;
    int MaxOpponent;

    ARampageAbility(GameObserver* observer, int _id, MTGCardInstance * _source, int _PowerModifier, int _ToughnessModifier, int _MaxOpponent) :
        MTGAbility(observer, _id, _source)
    {
        PowerModifier = _PowerModifier;
        ToughnessModifier = _ToughnessModifier;
        MaxOpponent = _MaxOpponent;
        nbOpponents = 0;
    }
    int receiveEvent(WEvent * event)
    {
        if (dynamic_cast<WEventBlockersChosen*> (event))
        {
            nbOpponents = source->blockers.size();
            if (nbOpponents <= MaxOpponent) return 0;
            if(source->isSwitchedPT)
            {
                source->switchPT(false);
                source->addptbonus(PowerModifier * (nbOpponents - MaxOpponent),ToughnessModifier * (nbOpponents - MaxOpponent));
                source->switchPT(true);
            }
            else
                source->addptbonus(PowerModifier * (nbOpponents - MaxOpponent),ToughnessModifier * (nbOpponents - MaxOpponent));
        }
        else if (WEventPhaseChange* pe = dynamic_cast<WEventPhaseChange*>(event))
        {
            if (MTG_PHASE_AFTER_EOT == pe->to->id && nbOpponents > MaxOpponent)
            {
                if(source->isSwitchedPT)
                {
                    source->switchPT(false);
                    source->removeptbonus(PowerModifier * (nbOpponents - MaxOpponent),ToughnessModifier * (nbOpponents - MaxOpponent));
                    source->switchPT(true);
                }
                else
                    source->removeptbonus(PowerModifier * (nbOpponents - MaxOpponent),ToughnessModifier * (nbOpponents - MaxOpponent));

                nbOpponents = 0;
            }
        }
        return 1;
    }

    ARampageAbility * clone() const
    {
        return NEW ARampageAbility(*this);
    }
};

//Evole ability
class AEvolveAbility: public MTGAbility
{
public:
    AEvolveAbility(GameObserver* observer, int _id, MTGCardInstance * _source) :
        MTGAbility(observer, _id, _source)
    {
    }
        int receiveEvent(WEvent * event)
        {
            WEventZoneChange * enters = dynamic_cast<WEventZoneChange *> (event);
            if (enters && enters->to == enters->card->controller()->game->inPlay) {
                if(enters->from != enters->card->controller()->game->inPlay && enters->from != enters->card->controller()->opponent()->game->inPlay) { //cards changing from inplay to inplay don't re-enter battlefield
                    if(enters->card->controller() == source->controller() && enters->card->isCreature())
                    {
                        if(enters->card != source && (enters->card->power > source->power || enters->card->toughness > source->toughness))
                        {
                            source->counters->addPlusOnes(1, source);
                        }
                    }
                }
            }
            return 1;
        }

    AEvolveAbility * clone() const
    {
        return NEW AEvolveAbility(*this);
    }
};

//Reduce to .. Ali from Cairo...
class AReduceToAbility: public MTGAbility
{
public:
    string life_s;

    AReduceToAbility(GameObserver* observer, int _id, MTGCardInstance * _source, string _life_s) :
    MTGAbility(observer, _id, _source)
    {
        life_s = _life_s;
    }
    int receiveEvent(WEvent * event)
    {
        if(WEventDamage * isDamaged = dynamic_cast<WEventDamage *> (event))
        {
            if (isDamaged->damage->target->type_as_damageable == Damageable::DAMAGEABLE_PLAYER)
            {
                Player * p = (Player *) isDamaged->damage->target;
                WParsedInt lifetoset(life_s, NULL, source);
                if(p && p == source->controller() && p->life <= lifetoset.getValue() && !p->inPlay()->hasAbility(Constants::CANTCHANGELIFE))
                    p->life = lifetoset.getValue();
            }
        }
        return 1;
    }
    AReduceToAbility * clone() const
    {
        return NEW AReduceToAbility(*this);
    }
};

//flanking ability
class AFlankerAbility: public MTGAbility
{
public:
    MTGCardInstance * opponents[20];
    int nbOpponents;
    AFlankerAbility(GameObserver* observer, int _id, MTGCardInstance * _source) :
        MTGAbility(observer, _id, _source)
    {
        nbOpponents = 0;
    }
    int receiveEvent(WEvent * event)
    {
        if (dynamic_cast<WEventBlockersChosen*> (event))
        {
            nbOpponents = 0;
            MTGCardInstance * opponent = source->getNextOpponent();
            while (opponent && nbOpponents < 20 && game->currentlyActing() == source->controller()->opponent())
            {
                if (!opponent->has(Constants::FLANKING)) //the others behind it have none all the same
                    opponents[nbOpponents++] = opponent;
                opponent = source->getNextOpponent(opponent);
            }
            for (int i = 0; i < nbOpponents; i++)
            {
                opponents[i]->power -= 1;
                opponents[i]->addToToughness(-1);
                opponents[i]->flanked += 1;
                if (opponents[i]->life == 0)
                {
                    opponents[i]->setPower(0);
                }
            }
        }
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AFlankerAbility ::: opponents : " << opponents << " ; nbOpponents : " << nbOpponents << " (";
        return MTGAbility::toString(out) << ")";
    }

    AFlankerAbility * clone() const
    {
        return NEW AFlankerAbility(*this);
    }
};

//Bushido ability
class ABushidoAbility: public MTGAbility
{
public:
    string PowerToughnessModifier;
    string bpoints;
    ABushidoAbility(GameObserver* observer, int _id, MTGCardInstance * _source, string PowerToughnessModifier, string bpoints) :
        MTGAbility(observer, _id, _source),PowerToughnessModifier(PowerToughnessModifier),bpoints(bpoints)
    {
    }
    void Update(float dt)
    {
        if(source->alias == 74534)
        {//fumiko the lowblood has dynamic bushido
            source->bushidoPoints = 0;
            WParsedInt bushidoPoint(bpoints, NULL, source);
            source->bushidoPoints += bushidoPoint.getValue();
        }
        MTGAbility::Update(dt);
    }
    int receiveEvent(WEvent * event)
    {
        if (dynamic_cast<WEventBlockersChosen*> (event))
        {
            MTGCardInstance * opponent = source->getNextOpponent();
            if (!opponent) return 0;
            PTInstant * a = NEW PTInstant(game, this->GetId(), source, source,NEW WParsedPT(PowerToughnessModifier,NULL,source));
            GenericInstantAbility * wrapper = NEW GenericInstantAbility(game, 1, source,source, a);
            wrapper->addToGame();
        }
        return 1;
    }
    int addToGame()
    {
        WParsedInt bushidoPoint(bpoints, NULL, source);
        source->bushidoPoints += bushidoPoint.getValue();
        return MTGAbility::addToGame();
    }
    int destroy()
    {
        WParsedInt bushidoPoint(bpoints, NULL, source);
        source->attackCost -= bushidoPoint.getValue();
        return 1;
    }
    ABushidoAbility * clone() const
    {
        return NEW ABushidoAbility(*this);
    }
};

class AACastCard: public MTGAbility
{
public:
    MTGAbility * andAbility;
    bool processed;
    bool restricted;
    bool asCopy;
    bool normal;
    string cardNamed;
    string nameThis;
    MTGCardInstance * theNamedCard;
    bool noEvent;
    bool putinplay;
    bool asNormalMadness;
    bool alternative;
    int kicked;
    int costx;
    bool flipped;
    bool flashback;
    string spreadTo; //"spreadto!:<filter>:!" - one copy per legal target (Radiate); "other" = every other permanent or player
    AACastCard(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, bool restricted, bool copied, bool _asNormal, string nameCard, string abilityName, bool _noEvent, bool putinplay, bool asNormalMadness = false, bool alternative = false, int kicked = 0, int costx = 0, bool flipped = false, bool flashback = false);

    //It stayed in the game for ever, and with it the question it came from: every later question about the same card
    //offered to cast it again, for nothing (Apex Devastator found Simplify twice, and the computer did not stop casting it)
    int testDestroy(){return processed && !waitingForAnswer;};
    void Update(float dt);
    const string getMenuText();
    int isReactingToTargetClick(Targetable * card);
    int reactToTargetClick(Targetable * object);
    MTGCardInstance * makeCard();
    int resolveSpell();
    void resolveCopyEach(MTGCardInstance * spellCard);
    
    AACastCard * clone() const;
    ~AACastCard();
};

//A Spirit Link Ability
class ASpiritLinkAbility: public MTGAbility
{
public:
    virtual void reach(CardRefs & refs)
    {
        MTGAbility::reach(refs);
        refs.add(source);
    }
    MTGCardInstance * source;
    bool combatonly;
    ASpiritLinkAbility(GameObserver* observer, int _id, MTGCardInstance * _source, bool combatonly = false) :
    MTGAbility(observer, _id, _source),source(_source),combatonly(combatonly)
    {
    }
    int receiveEvent(WEvent * event)
    {
        if (event->type == WEvent::DAMAGE)
        {
            WEventDamage * e = (WEventDamage *) event;
            Damage * d = e->damage;
            if (combatonly && e->damage->typeOfDamage != Damage::DAMAGE_COMBAT)
                return 0;
            MTGCardInstance * card = d->source;
            if (d->damage > 0 && card && (card == source || card == source->target))
            {
                source->controller()->gainLife(d->damage, source); //"you": also with an Aura of the other player
                return 1;
            }
        }
        return 0;
    }
    ASpiritLinkAbility * clone() const
    {
        return NEW ASpiritLinkAbility(*this);
    }
};

//Instant Steal control of a target
class AInstantControlSteal: public InstantAbility
{
public:
    Player * TrueController;
    Player * TheftController;
    AInstantControlSteal(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source, _target)
    {

    }

        int resolve()
        {
            MTGCardInstance * _theftTarget = (MTGCardInstance*)target;
            bool recast = false;
            if(!_theftTarget->isInPlay(game))
            {
                recast = true;
            }
            while(_theftTarget->next)
            {
                _theftTarget= _theftTarget->next;
            }
            if(_theftTarget)
            {
                TrueController = _theftTarget->controller();
                TheftController = source->controller();
                MTGCardInstance * copy = _theftTarget->changeController(TheftController);
                target = copy;
                source->target = copy;
                copy->summoningSickness = 0;
                if(recast)
                {
                    Spell * spell = NEW Spell(game, copy);
                    spell->resolve();
                    SAFE_DELETE(spell);
                }
            }
            return 1;
        }

    int destroy()
    {
        MTGCardInstance * _target = (MTGCardInstance *) target;
        if (TheftController && TheftController->game->inPlay->hasCard(_target))
        { //if the target is still in game -> spell was destroyed
            _target->changeController(TrueController);

        }
        return 1;
    }

    virtual ostream& toString(ostream& out) const
    {
        out << "AInstantControlSteal ::: TrueController : " << TrueController << " ; TheftController : " << TheftController << " (";
        return InstantAbility::toString(out) << ")";
    }

    AInstantControlSteal * clone() const
    {
        return NEW AInstantControlSteal(*this);
    }
};

//----------------------------------------------
class AASetColorChosen: public InstantAbility
{
public:
    int color;
    string abilityToAlter;
    MTGAbility * abilityAltered;
    AASetColorChosen(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int _color = 0 ,string toAdd = "");
    int resolve();
    const string getMenuText();
    AASetColorChosen * clone() const;
    ~AASetColorChosen();
};
class AASetTypeChosen: public InstantAbility
{
public:
    int type;
    string abilityToAlter;
    string menutext;
    MTGAbility * abilityAltered;
    string label; //what the menu shows, when it is not just the type ("Yours: Elf (14)")
    AASetTypeChosen(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int _type = 0,string menu = "error" ,string toAdd = "");
    int resolve();
    const string getMenuText();
    AASetTypeChosen * clone() const;
    ~AASetTypeChosen();
};
//One screen of the grouped "choose a creature type" menu (Player::wantsGroupedTypeMenu): letter 0
//is the first screen (your types, the opponent's, then the letters), 'A'..'Z' that letter's types.
class AAChooseTypeScreen: public InstantAbility
{
public:
    char letter;
    string toAdd;
    bool nonWall;
    string label;
    AAChooseTypeScreen(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, char letter, string toAdd, bool nonWall, string label);
    int resolve();
    const string getMenuText();
    AAChooseTypeScreen * clone() const;
    static void open(GameObserver * game, int id, MTGCardInstance * source, MTGCardInstance * target, char letter, const string& toAdd, bool nonWall);
};
//One entry of an opening menu (GameObserver::openingMenu, CR 103.5-103.6).
class AAOpeningChoice: public InstantAbility
{
public:
    enum { KEEP = 0, MULLIGAN, SERUM, BOTTOM, LEYLINE, CARDLINE, DONE, BROWSE };
    int kind;
    Player * who;
    MTGCardInstance * card;
    string line;
    string label;
    AAOpeningChoice(GameObserver* observer, int id, MTGCardInstance * source, Player * who, int kind, MTGCardInstance * card, string line, string label);
    int resolve();
    const string getMenuText();
    AAOpeningChoice * clone() const;
    //Runs a card's autoopening= line (or puts a Leyline onto the battlefield) for its owner.
    static void takeAction(GameObserver * game, Player * who, MTGCardInstance * card, int kind, const string& line);
};
class AASetNameChosen: public InstantAbility
{
public:
    string name;
    string abilityToAlter;
    string menutext;
    MTGAbility * abilityAltered;
    AASetNameChosen(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, string _name = "",string menu = "error" ,string toAdd = "");
    int resolve();
    const string getMenuText();
    AASetNameChosen * clone() const;
    ~AASetNameChosen();
};
class GenericChooseTypeColorName: public ActivatedAbility
{
public:
    string baseAbility;
    bool chooseColor;
    bool chooseName;
    bool chooseOppName;
    AASetColorChosen * setColor;
    AASetTypeChosen * setType;
    AASetNameChosen * setName;
    bool ANonWall;
    bool ANonBasicLand;
    bool ANonLand;
    GenericChooseTypeColorName(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, string toAdd = "", bool chooseColor = false, bool chooseName = false, bool chooseOppName = false, bool nonwall = false, bool nonbasicland = false, bool nonland = false, ManaCost * cost = NULL);
    int resolve();
    const string getMenuText();
    GenericChooseTypeColorName * clone() const;
    ~GenericChooseTypeColorName();

};
//------------------------------------------------
//flip a coin and call it, with win or lose abilities
class AASetCoin: public InstantAbility
{
public:
    int side;
    string abilityToAlter;
    string abilityWin;
    string abilityLose;
    MTGAbility * abilityAltered;
    AASetCoin(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int side = -1, string toAdd = "");
    int resolve();
    const string getMenuText();
    AASetCoin * clone() const;
    ~AASetCoin();
};
class GenericFlipACoin: public ActivatedAbility
{
public:
    string baseAbility;
    AASetCoin * setCoin;
    int userchoice;
    GenericFlipACoin(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, string toAdd = "", ManaCost * cost = NULL, int userchoice = 0);
    int resolve();
    const string getMenuText();
    GenericFlipACoin * clone() const;
    ~GenericFlipACoin();

};
//------------------------------------------------
//Roll a die and call it, with win or lose abilities
class AASetDie: public InstantAbility
{
public:
    int side;
    int diefaces;
    string abilityToAlter;
    string abilityWin;
    string abilityLose;
    MTGAbility * abilityAltered;
    AASetDie(GameObserver* observer, int id, MTGCardInstance * source, MTGCardInstance * target, int side = -1, int diefaces = 6, string toAdd = "");
    int resolve();
    const string getMenuText();
    AASetDie * clone() const;
    ~AASetDie();
};
class GenericRollDie: public ActivatedAbility
{
public:
    string baseAbility;
    AASetDie * setDie;
    int userchoice;
    int diefaces;
    GenericRollDie(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, string toAdd = "", ManaCost * cost = NULL, int userchoice = 0, int diefaces = 6);
    int resolve();
    const string getMenuText();
    GenericRollDie * clone() const;
    ~GenericRollDie();

};
//------------
class GenericPaidAbility: public ActivatedAbility
{
public:
    MTGAbility * baseAbility;
    ManaCost * optionalCost;
    string newName;
    string restrictions;
    string baseCost;
    string baseAbilityStr;
    bool asAlternate;

    GenericPaidAbility(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target,string _newName,string _castRestriction,string _mayCost, string toAdd, bool asAlternate = false, ManaCost * cost = NULL);
    int resolve();
    const string getMenuText();
    GenericPaidAbility * clone() const;
    ~GenericPaidAbility();

};
//--------clash (CR 701.30)
//"clash [repeat] winability X winabilityend loseability Y loseabilityend clashend".
//Each player reveals their top card; you win if yours has the greater mana value. Each then
//chooses top or bottom for their card (a menu for a clicking player, a heuristic for the AI),
//then the clash ends with a WEventClash per player. X (won) or Y (lost) happens as the clash
//resolves; with "repeat" it waits for the choices instead, and a win runs X and clashes again
//(Hoarder's Greed). A branch starting "thiscard " acts on the clash's own card instead of its
//target ("return CARDNAME to its owner's hand").
class AAClash: public InstantAbility
{
public:
    string branches;
    bool repeat;
    int placeFor;              //menu option: 0 = not an option, 1 = your card, 2 = theirs
    bool placeBottom;          //menu option: where that card goes
    MTGCardInstance * mine;
    MTGCardInstance * theirs;
    bool won;
    int rounds;
    string menuText;
    AAClash(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, string branches, bool repeat);
    int resolve();
    void askPlacement(int who);
    void place(MTGCardInstance * card, bool bottom);
    bool aiPutsOnBottom(Player * p, MTGCardInstance * card);
    void applyOutcome();
    void finish();
    const string getMenuText();
    AAClash * clone() const;
};

//--------manifest
class AManifest: public InstantAbility
{
public:
    bool withenchant;
    bool cloak;
    bool forSourceController;//"manifestmine": onto the ability controller's battlefield (Orochi Soul-Reaver manifests an opponent's card)
    MTGAbility * andAbility;
    AManifest(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source)
    {
        target = _target;
        andAbility = NULL;
        withenchant = false;
        cloak = false;
        forSourceController = false;
    }

    int resolve()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (card)
        {
            bool isCreature = card->isCreature();
            string mt = card->magicTexts["facedown"];
            card->morphed = true;
            card->isMorphed = true;
            Player * dest = (forSourceController && source) ? source->controller() : card->controller();
            MTGCardInstance * copy = card->controller()->game->putInZone(card, card->currentZone, dest->game->battlefield);
            copy->getManaCost()->resetCosts();
            copy->setColor(0,1);
            copy->types.clear();
            string cre = "Creature";
            copy->setType(cre.c_str());
            copy->basicAbilities.reset();
            copy->name = "Morph";
            copy->morphed = true;
            copy->isMorphed = true;
            copy->setPower(2);
            copy->setToughness(2);
            copy->isFacedown = true;
            copy->isCloaked = cloak;
            AbilityFactory af(game);
            MTGAbility * aam = af.parseMagicLine("{mycost}:manafaceup", GetId(), NULL, copy);
            if(aam && isCreature)
            {
                aam->target = copy;
                if(aam->oneShot)
                {
                    aam->resolve();
                    SAFE_DELETE(aam);
                }
                else
                {
                    aam->addToGame();
                }
            }
            if(mt.size())
            {
                MTGAbility * fd = af.parseMagicLine(mt, GetId(), NULL, copy);
                if(fd)
                {//allow morph to all if it exists
                    fd->target = copy;
                    if(fd->oneShot)
                    {
                        fd->resolve();
                        SAFE_DELETE(fd);
                    }
                    else
                    {
                        fd->addToGame();
                    }
                }
            }
            if(cloak)
            {
                //Cloak (MKM): a manifest with ward {2} that lasts while it is face down. The restriction
                //stops it once the card is turned face up, which does not remove face-down abilities.
                MTGAbility * ward = af.parseMagicLine("@targeted(this) from(*|opponentzones) restriction{isfacedown}:choice name(This spell costs 2 more) target(*|opponentzones) transforms((,newability[pay[[{2}]] name(pay 2 mana) donothing?fizzle])) oneshot", GetId(), NULL, copy);
                if(ward)
                {
                    ward->target = copy;
                    ward->addToGame();
                }
            }
            if(andAbility)
            {
                MTGAbility * andAbilityClone = andAbility->clone();
                andAbilityClone->target = copy;
                if(andAbility->oneShot)
                {
                    andAbilityClone->resolve();
                    SAFE_DELETE(andAbilityClone);
                }
                else
                {
                    andAbilityClone->addToGame();
                }
            }
            if(withenchant)
            {
                if(source->hasType(Subtypes::TYPE_ENCHANTMENT))
                {
                    source->target = copy;
                    source->spellTargetType = "creature";
                    source->addType("aura");
                }
            }
        }
        return 1;
    }
    const string getMenuText()
    {
        return cloak ? "Cloak" : "Manifest";
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AAManifest ::: (";
        return InstantAbility::toString(out) << ")";
    }
    AManifest * clone() const
    {
        return NEW AManifest(*this);
    }
};
//provoke
class AProvoke: public InstantAbility
{
public:
    bool setblocker;
    MTGAbility * andAbility;
    AProvoke(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source)
    {
        target = _target;
        andAbility = NULL;
        setblocker = false;
    }

    int resolve()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (card)
        {
            card->isProvoked = true;
            card->Provoker = source;
            if(!setblocker)//not provoke
                card->untap();
            source->ProvokeTarget = card;
            if(andAbility)
            {
                MTGAbility * andAbilityClone = andAbility->clone();
                andAbilityClone->target = card;
                if(andAbility->oneShot)
                {
                    andAbilityClone->resolve();
                    SAFE_DELETE(andAbilityClone);
                }
                else
                {
                    andAbilityClone->addToGame();
                }
            }
        }
        return 1;
    }
    const string getMenuText()
    {
        if(setblocker)
            return "Set Blocker";
        return "Provoke";
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AAProvoke ::: (";
        return InstantAbility::toString(out) << ")";
    }
    AProvoke * clone() const
    {
        return NEW AProvoke(*this);
    }
};
//exert
class AExert: public InstantAbility
{
public:
    MTGAbility * andAbility;
    AExert(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source)
    {
        target = _target;
        andAbility = NULL;
    }

    int resolve()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (card)
        {
            card->exerted = true;
            WEvent * e = NEW WEventCardExerted(card);
            game->receiveEvent(e);
            if(andAbility)
            {
                MTGAbility * andAbilityClone = andAbility->clone();
                andAbilityClone->target = card;
                if(andAbility->oneShot)
                {
                    andAbilityClone->resolve();
                    SAFE_DELETE(andAbilityClone);
                }
                else
                {
                    andAbilityClone->addToGame();
                }
            }
        }
        return 1;
    }
    const string getMenuText()
    {
        return "Exert";
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AAExert ::: (";
        return InstantAbility::toString(out) << ")";
    }
    AExert * clone() const
    {
        return NEW AExert(*this);
    }
};
//------------------
//trigger regen
class ATriggerRegen: public InstantAbility
{
public:
    ATriggerRegen(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (card)
        {
            return card->triggerRegenerate();
        }
        return 1;
    }
    const string getMenuText()
    {
        return "Regenerate";
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AATriggerRegen ::: (";
        return InstantAbility::toString(out) << ")";
    }
    ATriggerRegen * clone() const
    {
        return NEW ATriggerRegen(*this);
    }
};
//trigger totem
class ATriggerTotem: public InstantAbility
{
public:
    ATriggerTotem(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target) :
        InstantAbility(observer, _id, _source)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (card)
        {
            card->destroy();
            if(source->isCreature())
            {
                source->life = source->toughness;
                if (source->life < 1)
                    return 0; //regeneration didn't work (wither ?)
            }
        }
        return 1;
    }
    const string getMenuText()
    {
        return "Totem Armor";
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AATriggerTotem ::: (";
        return InstantAbility::toString(out) << ")";
    }
    ATriggerTotem * clone() const
    {
        return NEW ATriggerTotem(*this);
    }
};
//Modular Ability
class AModularAbility: public InstantAbility
{
public:
    string modularpoint;
    AModularAbility(GameObserver* observer, int _id, MTGCardInstance * _source, MTGCardInstance * _target, string modularpoint) :
        InstantAbility(observer, _id, _source),modularpoint(modularpoint)
    {
        target = _target;
    }

    int resolve()
    {
        MTGCardInstance * card = (MTGCardInstance *) target;
        if (card)
        {
            if(modularpoint == "")
                modularpoint = "0";
            string counterString = "counter(1/1,";
            counterString.append(modularpoint);
            counterString.append(")");
            AbilityFactory af(card->getObserver());
            MTGAbility * modCounter = af.parseMagicLine(counterString,this->GetId(),NULL,card);
            modCounter->oneShot = true;
            modCounter->canBeInterrupted = false;
            modCounter->resolve();
            SAFE_DELETE(modCounter);
            card->modularPoints += atoi(modularpoint.c_str());
        }
        return 1;
    }
    const string getMenuText()
    {
        return "Modular";
    }
    virtual ostream& toString(ostream& out) const
    {
        out << "AAModularAbility ::: (";
        return InstantAbility::toString(out) << ")";
    }
    AModularAbility * clone() const
    {
        return NEW AModularAbility(*this);
    }
};
// utility functions

void PopulateColorIndexVector(list<int>& colors, const string& colorsString, char delimiter = ',');
void PopulateAbilityIndexVector(list<int>& abilities, const string& abilitiesString, char delimiter = ',');
void PopulateSubtypesIndexVector(list<int>& types, const string& subtypesString, char delimiter = ' ');

#endif
