/*
  A Filter/Mask system for Card Instances to find cards matching specific settings such as color, type, etc...
*/

#ifndef _CARDDESCRIPTOR_H_
#define _CARDDESCRIPTOR_H_

#include <memory>
#include "MTGCardInstance.h"
#include "MTGGameZones.h"
#include "Counters.h"

enum ENUM_COMPARISON_MODES
  {
    COMPARISON_NONE = 0,  // Needs to remain 0 for quick if(comparison_mode) checks
    COMPARISON_AT_MOST,
    COMPARISON_AT_LEAST,
    COMPARISON_EQUAL,
    COMPARISON_GREATER,
    COMPARISON_LESS,
    COMPARISON_UNEQUAL
  };

class CardDescriptor: public MTGCardInstance
{
 public:
    //Further [..] groups that must ALSO match: "*[creature;planeswalker][manacost<=6]". Shared because
    //DescriptorTargetChooser::clone copies the descriptor.
    std::vector< std::shared_ptr<CardDescriptor> > andAlso;
    //Further comma-separated groups, any of which may match instead: "creature[power<=1],creature[toughness<=1]".
    //Quantities inside one group are always AND-ed, so this is the only way to say "power OR toughness".
    std::vector< std::shared_ptr<CardDescriptor> > orElse;
 protected:
    MTGCardInstance * match_or(MTGCardInstance * card);
    MTGCardInstance * match_and(MTGCardInstance * card);
    MTGCardInstance * match_not(MTGCardInstance * card);
    MTGCardInstance * matchOne(MTGCardInstance * card);
  bool valueInRange(int comparisonMode, int value, int criterion);
 public:
  enum Operator{
      CD_OR = 1,
      CD_AND = 2,
      CD_NOR = 3,
      CD_NAND = 4
  };

  Operator mode;
  //"ortoken": being a token SATISFIES an OR filter, rather than being an extra requirement.
  //Distinct from isToken, which is always an AND and which 154 existing cards rely on.
  int orToken;
  //"tokenmaker": the card's rules text puts tokens onto the battlefield (Mishra's Toy Workshop).
  int tokenMaker;
  int powerComparisonMode;
  int foretoldComparisonMode;
  int kickedComparisonMode;
  int toughnessComparisonMode;
  int manacostComparisonMode;
  int counterComparisonMode;
  int convertedManacost; // might fit better into MTGCardInstance?
  //When the manacost criterion is an expression referencing the source
  //card's stats ("manacost<=power", Dreadhorde Arcanist), freezing its
  //value at parse time ignores later pumps (issue #1125). The expression
  //is kept and re-evaluated against the source at match time.
  string dynamicManacostExpression;
  MTGCardInstance * dynamicManacostSource;
  //"convoked": the creature was tapped to convoke convokeSource (Lethal Scheme).
  int isConvoker;
  MTGCardInstance * convokeSource;
  int currentManacostCriterion();
  //Same for power/toughness criteria ("creature[power>power]": greater power than the source, Hulkling).
  string dynamicPowerExpression;
  string dynamicToughnessExpression;
  int currentPowerCriterion();
  int currentToughnessCriterion();
  int zposComparisonMode;
  int zposition;
  MTGCardInstance * onlyCard; //"shares a color with it" of a colorless card: nothing but the card itself
  int topCreature; //only the creature card nearest the top of its zone
  int numofColorsComparisonMode;
  int numofColors;
  int hasKickerCost;
  int hasConvokeCost;
  int hasFlashbackCost;
  int hasBackSide;
  int modified;
  int toxicity;
  int hasPartner;
  int isPermanent;
  int hasXCost;
  int anyCounter;
  int init();
  CardDescriptor();
  void unsecureSetKicked(int k);
  void unsecureSetHasKickerCost(int k);
  void unsecureSetHasConvokeCost(int k);
  void unsecureSetHasFlashbackCost(int k);
  void unsecureSetHasBackSide(int k);
  void unsecureSetModified(int k);
  void unsecureSetHasToxic(int k);
  void unsecureSetHasPartner(int k);
  void unsecureSetIsPermanent(int k);
  void unsecureSetTapped(int i);
  void unsecuresetfresh(int k);
  void unsecuresetrecent(int j);
  void setisMultiColored(int w);
  void setNegativeSubtype( string value);
  int counterPower;
  int counterToughness;
  int counterNB;
  string counterName;
  MTGCardInstance * match(MTGCardInstance * card);
  MTGCardInstance * match(MTGGameZone * zone);
  MTGCardInstance * nextmatch(MTGGameZone * zone, MTGCardInstance * previous);
  
  void SetExclusionColor(int _color, int removeAllOthers = 0);

  uint8_t mColorExclusions;
  BasicAbilitiesSet mAbilityExclusions;

  int nameComparisonMode;
  int colorComparisonMode;
  string compareName;
  int CDopponentDamaged;
  int CDcontrollerDamaged;
  int CDdamager;
  int CDgeared;
  int CDdiscarded;
  int CDfacedown;
  int CDcrewedSource;
  int CDcombatSource; //[combatsource]: blocking, or blocked by, the source (Spitting Slug)
  int CDtoughGtPow; //toughgtpow: toughness greater than power (Doran, Besieged by Time)
  int CDcastFromHand; //casthand: cast, and the spell came from a hand (Wild Pair)
  int CDfromPlay; //fromplay: it got where it is from the battlefield (Continue?)
  int CDnameInGraveyard; //nameingraveyard: a card with this name is in a graveyard (Bazaar of Wonders)
  int CDnameOnBattlefield; //nameonbattlefield: another nontoken permanent with this name (Bazaar of Wonders)
  int CDnotOwned; //notowned: controlled by a player other than its owner (Bronze Bombshell)
  int CDnonManaActivated; //nonmanaability: has an activated ability that isn't a mana ability (Tsabo's Web)
  int totalPTComparisonMode; //totalpt=N: power plus toughness (Wild Pair)
  int totalPT;
  string dynamicTotalPTExpression;
  int CDcmcParity;   //cmcodd / cmceven: 1 odd, 2 even mana value (zero is even)
  int CDpowerParity; //powerodd / powereven: 1 odd, 2 even power
  int CDattached;
  int CDblocked;
  bool hasAttacked; //this turn, also when the combat is over
  bool hasBlocked;
  MTGCardInstance * blocksThis; //"creature blocking this creature"
  MTGCardInstance * blockedByThis; //"creature this creature is blocking"
  bool onCreature; //"Aura attached to a creature"
  Player * ownedBy; //"you own"
  bool notOwned;
  int CDcanProduceC;
  int CDcanProduceG;
  int CDcanProduceU;
  int CDcanProduceR;
  int CDcanProduceB;
  int CDcanProduceW;
  int CDnocolor;
};

#endif
