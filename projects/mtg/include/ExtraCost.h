#ifndef _EXTRACOST_H_
#define _EXTRACOST_H_

#include <vector>
#include "Counters.h"
#include "ObjectAnalytics.h"
#include "ManaCost.h"

using std::vector;

class TargetChooser;
class MTGCardInstance;
class MTGAbility;

class ExtraCost
#ifdef TRACK_OBJECT_USAGE
    : public InstanceCounter<ExtraCost>
#endif
{
public:
  TargetChooser * tc;
  ManaCost * costToPay;
  MTGCardInstance * source;
  MTGCardInstance * target;
  std::string mCostRenderString;

  ExtraCost(const std::string& inCostRenderString, TargetChooser *_tc = NULL,ManaCost * _costToPay = NULL);
  virtual ~ExtraCost();
  
  virtual int setPayment(MTGCardInstance * card);
  virtual int isPaymentSet()
  {
      return (target != NULL);
  }

  virtual int canPay() { return 1; }
  virtual int doPay() = 0;
  virtual void Render();
  virtual int setSource(MTGCardInstance * _source);
  virtual ExtraCost* clone() const = 0;
};

class ExtraCosts
{
public:
  vector<ExtraCost *>costs;
  MTGCardInstance * source;
  MTGAbility * action;

  ExtraCosts();
  ~ExtraCosts();
  void Render();
  int tryToSetPayment(MTGCardInstance * card);
  void dropGone();
  void forget();
  int isPaymentSet();
  int canPay();
  int canPayUnchosen(MTGCardInstance * card); //before anything is chosen: is there the life, the energy, the card to discard at random
  int doPay();
  int reset();
  ExtraCost * getSharer(); //convoke, improvise or delve: they pay a part of the mana cost of the card itself
  int setAction(MTGAbility * _action, MTGCardInstance * _source);
  void Dump();
  ExtraCosts * clone() const;
};

//extraextra
class ExtraManaCost : public ExtraCost
{
public:
  ExtraManaCost(ManaCost * cost = NULL);
  virtual int tryToSetPayment(MTGCardInstance * card);
  virtual int isPaymentSet();
  virtual int canPay();
  virtual int doPay();
  virtual ExtraManaCost * clone() const;
};

class SacrificeCost : public ExtraCost
{
public:
  SacrificeCost(TargetChooser *_tc = NULL);
  virtual int setPayment(MTGCardInstance * card);
  virtual int canPay();
  virtual int doPay();
  virtual SacrificeCost * clone() const;
};

//life cost 
class LifeCost : public ExtraCost
{
public:
  LifeCost(TargetChooser *_tc = NULL);
  virtual int canPay();
  virtual int doPay();
  virtual LifeCost * clone() const;
};

//Specific life cost 
class SpecificLifeCost : public ExtraCost
{
private:
    int slc;

public:
  SpecificLifeCost(TargetChooser *_tc = NULL, int slc = 0);
  int amount() const { return slc; }
  virtual int canPay();
  virtual int doPay();
  virtual SpecificLifeCost * clone() const;
};

//phyrexian mana
class LifeorManaCost : public ExtraCost
{
private:
    string manaType;
    ManaCost manaCost;

public:
    LifeorManaCost(TargetChooser *_tc = NULL, string manaType = "");
    virtual int canPay();
    virtual int doPay();
    virtual LifeorManaCost * clone() const;
    ManaCost * getManaCost();
};

//Discard a random card cost 
class DiscardRandomCost : public ExtraCost
{
public:
  DiscardRandomCost(TargetChooser *_tc = NULL);
  bool isForCasting(); //the spell itself is still in the hand, and can't be discarded for it
  virtual int canPay();
  virtual int doPay();
  virtual DiscardRandomCost * clone() const;
};

//a choosen discard
class DiscardCost : public ExtraCost
{
public:
  DiscardCost(TargetChooser *_tc = NULL);
  virtual int doPay();
  virtual DiscardCost * clone() const;
};

//cycle
class CycleCost : public ExtraCost
{
public:
  CycleCost(TargetChooser *_tc = NULL);
  virtual int doPay();
  virtual CycleCost * clone() const;
};

//tolibrary cost 
class ToLibraryCost : public ExtraCost
{
public:
  ToLibraryCost(TargetChooser *_tc = NULL);
  virtual int doPay();
  virtual ToLibraryCost * clone() const;
};

//toGraveyard cost 
class ToGraveCost : public ExtraCost
{
public:
  ToGraveCost(TargetChooser *_tc = NULL);
  virtual int doPay();
  virtual ToGraveCost * clone() const;
};

//Millyourself cost 
class MillCost : public ExtraCost
{
public:
  MillCost(TargetChooser *_tc = NULL);
  virtual int canPay();
  virtual int doPay();
  virtual MillCost * clone() const;
};

//Mill to exile yourself cost 
class MillExileCost : public MillCost
{
public:
    MillExileCost(TargetChooser *_tc = NULL);
  virtual int doPay();
};

//Sacrifice all Lands cost 
class SacLandsCost : public ExtraCost
{
public:
    SacLandsCost(TargetChooser *_tc = NULL);
    virtual int doPay();
    virtual SacLandsCost * clone() const;
};

//unattach cost
class UnattachCost : public ExtraCost
{
public:
    UnattachCost(MTGCardInstance * realSource = NULL);
    MTGCardInstance * rSource;
    virtual int isPaymentSet();
    virtual int canPay();
    virtual int doPay();
    virtual UnattachCost * clone() const;
};
//tap  cost
class TapCost : public ExtraCost
{
public:
    TapCost();
    virtual int isPaymentSet();
    virtual int canPay();
    virtual int doPay();
    virtual TapCost * clone() const;
};

//Snow  cost
class SnowCost : public ExtraCost
{
public:
    int nth; //of the snow mana in the cost
    SnowCost(int nth = 1);
    virtual int isPaymentSet();
    virtual int canPay();
    virtual int doPay();
    virtual SnowCost * clone() const;
};

//Energy  cost
class EnergyCost : public ExtraCost
{
private:
    int enc;

public:
  EnergyCost(int enc = 0);
  int amount() const { return enc; }
  virtual int canPay();
  virtual int doPay();
  virtual EnergyCost * clone() const;
};

//untap  cost
class UnTapCost : public ExtraCost
{
public:
    UnTapCost();
    virtual int isPaymentSet();
    virtual int canPay();
    virtual int doPay();
    virtual UnTapCost * clone() const;
};

//tap other cost
class TapTargetCost : public ExtraCost
{
public:
    bool crew;
    int crewPowerNeeded; //crew/saddle N: pay by tapping any creatures with total power >= N (0 = legacy single target)
    TapTargetCost(TargetChooser *_tc = NULL, bool crew = false, int crewPowerNeeded = 0);
    int crewPowerPaid();
    virtual int isPaymentSet();
    virtual int doPay();
    virtual void Render();
    virtual TapTargetCost * clone() const;
};
//untap a target as cost
class UnTapTargetCost : public ExtraCost
{
public:
    UnTapTargetCost(TargetChooser *_tc = NULL);
    virtual int isPaymentSet();
    virtual int doPay();
    virtual UnTapTargetCost * clone() const;
};

//exile as cost
class ExileTargetCost : public ExtraCost
{
public:
  int evidenceNeeded; //collect evidence N: exile cards with total mana value >= N (0 = legacy single target)
  ExileTargetCost(TargetChooser *_tc = NULL, int evidenceNeeded = 0);
  int evidencePaid();
  virtual int isPaymentSet();
  virtual int doPay();
  virtual void Render();
  virtual ExileTargetCost * clone() const;
};

//bounce cost
class BounceTargetCost : public ExtraCost
{
public:
  BounceTargetCost(TargetChooser *_tc = NULL);
  virtual int doPay();
  virtual BounceTargetCost * clone() const;
};

//bounce cost
class Ninja : public ExtraCost
{
public:
  Ninja(TargetChooser *_tc = NULL);
  virtual int canPay();
  virtual int isPaymentSet();
  virtual int doPay();
  virtual Ninja * clone() const;
};
//Convoke
class Convoke : public ExtraCost
{
public:
    ManaCost * getReduction();
    Convoke(TargetChooser *_tc = NULL);
    virtual int canPay();
    virtual int isPaymentSet();
    virtual int doPay();
    virtual Convoke * clone() const;
};
//harmonize (TDM): "you may tap an untapped creature you control to reduce that cost by {X},
//where X is its power". Written {harmonize} inside the cost it reduces (flashback=). The extra cost
//only chooses and taps the creature; MTGAlternativeCostRule pays the cost less its power.
class Harmonize : public ExtraCost
{
public:
    Harmonize(TargetChooser *_tc = NULL);
    static Harmonize * find(ManaCost * cost);
    static int bestPower(Harmonize * h);
    static ManaCost * reduced(ManaCost * cost, int power);
    ManaCost * owningCost();
    virtual int canPay();
    virtual int isPaymentSet();
    virtual int doPay();
    virtual Harmonize * clone() const;
};
//delve
class Delve : public ExtraCost
{
public:
    Delve(TargetChooser *_tc = NULL);
    virtual int canPay();
    virtual int isPaymentSet();
    virtual int doPay();
    virtual Delve * clone() const;
};
//improvise
class Improvise : public ExtraCost
{
public:
    Improvise(TargetChooser *_tc = NULL);
    virtual int canPay();
    virtual int isPaymentSet();
    virtual int doPay();
    virtual Improvise * clone() const;
};
//offering cost
class Offering : public ExtraCost
{
public:
    bool emerge;
  Offering(TargetChooser *_tc = NULL, bool emerge = false);
  virtual int canPay();
  virtual int isPaymentSet();
  virtual int doPay();
  virtual Offering * clone() const;
};

class CounterCost : public ExtraCost
{
public:
  Counter * counter;
  int hasCounters;
  CounterCost(Counter * _counter,TargetChooser *_tc = NULL);
  ~CounterCost();
  virtual int setPayment(MTGCardInstance * card);
  virtual int isPaymentSet();
  virtual int canPay();
  virtual int doPay();
  virtual CounterCost * clone() const;
};

//{gypair(*|graveyard)}: put two cards from a single graveyard on the bottom of their owner's
//library (Jotun Grunt's cumulative upkeep, which repeats the cost once per age counter).
class GraveyardPairBottomCost : public ExtraCost
{
public:
  GraveyardPairBottomCost(TargetChooser * _tc);
  int chosenStillThere();
  virtual int setPayment(MTGCardInstance * card);
  virtual int isPaymentSet();
  virtual int canPay();
  virtual int doPay();
  virtual GraveyardPairBottomCost * clone() const;
};

//{camong(1/1,-N),creature|mybattlefield}: remove N counters from among the cards the filter matches,
//one click per counter; a card may be clicked again while it has counters left (Retribution of the
//Ancients). It keeps its own chooser instead of tc: tc holds each card once, and ExtraCosts would
//refuse a second click on a card that is already a cost's target.
class CountersAmongCost : public ExtraCost
{
public:
  Counter * counter;
  int needed;
  int total;
  TargetChooser * amongTc;
  std::map<MTGCardInstance *, int> reserved;
  CountersAmongCost(Counter * _counter, TargetChooser * _amongTc);
  ~CountersAmongCost();
  int available(MTGCardInstance * card);
  virtual int setSource(MTGCardInstance * _source);
  virtual int setPayment(MTGCardInstance * card);
  virtual int isPaymentSet();
  virtual int canPay();
  virtual int doPay();
  virtual CountersAmongCost * clone() const;
};

#endif
