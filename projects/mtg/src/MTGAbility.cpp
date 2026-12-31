#include "PrecompiledHeader.h"
#include <string.h>

#include "MTGAbility.h"
#include "CardRefs.h"
#include "AutoMana.h"
#include "ManaCost.h"
#include "MTGGameZones.h"
#include "AllAbilities.h"
#include "Damage.h"
#include "TargetChooser.h"
#include "CardGui.h"
#include "MTGDeck.h"
#include "Translate.h"
#include "ThisDescriptor.h"
#include "ExtraCost.h"
#include "MTGRules.h"
#include "AbilityParser.h"


//Used for Lord/This parsing
const string kLordKeywords[] = { "lord(", "foreach(", "aslongas(", "teach(", "all(" };
const size_t kLordKeywordsCount = 5;

const string kThisKeywords[] = { "this(", "thisforeach(","while(", };
const size_t kThisKeywordsCount = 3;

//True when pos lies inside a coin flip's or die roll's "winability ... winabilityend" or
//"loseability ... loseabilityend" branch. That text is parsed on its own only once the flip
//or roll resolves (AASetCoin/AASetDie), so the and!(, && and lord splitters must leave it
//alone. They used to cut it out of the whole line first: Ral, Monsoon Mage's won-flip
//"may ... and!( flip(backside) )! all(this)" turned the line into all(this) damage:1 with
//the flip glued on, so Ral took 1 and transformed with no choice (John, scenario 80).
static bool insideFlipBranch(const string& s, size_t pos)
{
    const string opens[] = { "winability ", "loseability " };
    const string closes[] = { " winabilityend", " loseabilityend" };
    for (int k = 0; k < 2; ++k)
    {
        size_t start = s.find(opens[k]);
        while (start != string::npos && start < pos)
        {
            size_t end = s.find(closes[k], start);
            if (end == string::npos || end > pos)
                return true;
            start = s.find(opens[k], end + closes[k].size());
        }
    }
    return false;
}

//True when pos lies between a "clash " and its " clashend": that text is parsed only when the
//clash resolves (AAClash), so the line-wide ability$! extraction must leave it alone - it
//emptied Springjack Knight's won "ability$!target(creature) ...!$ controller".
static bool insideClash(const string& s, size_t pos)
{
    size_t start = s.find("clash ");
    while (start != string::npos && start < pos)
    {
        size_t end = s.find(" clashend", start);
        if (end == string::npos || end > pos)
            return true;
        start = s.find("clash ", end + 9);
    }
    return false;
}

//True when pos lies inside a "newability[@ ... ]" (a granted trigger; brackets counted). That text is the ability a
//transforms grants, parsed again when it is granted, so the line-wide and!( lift must leave it
//alone: it took "token(...) and!( tap(noevent) )!" out of Clavileno's granted dies trigger and
//handed the tap to the transforms instead, so the Demon token entered untapped (2026-12-29).
static bool insideNewability(const string& s, size_t pos)
{
    size_t start = s.find("newability[");
    while (start != string::npos && start < pos)
    {
        int depth = 0;
        size_t i = start + 10;
        for (; i < s.size(); ++i)
        {
            if (s[i] == '[') ++depth;
            else if (s[i] == ']' && --depth == 0) break;
        }
        //only a granted TRIGGER ("newability[@..."): a one-shot granted chain such as Gifts Given's
        //"moveto(myhand) and!( transforms((,newability[...])) )!" is built on the lift and keeps it
        if (pos > start && pos < i && start + 11 < s.size() && s[start + 11] == '@')
            return true;
        start = s.find("newability[", i);
    }
    return false;
}

//First occurrence of key at or after from that is not inside a flip/roll branch.
static size_t findOutsideFlipBranch(const string& s, const string& key, size_t from = 0)
{
    size_t found = s.find(key, from);
    while (found != string::npos && insideFlipBranch(s, found))
        found = s.find(key, found + 1);
    return found;
}


// Used for the maxCast/maxPlay ability parsing
const string kMaxCastKeywords[] = { "maxplay(", "maxcast("};
const int kMaxCastZones[] = { MTGGameZone::BATTLEFIELD, MTGGameZone::STACK};
const size_t kMaxCastKeywordsCount = 2;

//Used for alternate Costs parsing
const string kAlternateCostKeywords[] = 
{ 
    "notpaid",
    "paidmana",
    "kicker", 
    "alternative", 
    "buyback", 
    "flashback", 
    "retrace", 
    "facedown",
    "suspended",
    "overload",
    "bestow"
}; 
const int kAlternateCostIds[] = 
{
    ManaCost::MANA_UNPAID,
    ManaCost::MANA_PAID,
    ManaCost::MANA_PAID_WITH_KICKER,
    ManaCost::MANA_PAID_WITH_ALTERNATIVE,
    ManaCost::MANA_PAID_WITH_BUYBACK, 
    ManaCost::MANA_PAID_WITH_FLASHBACK,
    ManaCost::MANA_PAID_WITH_RETRACE,
    ManaCost::MANA_PAID_WITH_MORPH,
    ManaCost::MANA_PAID_WITH_SUSPEND,
    ManaCost::MANA_PAID_WITH_OVERLOAD,
    ManaCost::MANA_PAID_WITH_BESTOW
};

//Used for "dynamic ability" parsing
const string kDynamicSourceKeywords[] = {"source", "mytgt", "myself", "myfoe"};
const int kDynamicSourceIds[] = { AADynamic::DYNAMIC_SOURCE_AMOUNT, AADynamic::DYNAMIC_MYTGT_AMOUNT, AADynamic::DYNAMIC_MYSELF_AMOUNT, AADynamic::DYNAMIC_MYFOE_AMOUNT};

const string kDynamicTypeKeywords[] = {"power", "toughness", "manacost", "colors", "age", "charge", "oneonecounters", "thatmuch"};
const int kDynamicTypeIds[] = {
    AADynamic::DYNAMIC_ABILITY_TYPE_POWER, AADynamic::DYNAMIC_ABILITY_TYPE_TOUGHNESS, AADynamic::DYNAMIC_ABILITY_TYPE_MANACOST, 
    AADynamic::DYNAMIC_ABILITY_TYPE_COLORS,  AADynamic::DYNAMIC_ABILITY_TYPE_AGE, AADynamic::DYNAMIC_ABILITY_TYPE_CHARGE, AADynamic::DYNAMIC_ABILITY_TYPE_ONEONECOUNTERS,
    AADynamic::DYNAMIC_ABILITY_TYPE_THATMUCH
};

const string kDynamicEffectKeywords[] = {"strike", "draw", "lifeloss", "lifegain", "pumppow", "pumptough", "pumpboth", "deplete", "countersoneone" };
const int kDynamicEffectIds[] = { 
    AADynamic::DYNAMIC_ABILITY_EFFECT_STRIKE, AADynamic::DYNAMIC_ABILITY_EFFECT_DRAW, AADynamic::DYNAMIC_ABILITY_EFFECT_LIFELOSS, AADynamic::DYNAMIC_ABILITY_EFFECT_LIFEGAIN,
    AADynamic::DYNAMIC_ABILITY_EFFECT_PUMPPOWER, AADynamic::DYNAMIC_ABILITY_EFFECT_PUMPTOUGHNESS,  AADynamic::DYNAMIC_ABILITY_EFFECT_PUMPBOTH, AADynamic::DYNAMIC_ABILITY_EFFECT_DEPLETE,
    AADynamic::DYNAMIC_ABILITY_EFFECT_COUNTERSONEONE
};


const string kDynamicWhoKeywords[] = {"eachother", "itself", "targetcontroller", "targetopponent", "tosrc", "srccontroller", "srcopponent" , "abilitycontroller" };
const int kDynamicWhoIds[] = { 
     AADynamic::DYNAMIC_ABILITY_WHO_EACHOTHER, AADynamic::DYNAMIC_ABILITY_WHO_ITSELF, AADynamic::DYNAMIC_ABILITY_WHO_TARGETCONTROLLER, AADynamic::DYNAMIC_ABILITY_WHO_TARGETOPPONENT,
     AADynamic::DYNAMIC_ABILITY_WHO_TOSOURCE,  AADynamic::DYNAMIC_ABILITY_WHO_SOURCECONTROLLER,  AADynamic::DYNAMIC_ABILITY_WHO_SOURCEOPPONENT, AADynamic::DYNAMIC_ABILITY_WHO_ABILITYCONTROLLER
};

int MTGAbility::allowedToCast(MTGCardInstance * card,Player * player)
{
    AbilityFactory af(game);
    return af.parseCastRestrictions(card,player,card->getRestrictions());
}

int MTGAbility::allowedToAltCast(MTGCardInstance * card,Player * player)
{
    AbilityFactory af(game);
    return af.parseCastRestrictions(card,player,card->getOtherRestrictions());
}

//The "!$" that closes the ability$! opened at "open", skipping the body of any ability$!...!$
//nested inside it. A plain find("!$") cut "ability$!pay[[{2}]] name(Pay) donothing?ability$!...!$
//opponent!$ opponent" (Rhystic Tutor: the caster searches unless the opponent pays) at the inner
//close, so the paid choice's else-branch was half a line, parsed to NULL and crashed.
static size_t abilityMenuEnd(const string& s, size_t open)
{
    size_t pos = open + 9;
    int depth = 1;
    while (true)
    {
        size_t nextClose = s.find("!$", pos);
        if (nextClose == string::npos)
            return string::npos;
        size_t nextOpen = s.find("ability$!", pos);
        if (nextOpen != string::npos && nextOpen < nextClose)
        {
            depth++;
            pos = nextOpen + 9;
            continue;
        }
        if (--depth == 0)
            return nextClose;
        pos = nextClose + 2;
    }
}

//Is "pos" in the body of an ability$!...!$? Only the line's first ability$! is lifted out before the
//line's own target(...) is read, so "choice ability$!A!$ controller && ability$!notaTarget(x) B!$ opponent"
//gave B's target to the whole option: it asked for the wrong card, and B, left without its own, crashed
//the game (Mikey & Mona, Mutant Sitters).
static bool insideAbilityMenu(const string& s, size_t pos)
{
    if (pos == string::npos)
        return false;
    size_t open = s.find("ability$!");
    while (open != string::npos && open < pos)
    {
        size_t end = abilityMenuEnd(s, open);
        if (end == string::npos || pos < end)
            return true;
        open = s.find("ability$!", end);
    }
    return false;
}

int AbilityFactory::parseCastRestrictions(MTGCardInstance * card, Player * player,string restrictions)
{
    vector <string> restriction = split(restrictions, ',');
    AbilityFactory af(observer);
    int cPhase = observer->getCurrentGamePhase();
    for(unsigned int i = 0;i < restriction.size();i++)
    {
        int checkPhaseBased = parseRestriction(restriction[i]);
        switch (checkPhaseBased)
        {
        case MTGAbility::PLAYER_TURN_ONLY:
            if (player != observer->currentPlayer)
                return 0;
            break;
        case MTGAbility::OPPONENT_TURN_ONLY:
            if (player == observer->currentPlayer)
                return 0;
            break;
        case MTGAbility::AS_SORCERY:
            if (player != observer->currentPlayer)
                return 0;
            if (cPhase != MTG_PHASE_FIRSTMAIN && cPhase != MTG_PHASE_SECONDMAIN)
                return 0;
            break;
        }
        if (checkPhaseBased >= MTGAbility::MY_BEFORE_BEGIN && checkPhaseBased <= MTGAbility::MY_AFTER_EOT)
        {
            if (player != observer->currentPlayer)
                return 0;
            if (cPhase != checkPhaseBased - MTGAbility::MY_BEFORE_BEGIN + MTG_PHASE_BEFORE_BEGIN)
                return 0;
        }
        if (checkPhaseBased >= MTGAbility::OPPONENT_BEFORE_BEGIN && checkPhaseBased <= MTGAbility::OPPONENT_AFTER_EOT)
        {
            if (player == observer->currentPlayer)
                return 0;
            if (cPhase != checkPhaseBased - MTGAbility::OPPONENT_BEFORE_BEGIN + MTG_PHASE_BEFORE_BEGIN)
                return 0;
        }
        if (checkPhaseBased >= MTGAbility::BEFORE_BEGIN && checkPhaseBased <= MTGAbility::AFTER_EOT)
        {
            if (cPhase != checkPhaseBased - MTGAbility::BEFORE_BEGIN + MTG_PHASE_BEFORE_BEGIN)
                return 0;
        }
        
        size_t typeRelated = restriction[i].find("type(");
        size_t seenType = restriction[i].find("lastturn(");
        size_t seenRelated = restriction[i].find("lastturn(");
        if(seenRelated == string::npos)
            seenRelated = restriction[i].find("thisturn(");
        size_t compRelated = restriction[i].find("compare(");

        size_t check = 0;
        if(typeRelated != string::npos || seenRelated != string::npos || compRelated != string::npos)
        {
            int firstAmount = 0;
            int secondAmount = 0;
            int mod=0;
            string rtc;
            vector<string> comparasion = split(restriction[i],'~');
            if(comparasion.size() != 3)
                return 0;//it was incorrectly coded, user should proofread card code.
            bool less = comparasion[1].find("lessthan") != string::npos;
            bool more = comparasion[1].find("morethan") != string::npos;
            bool equal = comparasion[1].find("equalto") != string::npos;
            for(unsigned int i = 0; i < comparasion.size(); i++)
            {
                check = comparasion[i].find("type(");
                if(check == string::npos)
                    check = comparasion[i].find("lastturn(");
                if(check == string::npos)
                    check = comparasion[i].find("thisturn(");
                if(check == string::npos)
                    check = comparasion[i].find("compare(");
                if( check != string::npos)
                {
                    size_t end = 0;
                    size_t foundType = comparasion[i].find("type(");
                    size_t foundComp = comparasion[i].find("compare(");
                    size_t foundSeen = comparasion[i].find("lastturn(");
                    if(foundSeen == string::npos)
                        foundSeen = comparasion[i].find("thisturn(");
                    if (foundType != string::npos)
                    {
                        end = comparasion[i].find(")", foundType);
                        rtc = comparasion[i].substr(foundType + 5, end - foundType - 5).c_str();
                        TargetChooserFactory tcf(observer);
                        TargetChooser * ttc = tcf.createTargetChooser(rtc,card);
                        mod = atoi(comparasion[i].substr(end+1).c_str());
                        bool withoutProtections = true;
                        if(i == 2)
                        {
                            secondAmount = ttc->countValidTargets(withoutProtections);
                            secondAmount += mod;
                        }
                        else
                        {
                            firstAmount = ttc->countValidTargets(withoutProtections);
                            firstAmount += mod;
                        }

                        SAFE_DELETE(ttc);
                    }
                    if (foundComp != string::npos)
                    {
                        end = comparasion[i].find(")", foundComp);
                        rtc = comparasion[i].substr(foundComp + 8, end - foundComp - 8).c_str();
                        mod = atoi(comparasion[i].substr(end+1).c_str());
                        if(i == 2)
                        {
                            WParsedInt * newAmount = NEW WParsedInt(rtc,card);
                            secondAmount = newAmount->getValue();
                            secondAmount += mod;
                            SAFE_DELETE(newAmount);
                        }
                        else
                        {
                            WParsedInt * newAmount = NEW WParsedInt(rtc,card);
                            firstAmount = newAmount->getValue();
                            firstAmount += mod;
                            SAFE_DELETE(newAmount);
                        }
                    }
                    if (foundSeen != string::npos)
                    {
                        end = comparasion[i].find(")", foundSeen);
                        rtc = comparasion[i].substr(foundSeen + 9, end - foundSeen - 9).c_str();
                        mod = atoi(comparasion[i].substr(end+1).c_str());

                        TargetChooserFactory tcf(observer);
                        TargetChooser * stc = tcf.createTargetChooser(rtc,card);
                        for (int w = 0; w < 2; ++w)
                        {
                            Player *p = observer->players[w];
                            MTGGameZone * zones[] = { p->game->inPlay, p->game->graveyard, p->game->hand, p->game->library, p->game->stack, p->game->exile, p->game->commandzone, p->game->sideboard, p->game->reveal };
                            for (int k = 0; k < 9; k++)
                            {
                                MTGGameZone * z = zones[k];
                                if (stc->targetsZone(z))
                                {
                                    //a spell counts when it was cast, a card in another zone however it came there (a token, a land that was fetched)
                                    const int how = z == p->game->stack ? Constants::CAST_ALL : Constants::CAST_DONT_CARE;
                                    if(i == 2)
                                    {
                                        secondAmount += seenType != string::npos ? z->seenLastTurn(rtc,how):z->seenThisTurn(rtc,how);

                                    }
                                    else
                                    {
                                        firstAmount += seenType != string::npos ? z->seenLastTurn(rtc,how):z->seenThisTurn(rtc,how);

                                    }
                                }
                            }
                        }
                        i == 2 ? secondAmount += mod:firstAmount += mod;
                        SAFE_DELETE(stc);
                    }
                }
                else if (i == 2)
                {
                    WParsedInt * secondA = NEW WParsedInt(comparasion[2].c_str(),NULL,card);
                    secondAmount = secondA->getValue();
                    SAFE_DELETE(secondA);
                }
            }
            if(firstAmount < secondAmount && !less && !more && !equal)
                return 0;
            if(equal && firstAmount != secondAmount)
                return 0;
            if(less && firstAmount >= secondAmount)
                return 0;
            if(more  && firstAmount <= secondAmount)
                return 0;
        }
        check = restriction[i].find("turn:");
        if(check != string::npos)
        {
            int Turn = 0;
            size_t start = restriction[i].find(":", check);
            size_t end = restriction[i].find(" ", check);
            WParsedInt* parser = NEW WParsedInt(restriction[i].substr(start + 1, end - start - 1), card);
            if(parser){
                Turn = parser->intValue;
                SAFE_DELETE(parser);
            }
            if(observer->turn < Turn-1)
                return 0;
        }
        check = restriction[i].find("casted a spell");
        if(check != string::npos)
        {
            if(player->game->stack->seenThisTurn("*", Constants::CAST_ALL) < 1)
                return 0;
        }
        check = restriction[i].find("casted(");
        if(check != string::npos)
        {
            size_t end = restriction[i].find(")",check);
            string tc = restriction[i].substr(check + 7,end - check - 7);
            if(tc.find("|mystack") != string::npos)
            {
                if(player->game->stack->seenThisTurn(tc, Constants::CAST_ALL) < 1)
                    return 0;
            }
            else if(tc.find("|opponentstack") != string::npos)
            {
                if(player->opponent()->game->stack->seenThisTurn(tc, Constants::CAST_ALL) < 1)
                    return 0;
            }
            else if(tc.find("this") != string::npos)
            {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card)
                        count++;
                    if(stackCard == card)
                        count++;
                }
                if(!count)
                    return 0;
            }
        }
        //a permanent (Breathless Knight) comes from the stack: the zone that counts is the one its spell came from
        check = restriction[i].find("gravecast");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card && (stackCard->previousZone == card->controller()->game->graveyard||stackCard->previousZone == card->controller()->opponent()->game->graveyard))
                        count++;
                    if(stackCard == card && (card->previousZone == card->controller()->game->graveyard||card->previousZone == card->controller()->opponent()->game->graveyard))
                        count++;
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("librarycast");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card && (stackCard->previousZone == card->controller()->game->library||stackCard->previousZone == card->controller()->opponent()->game->library))
                        count++;
                    if(stackCard == card && (card->previousZone == card->controller()->game->library||card->previousZone == card->controller()->opponent()->game->library))
                        count++;
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("exilecast");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card && (stackCard->previousZone == card->controller()->game->exile||stackCard->previousZone == card->controller()->opponent()->game->exile))
                        count++;
                    if(stackCard == card && (card->previousZone == card->controller()->game->exile||card->previousZone == card->controller()->opponent()->game->exile))
                        count++;
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("sidecast");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card && (stackCard->previousZone == card->controller()->game->sideboard||stackCard->previousZone == card->controller()->opponent()->game->sideboard))
                        count++;
                    if(stackCard == card && (card->previousZone == card->controller()->game->sideboard||card->previousZone == card->controller()->opponent()->game->sideboard))
                        count++;
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("commandzonecast");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card && (stackCard->previousZone == card->controller()->game->commandzone||stackCard->previousZone == card->controller()->opponent()->game->commandzone))
                        count++;
                    if(stackCard == card && (card->previousZone == card->controller()->game->commandzone||card->previousZone == card->controller()->opponent()->game->commandzone))
                        count++;
                }
                if(!count)
                    return 0;
        }
        //"isfacedown": the card is face down (a cloaked permanent's ward)
        check = restriction[i].find("isfacedown");
        if(check != string::npos && !card->isFacedown)
            return 0;
        //"notcopy": the card is not a copy of a spell (cipher: a copy cannot be encoded, CR 702.99)
        check = restriction[i].find("notcopy");
        if(check != string::npos && card->isToken)
            return 0;
        check = restriction[i].find("rebound");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->stack->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * stackCard = player->game->stack->cardsSeenThisTurn[k];
                    if(stackCard->next && stackCard->next == card && (card->previousZone == card->controller()->game->hand||card->previousZone == card->controller()->opponent()->game->hand))
                        count++;
                    if(stackCard == card && (card->previousZone == card->controller()->game->hand||card->previousZone == card->controller()->opponent()->game->hand))
                        count++;
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("revolt");
        if(check != string::npos)
        {
                int count = 0;
                for(unsigned int k = 0; k < player->game->hand->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * tCard = player->game->hand->cardsSeenThisTurn[k];
                    if(tCard && tCard->previousZone == card->controller()->game->battlefield)
                        count++;
                }
                for(unsigned int k = 0; k < player->game->exile->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * tCard = player->game->exile->cardsSeenThisTurn[k];
                    if(tCard && tCard->previousZone == card->controller()->game->battlefield)
                        count++;
                }
                for(unsigned int k = 0; k < player->game->library->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * tCard = player->game->library->cardsSeenThisTurn[k];
                    if(tCard && tCard->previousZone == card->controller()->game->battlefield)
                        count++;
                }
                for(unsigned int k = 0; k < player->game->graveyard->cardsSeenThisTurn.size(); k++)
                {
                    MTGCardInstance * tCard = player->game->graveyard->cardsSeenThisTurn[k];
                    if(tCard && tCard->previousZone == card->controller()->game->battlefield)
                        count++;
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("voidactive");
        if(check != string::npos)
        {
                //Void (EOE): a NONLAND permanent - anyone's, unlike revolt - left the battlefield this turn,
                //or a spell was warped this turn. Named "voidactive" because a plain "void" would also match
                //the existing compare(hascntvoid) restrictions. Elegy Acolyte fired every end step without it.
                int count = 0;
                for (int pi = 0; pi < 2 && !count; pi++)
                {
                    Player * zp = observer->players[pi];
                    MTGGameZone * zones[] = { zp->game->hand, zp->game->exile, zp->game->library, zp->game->graveyard };
                    for (int z = 0; z < 4 && !count; z++)
                    {
                        for (unsigned int k = 0; k < zones[z]->cardsSeenThisTurn.size(); k++)
                        {
                            MTGCardInstance * tCard = zones[z]->cardsSeenThisTurn[k];
                            if (tCard && !tCard->hasType(Subtypes::TYPE_LAND)
                                && (tCard->previousZone == observer->players[0]->game->battlefield
                                    || tCard->previousZone == observer->players[1]->game->battlefield))
                            {
                                count++;
                                break;
                            }
                        }
                    }
                    //Warped: cast for its alternative cost by a card castable from exile - every warp card is.
                    for (unsigned int k = 0; k < zp->game->stack->cardsSeenThisTurn.size() && !count; k++)
                    {
                        MTGCardInstance * sCard = zp->game->stack->cardsSeenThisTurn[k];
                        if (sCard && sCard->alternateCostPaid[ManaCost::MANA_PAID_WITH_ALTERNATIVE] > 0
                            && sCard->basicAbilities[(int)Constants::CANPLAYFROMEXILE])
                            count++;
                    }
                }
                if(!count)
                    return 0;
        }
        check = restriction[i].find("morbid");
        if(check != string::npos)
        {
            bool isMorbid = false;
            for(int cp = 0;cp < 2;cp++)
            {
                Player * checkCurrent = observer->players[cp];
                MTGGameZone * grave = checkCurrent->game->graveyard;
                for(unsigned int gy = 0;gy < grave->cardsSeenThisTurn.size();gy++)
                {
                    MTGCardInstance * checkCard = grave->cardsSeenThisTurn[gy];
                    if(checkCard->isCreature() &&
                        ((checkCard->previousZone == checkCurrent->game->battlefield)||
                        (checkCard->previousZone == checkCurrent->opponent()->game->battlefield))//died from battlefield
                        )
                    {
                        isMorbid = true;
                        break;
                    }
                }
                if(isMorbid)
                    break;
            }
            if(!isMorbid)
                return 0;
        }
        check = restriction[i].find("deadpermanent");
        if(check != string::npos)
        {
            bool deadpermanent = false;
            for(int cp = 0;cp < 2;cp++)
            {
                Player * checkCurrent = observer->players[cp];
                MTGGameZone * grave = checkCurrent->game->graveyard;
                for(unsigned int gy = 0;gy < grave->cardsSeenThisTurn.size();gy++)
                {
                    MTGCardInstance * checkCard = grave->cardsSeenThisTurn[gy];
                    if(checkCard->isPermanent() &&
                        ((checkCard->previousZone == checkCurrent->game->battlefield)||
                        (checkCard->previousZone == checkCurrent->opponent()->game->battlefield))//died from battlefield
                        )
                    {
                        deadpermanent = true;
                        break;
                    }
                }
                if(deadpermanent)
                    break;
            }
            if(!deadpermanent)
                return 0;
        }
        check = restriction[i].find("deadcreart");
        if(check != string::npos)
        {
            bool deadcreart = false;
            for(int cp = 0;cp < 2;cp++)
            {
                Player * checkCurrent = observer->players[cp];
                MTGGameZone * grave = checkCurrent->game->graveyard;
                for(unsigned int gy = 0;gy < grave->cardsSeenThisTurn.size();gy++)
                {
                    MTGCardInstance * checkCard = grave->cardsSeenThisTurn[gy];
                    if((checkCard->isCreature() || checkCard->hasType(Subtypes::TYPE_ARTIFACT)) &&
                        ((checkCard->previousZone == checkCurrent->game->battlefield)||
                        (checkCard->previousZone == checkCurrent->opponent()->game->battlefield))//died from battlefield
                        )
                    {
                        deadcreart = true;
                        break;
                    }
                }
                if(deadcreart)
                    break;
            }
            if(!deadcreart)
                return 0;
        }
        check = restriction[i].find("hasdead");
        if(check != string::npos)
        {
            bool hasdeadtype = false;
            string checktype = "";
            Player * checkCurrent = NULL;
            if(restriction[i].find("oppo") != string::npos){
                checktype = restriction[i].substr(11);
                checkCurrent = card->controller()->opponent();
            } else {
                checktype = restriction[i].substr(9);
                checkCurrent = card->controller();
            }
            MTGGameZone * grave = checkCurrent->game->graveyard;
            for(unsigned int gy = 0; gy < grave->cardsSeenThisTurn.size(); gy++)
            {
                MTGCardInstance * checkCard = grave->cardsSeenThisTurn[gy];
                if(checkCard->hasType(checktype) &&
                    ((checkCard->previousZone == checkCurrent->game->battlefield))) //died from battlefield
                {
                    hasdeadtype = true;
                    break;
                }
            }
            if(!hasdeadtype)
                return 0;
        }
        check = restriction[i].find("zerodead");
        if(check != string::npos)//returns true if zero
        {
            bool hasDeadCreature = false;
            Player * checkCurrent = card->controller();
            MTGGameZone * grave = checkCurrent->game->graveyard;
            for(unsigned int gy = 0;gy < grave->cardsSeenThisTurn.size();gy++)
            {
                MTGCardInstance * checkCard = grave->cardsSeenThisTurn[gy];
                if(checkCard->isCreature() &&
                    ((checkCard->previousZone == checkCurrent->game->battlefield))//died from your battlefield
                    )
                {
                    hasDeadCreature = true;
                    break;
                }
            }
            if(hasDeadCreature)
                return 0;
        }
        //Ensnaring Bridge
        check = restriction[i].find("powermorethanopponenthand");
        if (check != string::npos)//for opponent creatures
        {
            Player * checkCurrent = card->controller();
            if(card->power <= checkCurrent->opponent()->game->hand->nb_cards)
                return 0;
        }

        check = restriction[i].find("powermorethancontrollerhand");
        if (check != string::npos)//for controller creatures
        {
            Player * checkCurrent = card->controller();
            if(card->power <= checkCurrent->game->hand->nb_cards)
                return 0;
        }
        //end

        check = restriction[i].find("morecardsthanopponent");
        if (check != string::npos)
        {
            Player * checkCurrent = card->controller();
            if(checkCurrent->game->hand->nb_cards <= checkCurrent->opponent()->game->hand->nb_cards)
                return 0;
        }

        check = restriction[i].find("delirium");
        if (check != string::npos)
        {
                Player * checkCurrent = card->controller();
                MTGGameZone * grave = checkCurrent->game->graveyard;

                int checkTypesAmount = 0;
                if (grave->hasType("creature")) checkTypesAmount++;
                if (grave->hasType("enchantment")) checkTypesAmount++;
                if (grave->hasType("sorcery")) checkTypesAmount++;
                if (grave->hasType("instant")) checkTypesAmount++;
                if (grave->hasType("land")) checkTypesAmount++;
                if (grave->hasType("artifact")) checkTypesAmount++;
                if (grave->hasType("planeswalker")) checkTypesAmount++;
                if (grave->hasType("battle")) checkTypesAmount++;
                if (grave->hasType("kindred")) checkTypesAmount++;
                if (checkTypesAmount < 4)
                return 0;
        }

        check = restriction[i].find("notdelirum");
        if (check != string::npos)
        {
                Player * checkCurrent = card->controller();
                MTGGameZone * grave = checkCurrent->game->graveyard;

                int checkTypesAmount = 0;
                if (grave->hasType("creature")) checkTypesAmount++;
                if (grave->hasType("enchantment")) checkTypesAmount++;
                if (grave->hasType("sorcery")) checkTypesAmount++;
                if (grave->hasType("instant")) checkTypesAmount++;
                if (grave->hasType("land")) checkTypesAmount++;
                if (grave->hasType("artifact")) checkTypesAmount++;
                if (grave->hasType("planeswalker")) checkTypesAmount++;
                if (grave->hasType("battle")) checkTypesAmount++;
                if (grave->hasType("kindred")) checkTypesAmount++;
                if (checkTypesAmount > 3)
                return 0;
        }

        check = restriction[i].find("miracle");
        if(check != string::npos)
        {
            if(observer->turn < 1 && card->controller()->drawCounter < 1)
                return 0;
            if(card->previous && !card->previous->miracle)
                return 0;
        }

        check = restriction[i].find("madnessplayed");
        if (check != string::npos)
        {
            if (card->previous && !card->previous->MadnessPlay)
                return 0;
        }

        check = restriction[i].find("prowl");
        if(check != string::npos)
        {
            vector<string>typeToCheck = parseBetween(restriction[i],"prowl(",")");
            bool isProwled = false;
            if(typeToCheck.size())
            {
                vector<string>splitTypes = split(typeToCheck[1],' ');
                if(splitTypes.size())
                {
                    for (size_t k = 0; k < splitTypes.size(); ++k)
                    {
                        string theType = splitTypes[k];
                        for (size_t j = 0; j < card->controller()->prowledTypes.size(); ++j)
                        {
                            if ( card->controller()->prowledTypes[j] == splitTypes[k])
                            {
                                isProwled = true;
                                break;
                            }
                        }
                    }
                }
                else
                {
                    for (size_t j = 0; j < card->controller()->prowledTypes.size(); ++j)
                    {
                        if (  card->controller()->prowledTypes[j] == typeToCheck[1])
                        {
                            isProwled = true;
                            break;
                        }
                    }
                }

            }
            else
            {
                for (size_t j = 0; j < card->controller()->prowledTypes.size(); ++j)
                {
                    if ( card->hasSubtype( card->controller()->prowledTypes[j] ))
                    {
                        isProwled = true;
                        break;
                    }
                }
            }
            if(!isProwled)
                return 0;
        }

        check = restriction[i].find("spent(");
        if(check != string::npos)
        {
            vector<string>spentMana = parseBetween(restriction[i],"spent(",")");
            if(spentMana.size())
            {
                ManaCost * costToCheck = ManaCost::parseManaCost(restriction[i]);
                ManaCost * spent = card->getManaCost()->getManaUsedToCast();
                if(spent && costToCheck && !spent->canAfford(costToCheck,0))
                {
                    SAFE_DELETE(costToCheck);
                    return 0;
                }
                SAFE_DELETE(costToCheck);
            }
        }

        //only the bare keyword: compare(pdiscardedthisturn) and type(*[discarded]|...) also contain it
        check = restriction[i].find("discarded");
        if(check != string::npos && restriction[i].find("(") == string::npos)
        {
            if(!card->discarded)
                return 0;
        }

        check = restriction[i].find("hasexerted");
        if(check != string::npos)
        {
            if(!card->exerted)
                return 0;
        }

        check = restriction[i].find("notexerted");
        if(check != string::npos)
        {
            if(card->exerted)
                return 0;
        }

        check = restriction[i].find("discardbyopponent");
        if(check != string::npos)
        {
            bool matchOpponent = false;
            if(card->discarderOwner)
                if(card->controller()->opponent() == card->discarderOwner)
                    matchOpponent = true;

            if(!matchOpponent)
                return 0;
        }

        check = restriction[i].find("copiedacard");
        if(check != string::npos)
        {
            if(!card->isACopier)
                return 0;
        }

        check = restriction[i].find("geared");
        if (check != string::npos)
        {
            if (card->equipment < 1)
                return 0;
        }

        check = restriction[i].find("canuntap");
        if(check != string::npos)
        {
            if(card->frozen >= 1 || card->basicAbilities[(int)Constants::DOESNOTUNTAP] || !card->isTapped())
                return 0;
        }

        check = restriction[i].find("raid");
        if(check != string::npos)
        {
            if(card->controller()->raidcount < 1)
                return 0;
        }
        
        check = restriction[i].find("oppoattacked");
        if(check != string::npos)
        {
            if(card->controller()->opponent()->raidcount < 1)
                return 0;
        }

        check = restriction[i].find("opponentdamagedbycombat");
        if(check != string::npos)
        {
            if(card->controller()->dealsdamagebycombat < 1)
                return 0;
        }

        check = restriction[i].find("lessorequalcreatures");
        if(check != string::npos)
        {
            bool condition = (card->controller()->opponent()->inPlay()->countByType("creature") >= card->controller()->inPlay()->countByType("creature"));
            if(!condition)
                return 0;
        }

        check = restriction[i].find("lessorequallands");
        if(check != string::npos)
        {
            bool condition = (card->controller()->opponent()->inPlay()->countByType("land") >= card->controller()->inPlay()->countByType("land"));
            if(!condition)
                return 0;
        }

        check = restriction[i].find("outnumbered");//opponent controls atleast 4 or more creatures than you
        if(check != string::npos)
        {
            bool isoutnumbered = (card->controller()->opponent()->inPlay()->countByType("creature") - card->controller()->inPlay()->countByType("creature"))>3;
            if(!isoutnumbered)
                return 0;
        }

        check = restriction[i].find("hasdefender");
        if(check != string::npos)
        {
            if(!card->has(Constants::DEFENDER))
                return 0;
        }

        check = restriction[i].find("didblock");
        if(check != string::npos)
        {
            if(!card->didblocked)
                return 0;
        }

        check = restriction[i].find("didattack");
        if(check != string::npos)
        {
            if(!card->didattacked)
                return 0;
        }

        check = restriction[i].find("didntattack");
        if(check != string::npos)
        {
            if(card->didattacked)
                return 0;
        }
        
        check = restriction[i].find("didcombatdamagetofoe");
        if(check != string::npos)
        {
            if(card->combatdamageToOpponent == 0)
                return 0;
        }

        check = restriction[i].find("ownerscontrol");
        if(check != string::npos)
        {
            if(card->currentZone != card->owner->game->battlefield)
                return 0;
        }
        check = restriction[i].find("opponentscontrol");
        if(check != string::npos)
        {
            if(card->currentZone == card->owner->game->battlefield)
                return 0;
        }
        check = restriction[i].find("one of a kind");
        if(check != string::npos)
        {
            if(player->game->inPlay->hasName(card->name))
                return 0;
        }
        check = restriction[i].find("before attackers");
        if(check != string::npos)
        {
            if(cPhase > MTG_PHASE_COMBATBEGIN)
                return 0;
        }
        check = restriction[i].find("before battle damage");
        if(check != string::npos)
        {
            if(cPhase > MTG_PHASE_COMBATBLOCKERS)
                return 0;
        }
        check = restriction[i].find("after battle");
        if(check != string::npos)
        {
            if(cPhase < MTG_PHASE_COMBATBLOCKERS)
                return 0;
        }
        check = restriction[i].find("during battle");
        if(check != string::npos)
        {
            if(cPhase < MTG_PHASE_COMBATBEGIN ||cPhase > MTG_PHASE_COMBATEND )
                return 0;
        }
        check = restriction[i].find("during my main phases");
        if(check != string::npos)
        {
            if( player != observer->currentPlayer || (cPhase != MTG_PHASE_FIRSTMAIN && cPhase != MTG_PHASE_SECONDMAIN) ) //was && / ||: only ever checked the turn
                return 0;
        }
        check = restriction[i].find("during my turn");
        if(check != string::npos)
        {
            if(player != observer->currentPlayer)
                return 0;
        }
        check = restriction[i].find("during opponent turn");
        if(check != string::npos)
        {
            if(player == observer->currentPlayer)
                return 0;
        }
        check = restriction[i].find("control snow land");
        if(check != string::npos)
        {
            if(!player->game->inPlay->hasPrimaryType("snow","land"))
                return 0;
        }
        check = restriction[i].find("control two or more vampires");
        if(check != string::npos)
        {
            restriction.push_back("type(vampire|mybattlefield)~morethan~1");
        }
        check = restriction[i].find("control less artifacts");
        if(check != string::npos)
        {
            restriction.push_back("type(artifact|mybattlefield)~lessthan~type(artifact|opponentbattlefield)");
        }
        check = restriction[i].find("control less enchantments");
        if(check != string::npos)
        {
            restriction.push_back("type(enchantment|mybattlefield)~lessthan~type(enchantment|opponentbattlefield)");
        }
        check = restriction[i].find("control less creatures");
        if(check != string::npos)
        {
            restriction.push_back("type(creature|mybattlefield)~lessthan~type(creature|opponentbattlefield)");
        }
        check = restriction[i].find("control less lands");
        if(check != string::npos)
        {
            restriction.push_back("type(land|mybattlefield)~lessthan~type(land|opponentbattlefield)");
        }
        check = restriction[i].find("control more creatures");
        if(check != string::npos)
        {
            restriction.push_back("type(creature|mybattlefield)~morethan~type(creature|opponentbattlefield)");
        }
        check = restriction[i].find("control more lands");
        if(check != string::npos)
        {
            restriction.push_back("type(land|mybattlefield)~morethan~type(land|opponentbattlefield)");
        }
        check = restriction[i].find("didnotcastnontoken");
        if(check != string::npos)
        {
            restriction.push_back("lastturn(*[-token]|opponentstack,opponentbattlefield)~lessthan~1");
        }
        check = restriction[i].find("control three or more lands with same name");
        if(check != string::npos)
        {
            if(player != observer->currentPlayer)
                return 0;
            bool found = false;
            for(unsigned int i = 0; i < observer->currentPlayer->game->inPlay->cards.size() && !found; i++){
                if(observer->currentPlayer->game->inPlay->cards[i]->hasType("land")){
                    for(unsigned int j = i+1; j < observer->currentPlayer->game->inPlay->cards.size() && !found; j++){
                        if(observer->currentPlayer->game->inPlay->cards[j]->hasType("land") && observer->currentPlayer->game->inPlay->cards[j]->name == observer->currentPlayer->game->inPlay->cards[i]->name){
                            for(unsigned int k = j+1; k < observer->currentPlayer->game->inPlay->cards.size() && !found; k++){
                                if(observer->currentPlayer->game->inPlay->cards[k]->hasType("land") && observer->currentPlayer->game->inPlay->cards[k]->name == observer->currentPlayer->game->inPlay->cards[i]->name){
                                    found = true;
                                }
                            }
                        }
                    }
                }
            }
            if(!found)
                return 0;
        }
        check = restriction[i].find("coven"); //Player controls three or more creatures with different powers
        if(check != string::npos)
        {
            if(player != observer->currentPlayer)
                return 0;
            bool found = false;
            for(unsigned int i = 0; i < observer->currentPlayer->game->inPlay->cards.size() && !found; i++){
                if(observer->currentPlayer->game->inPlay->cards[i]->hasType(Subtypes::TYPE_CREATURE)){
                    for(unsigned int j = i+1; j < observer->currentPlayer->game->inPlay->cards.size() && !found; j++){
                        if(observer->currentPlayer->game->inPlay->cards[j]->hasType(Subtypes::TYPE_CREATURE) && observer->currentPlayer->game->inPlay->cards[j]->power != observer->currentPlayer->game->inPlay->cards[i]->power){
                            for(unsigned int k = j+1; k < observer->currentPlayer->game->inPlay->cards.size() && !found; k++){
                                if(observer->currentPlayer->game->inPlay->cards[k]->hasType(Subtypes::TYPE_CREATURE) && (observer->currentPlayer->game->inPlay->cards[k]->power != observer->currentPlayer->game->inPlay->cards[i]->power && observer->currentPlayer->game->inPlay->cards[k]->power != observer->currentPlayer->game->inPlay->cards[j]->power)){
                                    found = true;
                                }
                            }
                        }
                    }
                }
            }
            if(!found)
                return 0;
        }
        check = restriction[i].find("trainer"); //Player controls an attacking creature with greater power than the current one.
        if(check != string::npos)
        {
            if(player != observer->currentPlayer || !card->isAttacker())
                return 0;
            bool found = false;
            for(unsigned int i = 0; i < observer->currentPlayer->game->inPlay->cards.size() && !found; i++){
                if(observer->currentPlayer->game->inPlay->cards[i]->hasType(Subtypes::TYPE_CREATURE) && observer->currentPlayer->game->inPlay->cards[i]->isAttacker() && observer->currentPlayer->game->inPlay->cards[i]->power > card->power){
                    found = true;
                }
            }
            if(!found)
                return 0;
        }
        check = restriction[i].find("can play");
        if(check != string::npos)
        {
            if(!card->getId())
                return 0; //Fixed a crash when AI plays.
            string type = restriction[i];
            type = type.replace(0,9,"");
            MTGCardInstance* cardDummy = card->clone();
            for (int i = ((int)cardDummy->types.size())-1; i >= 0; --i)
                cardDummy->removeType(cardDummy->types[i]);
            cardDummy->addType(type);
            bool canplay = true;
            if (cardDummy->isLand() && observer->currentActionPlayer->game->playRestrictions->canPutIntoZone(cardDummy, observer->currentActionPlayer->game->inPlay) == PlayRestriction::CANT_PLAY)
                canplay = false;
            if (!cardDummy->isLand() && observer->currentActionPlayer->game->playRestrictions->canPutIntoZone(cardDummy, observer->currentActionPlayer->game->stack) == PlayRestriction::CANT_PLAY)
                canplay = false;
            if ((cardDummy->owner == observer->currentActionPlayer || cardDummy->owner == observer->isInterrupting) && !cardDummy->hasType(Subtypes::TYPE_INSTANT) && !cardDummy->StackIsEmptyandSorcerySpeed())
                canplay = false;
            SAFE_DELETE(cardDummy);
            if(!canplay)
                return 0;
        }
        check = restriction[i].find("paid(");
        if(check != string::npos)
        {
            vector<string>getPaid = parseBetween(restriction[i].c_str(),"paid(",")");
            string paid = getPaid[1];
            for (size_t j = 0; j < sizeof(kAlternateCostIds)/sizeof(kAlternateCostIds[0]); ++j)
            {
                string keyword = kAlternateCostKeywords[j];
                if (paid.find(keyword) != string::npos)
                {
                    if (!(card->alternateCostPaid[j] > 0 ))
                    {
                        return 0;
                    }
                }
            }
        }
        check = restriction[i].find("never");
        if(check != string::npos)
            return 0;
    }
    return 1;
}

int AbilityFactory::parseRestriction(string s)
{
    if (s.find("myturnonly") != string::npos)
        return ActivatedAbility::PLAYER_TURN_ONLY;
    if (s.find("opponentturnonly") != string::npos)
        return ActivatedAbility::OPPONENT_TURN_ONLY;
    if (s.find("assorcery") != string::npos)
        return ActivatedAbility::AS_SORCERY;

    string types[] = { "my", "opponent", "" };
    int starts[] = { ActivatedAbility::MY_BEFORE_BEGIN, ActivatedAbility::OPPONENT_BEFORE_BEGIN, ActivatedAbility::BEFORE_BEGIN };
    for (int j = 0; j < 3; ++j)
    {
        size_t found = s.find(types[j]);
        if (found != string::npos)
        {
            for (int i = 0; i < NB_MTG_PHASES; i++)
            {
                string toFind = types[j];
                toFind.append(Constants::MTGPhaseCodeNames[i]).append("only");
                found = s.find(toFind);
                if (found != string::npos)
                {
                    return starts[j] + i;
                }
            }
        }
    }

    return ActivatedAbility::NO_RESTRICTION;
}

int AbilityFactory::countCards(TargetChooser * tc, Player * player, int option)
{
    int result = 0;
    for (int i = 0; i < 2; i++)
    {
        if (player && player != observer->players[i])
            continue;
        MTGGameZone * zones[] = { observer->players[i]->game->inPlay, observer->players[i]->game->graveyard, observer->players[i]->game->hand, observer->players[i]->game->exile, observer->players[i]->game->commandzone };
        for (int k = 0; k < 5; k++)
        {
            for (int j = zones[k]->nb_cards - 1; j >= 0; j--)
            {
                MTGCardInstance * current = zones[k]->cards[j];
                if (tc->canTarget(current))
                {
                    switch (option)
                    {
                    case COUNT_POWER:
                        result += current->power;
                        break;
                    default:
                        result++;
                        break;
                    }
                }
            }
        }
    }
    return result;
}

Counter * AbilityFactory::parseCounter(string s, MTGCardInstance * target, Spell * spell)
{
    int nb = 1;
    int maxNb = 0;
    string name = "";
    string nbstr = "1";
    string maxNbstr = "0";
    string spt = "";

    vector<string>splitCounter = split(s,',');
    //counter(0/0.1.name) is the comma-free form. A dot inside braces belongs to a filter in the
    //amount - counter(1/1,type:*[counter{0/0.1.Pile}]:exile) (Intrude on the Mind) - not a separator.
    bool dotOutsideBraces = false;
    int braceDepth = 0;
    for (size_t i = 0; i < s.size() && !dotOutsideBraces; i++)
    {
        if (s[i] == '{') braceDepth++;
        else if (s[i] == '}' && braceDepth) braceDepth--;
        else if (s[i] == '.' && !braceDepth) dotOutsideBraces = true;
    }
    vector<string>splitCounterCheck = split(s,'.');
    if(dotOutsideBraces && splitCounter.size() < splitCounterCheck.size())
    {
        splitCounter = splitCounterCheck;//use the one with the most results.
    }
    if(!splitCounter.size())
    {
        return NULL;
    }
    if(splitCounter.size() > 0)//counter(1/1)
    {
        spt = splitCounter[0];
    }
    if(splitCounter.size() > 1)//counter(1/1,1)
    {
        nbstr = splitCounter[1];
    }
    if(splitCounter.size() > 2)//counter(0/0,1,charge)
    {
        name = splitCounter[2];
    }
    if(splitCounter.size() > 3)//counter(0/0,1,charge,2)
    {
        maxNbstr = splitCounter[3];
    }
    WParsedInt * wpi;
    if (target)
    {
        wpi = NEW WParsedInt(nbstr, spell, target);
    }
    else
    {
        wpi = NEW WParsedInt(atoi(nbstr.c_str()));
    }
    nb = wpi->getValue();
    delete (wpi);
    WParsedInt * wpinb;
    if (target)
    {
        wpinb = NEW WParsedInt(maxNbstr, spell, target);
    }
    else
    {
        wpinb = NEW WParsedInt(atoi(maxNbstr.c_str()));
    }
    maxNb = wpinb->getValue();
    delete(wpinb);

    int power, toughness;
    if (parsePowerToughness(spt, &power, &toughness))
    {
        Counter * counter = NEW Counter(target, name.c_str(), power, toughness);
        counter->nb = nb;
        counter->maxNb = maxNb;
        return counter;
    }
    return NULL;
}

int AbilityFactory::parsePowerToughness(string s, int *power, int *toughness)
{
    vector<string>splitPT = split(s,'/');
    vector<string>splitPTCheck = split(s,'%');
    if(splitPT.size() < 2 && splitPT.size() < splitPTCheck.size())
    {
        splitPT = splitPTCheck;
    }
    //Both [0] and [1] are indexed below, so an empty check is not enough: a spec
    //with no separator (e.g. a bare "*") splits to size 1 and splitPT[1] read off
    //the end of the vector, crashing inside atoi.
    if(splitPT.size() < 2)
    {
        return 0;
    }
    *power = atoi(splitPT[0].c_str());
    *toughness = atoi(splitPT[1].c_str());
    return 1;
}

TargetChooser * AbilityFactory::parseSimpleTC(const std::string& s, const std::string& _starter, MTGCardInstance * card, bool forceNoTarget)
{
    string starter = _starter;
    starter.append("(");

    size_t found = s.find(starter);
    if (found == string::npos)
        return NULL;

    size_t start = found + starter.size(); 

    size_t end = s.find(")", start);
    if (end == string::npos)
    {
        DebugTrace("malformed syntax " << s);
        return NULL;
    }

    string starget = s.substr(start , end - start);
    TargetChooserFactory tcf(observer);
    TargetChooser * tc =  tcf.createTargetChooser(starget, card);

    if (tc && forceNoTarget)
        tc->targetter = NULL;

    return tc;
}

// evaluate trigger ability
// ie auto=@attacking(mytgt):destroy target(*)
// eval only the text between the @ and the first :
TriggeredAbility * AbilityFactory::parseTrigger(string s, string wholeLine, int id, Spell *, MTGCardInstance *card,
                                                Targetable * target)
{
    size_t found = string::npos;

    //restrictions on triggers  
    bool once = (s.find("once") != string::npos);
    bool sourceUntapped = (s.find("sourcenottap") != string::npos);
    bool sourceTap = (s.find("sourcetap") != string::npos);
    bool limitOnceATurn = (s.find("turnlimited") != string::npos);
    bool isSuspended = (s.find("suspended") != string::npos);
    bool opponentPoisoned = (s.find("opponentpoisoned") != string::npos);
    bool lifelost = (s.find("foelost(") != string::npos);
    int lifeamount = lifelost ? atoi(s.substr(s.find("foelost(") + 8,')').c_str()) : 0;
    bool neverRemove = (s.find("dontremove") != string::npos);

    //Expend N (TrExpend): @expend(4), @expendfoe(4).
    {
        size_t at = s.find("expend(");
        bool foe = false;
        if (at == string::npos)
        {
            at = s.find("expendfoe(");
            foe = (at != string::npos);
        }
        if (at != string::npos)
        {
            size_t start = s.find("(", at) + 1;
            int amount = atoi(s.substr(start).c_str());
            if (amount <= 0)
                return NULL;
            return NEW TrExpend(observer, id, card, amount, foe, once);
        }
    }
    //A card leaves a graveyard (TrCardLeftGraveyard). Checked first: "...graveyard(" must not
    //reach the movedto/from parsing below.
    {
        const char * keys[] = { "leftmygraveyard(", "leftopponentgraveyard(", "leftanygraveyard(" };
        for (int k = 0; k < 3; k++)
        {
            size_t at = s.find(keys[k]);
            if (at == string::npos)
                continue;
            size_t start = at + strlen(keys[k]);
            size_t end = s.find(")", start);
            if (end == string::npos)
                return NULL;
            string types = s.substr(start, end - start);
            if (types.find("|") == string::npos)
                types.append("|*");
            TargetChooserFactory tcf(observer);
            TargetChooser * ltc = tcf.createTargetChooser(types, card);
            if (!ltc)
                return NULL;
            ltc->targetter = NULL;
            bool oneOrMore = (s.find("oneormore") != string::npos);
            return NEW TrCardLeftGraveyard(observer, id, card, ltc, k, oneOrMore, once, limitOnceATurn);
        }
    }

    //Card Changed Zone
    found = s.find("movedto(");
    if (found != string::npos)
    {
        size_t end = s.find(")");
        string starget = s.substr(found + 8, end - found - 8);
        TargetChooserFactory tcf(observer);

        TargetChooser *toTc = NULL;
        TargetChooser *toTcCard = NULL;
        end = starget.find("|");
        if (end == string::npos)
        {
            toTcCard = tcf.createTargetChooser("*", card);
            found = 0;
        }
        else
        {
            toTcCard = tcf.createTargetChooser(starget.substr(0, end).append("|*"), card);
            found = end + 1;
        }
        //createTargetChooser returns NULL for a selector it cannot parse. Bailing out
        //keeps one malformed card from killing the engine while parsing its trigger.
        if (!toTcCard)
            return NULL;
        toTcCard->setAllZones();
        toTcCard->targetter = NULL; //avoid protection from
        starget = starget.substr(found, end - found).insert(0, "*|");
        toTc = tcf.createTargetChooser(starget, card);
        toTc->targetter = NULL; //avoid protection from

        TargetChooser *fromTc = NULL;
        TargetChooser * fromTcCard = NULL;
        found = s.find("from(");
        if (found != string::npos)
        {
            end = s.find("|", found);
            if (end == string::npos || end > s.find(")", found)) //one in "restriction{type(..|..)}" is not that of from( )
            {
                fromTcCard = tcf.createTargetChooser("*", card);
                found = found + 5;
            }
            else
            {
                fromTcCard = tcf.createTargetChooser(s.substr(found + 5, end - found - 5).append("|*"), card);
                found = end + 1;
            }
            fromTcCard->setAllZones();
            fromTcCard->targetter=NULL; //avoid protection from
            end = s.find(")", found);
            starget = s.substr(found, end - found).insert(0, "*|");
            fromTc = tcf.createTargetChooser(starget, card);
            fromTc->targetter = NULL; //avoid protection from
        }
        TrCardAddedToZone * mover = NEW TrCardAddedToZone(observer, id, card, (TargetZoneChooser *) toTc, toTcCard, (TargetZoneChooser *) fromTc, fromTcCard, once, sourceUntapped, isSuspended, limitOnceATurn);
        mover->orCopied = s.find(" orcopied") != string::npos;
        if(neverRemove && mover)
        {
            mover->forcedAlive = 1;
            mover->forceDestroy = -1;
        }
        return mover;
    }

    //Card unTapped
    if (TargetChooser *tc = parseSimpleTC(s,"untapped", card))
        return NEW TrCardTapped(observer, id, card, tc, false, once, limitOnceATurn);

    //Card Tapped
    if (TargetChooser *tc = parseSimpleTC(s,"tapped", card))
        return NEW TrCardTapped(observer, id, card, tc, true, once, limitOnceATurn);

    //Card regenerated
    if (TargetChooser *tc = parseSimpleTC(s,"regenerated", card))
        return NEW TrCardRegenerated(observer, id, card, tc, once, limitOnceATurn);

    //Card Tapped for mana
    if (TargetChooser *tc = parseSimpleTC(s,"tappedformana", card))
        return NEW TrCardTappedformana(observer, id, card, tc, true, once, limitOnceATurn);

    //Card Produced some mana
    if (TargetChooser *tc = parseSimpleTC(s,"producedmana", card))
        return NEW TrCardManaproduced(observer, id, card, tc, once, limitOnceATurn);

    //Card Transforms
    if (TargetChooser *tc = parseSimpleTC(s,"transformed", card))
        return NEW TrCardTransformed(observer, id, card, tc, once, limitOnceATurn);

    //Card Faces Up
    if (TargetChooser *tc = parseSimpleTC(s,"facedup", card))
        return NEW TrCardFaceUp(observer, id, card, tc, once, limitOnceATurn);

    //Card Phases In
    if (TargetChooser *tc = parseSimpleTC(s,"phasedin", card))
        return NEW TrCardPhasesIn(observer, id, card, tc, once, limitOnceATurn);

    //Card Exerted
    if (TargetChooser *tc = parseSimpleTC(s,"exerted", card))
        return NEW TrCardExerted(observer, id, card, tc, once, limitOnceATurn);

//CombatTrigger
    //Card attacked and is blocked
    found = s.find("combat(");
    if (found != string::npos)
    {
        size_t end = s.find(")",found);
        string combatTrigger = s.substr(found + 7, end - found - 7);
        //find combat traits, only trigger types, the general restrictions are found earlier.
        bool attackingTrigger = false;
        bool attackedAloneTrigger = false;
        bool notBlockedTrigger = false;
        bool attackBlockedTrigger = false;
        bool blockingTrigger = false;
        vector <string> combatTriggerVector = split(combatTrigger, ',');
        for (unsigned int i = 0 ; i < combatTriggerVector.size() ; i++)
        { 
            if(combatTriggerVector[i] == "attacking")
                attackingTrigger = true;
            if(combatTriggerVector[i] == "attackedalone")
                attackedAloneTrigger = true;
            if(combatTriggerVector[i] == "notblocked")
                notBlockedTrigger = true;
            if(combatTriggerVector[i] == "blocked")
                attackBlockedTrigger = true;
            if(combatTriggerVector[i] == "blocking")
                blockingTrigger = true;
        }  
        //build triggers TCs
        TargetChooser *tc = parseSimpleTC(s, "source", card);
        if(!tc)//a source( is required, from( is optional.
            return NULL;

        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        
        return NEW TrCombatTrigger(observer, id, card, tc, fromTc, once, limitOnceATurn, sourceUntapped, opponentPoisoned,
            attackingTrigger, attackedAloneTrigger, notBlockedTrigger, attackBlockedTrigger, blockingTrigger);
    }

    //poisoned player - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "poisonedof", card)){
        int plus = 0;
        bool duplicate = false;
        bool half = false;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        return NEW TrplayerPoisoned(observer, id, card, tc, once, true, false, plus, duplicate, half);
    }

    //poisoned player - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "poisonedfoeof", card)){
        int plus = 0;
        bool duplicate = false;
        bool half = false;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        return NEW TrplayerPoisoned(observer, id, card, tc, once, false, true, plus, duplicate, half);
    }

    //energized player - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "energizedof", card)){
        int plus = 0;
        bool duplicate = false;
        bool half = false;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        return NEW TrplayerEnergized(observer, id, card, tc, once, true, false, plus, duplicate, half);
    }

    //energized player - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "energizedfoeof", card)){
        int plus = 0;
        bool duplicate = false;
        bool half = false;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        return NEW TrplayerEnergized(observer, id, card, tc, once, false, true, plus, duplicate, half);
    }

    //experienced player - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "experiencedof", card)){
        int plus = 0;
        bool duplicate = false;
        bool half = false;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        return NEW TrplayerExperienced(observer, id, card, tc, once, true, false, plus, duplicate, half);
    }

    //experienced player - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "experiencedfoeof", card)){
        int plus = 0;
        bool duplicate = false;
        bool half = false;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        return NEW TrplayerExperienced(observer, id, card, tc, once, false, true, plus, duplicate, half);
    }

    //proliferated - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "proliferateof", card)){
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify an exception in order to avoid proliferation loop (eg. Tekuthal, Inquiry Dominus)
        if(exception)
            return NEW TrplayerProliferated(observer, id, card, tc, once, true, false, exception);
        else
            return NEW TrplayerProliferated(observer, id, card, tc, once, true, false);
    }

    //proliferated - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "proliferatefoeof", card)){
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify an exception in order to avoid proliferation loop (eg. Tekuthal, Inquiry Dominus)
        if(exception)
            return NEW TrplayerProliferated(observer, id, card, tc, once, false, true, exception);
        else
            return NEW TrplayerProliferated(observer, id, card, tc, once, false, true);
    }

    //ring temptations - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "ringtemptedof", card))
        return NEW TrplayerTempted(observer, id, card, tc, once, true, false);

    //ring temptations - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "ringtemptedfoeof", card))
        return NEW TrplayerTempted(observer, id, card, tc, once, false, true);

    //becomes monarch - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "becomesmonarchof", card))
        return NEW TrplayerMonarch(observer, id, card, tc, once, true, false);

    //becomes monarch - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "becomesmonarchfoeof", card))
        return NEW TrplayerMonarch(observer, id, card, tc, once, false, true);

    //takes the initiative - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "takeninitiativeof", card))
        return NEW TrplayerInitiative(observer, id, card, tc, once, true, false);

    //takes the initiative - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "takeninitiativefoeof", card))
        return NEW TrplayerInitiative(observer, id, card, tc, once, false, true);

    //clashed - controller of card / opponent of card controller; clashwonof: won the clash
    if (TargetChooser * tc = parseSimpleTC(s, "clashedof", card))
        return NEW TrPlayerClashed(observer, id, card, tc, once, true, false, false);
    if (TargetChooser * tc = parseSimpleTC(s, "clashedfoeof", card))
        return NEW TrPlayerClashed(observer, id, card, tc, once, false, true, false);
    if (TargetChooser * tc = parseSimpleTC(s, "clashwonof", card))
        return NEW TrPlayerClashed(observer, id, card, tc, once, true, false, true);

    //shuffled library - controller of card
    if (TargetChooser * tc = parseSimpleTC(s, "shuffledof", card))
        return NEW TrplayerShuffled(observer, id, card, tc, once, true, false, limitOnceATurn);

    //shuffled library - opponent of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "shuffledfoeof", card))
        return NEW TrplayerShuffled(observer, id, card, tc, once, false, true, limitOnceATurn);

    //drawn player - controller of card - dynamic version drawof(player) -> returns current controller even with exchange of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "drawof", card))
        return NEW TrcardDrawn(observer, id, card, tc, once, true, false, limitOnceATurn);

    //the card's controller had to draw from an empty library
    if (s.find("drewnothing") != string::npos)
        return NEW TrDrewNothing(observer, id, card, once);

    //drawn player - opponent of card controller - dynamic version drawfoeof(player) -> returns current opponent even with exchange of card controller
    if (TargetChooser * tc = parseSimpleTC(s, "drawfoeof", card))
        return NEW TrcardDrawn(observer, id, card, tc, once, false, true, limitOnceATurn);

    //Card card is drawn - static version - drawn(player) - any player; drawn(controller) - owner forever; drawn(opponent) - opponent forever
    if (TargetChooser * tc = parseSimpleTC(s, "drawn", card))
        return NEW TrcardDrawn(observer, id, card, tc,once);

    //An augment card was combined with this host (Unstable)
    if (TargetChooser * tc = parseSimpleTC(s, "augmented", card))
        return NEW TrCardAugmented(observer, id, card, tc, once);

    //Card is mutated
    if (TargetChooser * tc = parseSimpleTC(s, "mutated", card))
        return NEW TrCardMutated(observer, id, card, tc, once, limitOnceATurn);

    //an ability of a card has been activated - see TrCardActivated for the four forms
    if (TargetChooser * tc = parseSimpleTC(s, "activatedany", card))
        return NEW TrCardActivated(observer, id, card, tc, TrCardActivated::ANY, once, limitOnceATurn);
    if (TargetChooser * tc = parseSimpleTC(s, "activatedloyalty", card))
        return NEW TrCardActivated(observer, id, card, tc, TrCardActivated::LOYALTY, once, limitOnceATurn);
    if (TargetChooser * tc = parseSimpleTC(s, "activatedpowerup", card))
        return NEW TrCardActivated(observer, id, card, tc, TrCardActivated::POWERUP, once, limitOnceATurn);
    if (TargetChooser * tc = parseSimpleTC(s, "activatednotap", card))
        return NEW TrCardActivated(observer, id, card, tc, TrCardActivated::NOTAP, once, limitOnceATurn);
    if (TargetChooser * tc = parseSimpleTC(s, "activated", card))
        return NEW TrCardActivated(observer, id, card, tc, TrCardActivated::NONMANA, once, limitOnceATurn);

    //boast has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "boasted", card))
        return NEW TrCardBoasted(observer, id, card, tc, once, limitOnceATurn);

    //a battle card has been defeated
    if (TargetChooser * tc = parseSimpleTC(s, "defeated", card))
        return NEW TrCardDefeated(observer, id, card, tc, once, limitOnceATurn);

    //Surveil has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "surveiled", card))
        return NEW TrCardSurveiled(observer, id, card, tc, once, limitOnceATurn);

    //Foretell has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "foretold", card))
        return NEW TrCardForetold(observer, id, card, tc, once, limitOnceATurn);

    //Train has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "trained", card))
        return NEW TrCardTrained(observer, id, card, tc, once, limitOnceATurn);

    //Scry has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "scryed", card))
        return NEW TrCardScryed(observer, id, card, tc, once, limitOnceATurn);

    //A spell was countered (not when it only fizzles for illegal targets: that is not "countered")
    if (TargetChooser * tc = parseSimpleTC(s, "countered", card))
        return NEW TrCardCountered(observer, id, card, tc, once, limitOnceATurn);

    //Ninjutsu has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "ninjutsued", card))
        return NEW TrCardNinja(observer, id, card, tc, once, limitOnceATurn);

    //Explores has been performed from a card. The land variants read the revealed card (Nicanzil).
    if (TargetChooser * tc = parseSimpleTC(s, "exploredland", card))
        return NEW TrCardExplored(observer, id, card, tc, once, limitOnceATurn, 1);
    if (TargetChooser * tc = parseSimpleTC(s, "explorednonland", card))
        return NEW TrCardExplored(observer, id, card, tc, once, limitOnceATurn, 2);
    if (TargetChooser * tc = parseSimpleTC(s, "explored", card))
        return NEW TrCardExplored(observer, id, card, tc, once, limitOnceATurn);

    //A Ring bearer has been chosen
    if (TargetChooser * tc = parseSimpleTC(s, "bearerchosen", card))
        return NEW TrCardBearerChosen(observer, id, card, tc, once, limitOnceATurn, false);

    //A different Ring bearer has been chosen
    if (TargetChooser * tc = parseSimpleTC(s, "bearernewchosen", card))
        return NEW TrCardBearerChosen(observer, id, card, tc, once, limitOnceATurn, true);

    //Dungeon has been completer from a card
    if (TargetChooser * tc = parseSimpleTC(s, "dungeoncompleted", card)){
        int totaldng = 0;
        vector<string>res = parseBetween(s, "total(",")");
        if(res.size()){
            totaldng = atoi(res[1].c_str());
        }
        string playerName = "";
        vector<string>from = parseBetween(s, "from(",")");
        if(from.size() && from[1] == "opponent"){
            playerName = card->controller()->opponent()->getDisplayName();
        } else if(from.size() && from[1] == "controller"){
            playerName = card->controller()->getDisplayName();
        }
        return NEW TrCardDungeonCompleted(observer, id, card, tc, once, limitOnceATurn, totaldng, playerName);
    }

    //A Room has been fully unlocked (Duskmourn Rooms)
    if (TargetChooser * tc = parseSimpleTC(s, "roomfullyunlocked", card)){
        string playerName = "";
        vector<string>from = parseBetween(s, "from(",")");
        if(from.size() && from[1] == "opponent"){
            playerName = card->controller()->opponent()->getDisplayName();
        } else if(from.size() && from[1] == "controller"){
            playerName = card->controller()->getDisplayName();
        }
        return NEW TrCardRoomFullyUnlocked(observer, id, card, tc, once, limitOnceATurn, playerName);
    }

    //Roll die has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "dierolled", card)){
        int rollresult = 0;
        vector<string>res = parseBetween(s, "result(",")");
        if(res.size()){
            if(res[1] == "max"){
                rollresult = -1;
            } else {
                rollresult = atoi(res[1].c_str());
            }
        }
        string playerName = "";
        vector<string>from = parseBetween(s, "from(",")");
        if(from.size() && from[1] == "opponent"){
            playerName = card->controller()->opponent()->getDisplayName();
        } else if(from.size() && from[1] == "controller"){
            playerName = card->controller()->getDisplayName();
        } 
        return NEW TrCardRolledDie(observer, id, card, tc, once, limitOnceATurn, rollresult, playerName);
    }

    //Fip coin has been performed from a card
    if (TargetChooser * tc = parseSimpleTC(s, "coinflipped", card)){
        int flipresult = -1;
        vector<string>res = parseBetween(s, "result(",")");
        if(res.size() && res[1] == "head"){
            flipresult = 0;
        } else if(res.size() && (res[1] == "tails" || res[1] == "tail")){
            flipresult = 1;
        } else if(res.size() && res[1] == "won"){
            flipresult = 2;
        } else if(res.size() && res[1] == "lost"){
            flipresult = 3;
        }
        string playerName = "";
        vector<string>from = parseBetween(s, "from(",")");
        if(from.size() && from[1] == "opponent"){
            playerName = card->controller()->opponent()->getDisplayName();
        } else if(from.size() && from[1] == "controller"){
            playerName = card->controller()->getDisplayName();
        }
        return NEW TrCardFlippedCoin(observer, id, card, tc, once, limitOnceATurn, flipresult, playerName);
    }

    //Token has been created
    if (TargetChooser * tc = parseSimpleTC(s, "tokencreated", card))
    {
        TrTokenCreated * trigger = NEW TrTokenCreated(observer, id, card, tc, once, limitOnceATurn);
        trigger->oneOrMore = (s.find("oneormore") != string::npos);
        return trigger;
    }

    //Card is sacrificed
    if (TargetChooser * tc = parseSimpleTC(s, "sacrificed", card))
        return NEW TrCardSacrificed(observer, id, card, tc, once, limitOnceATurn);

    //Card is exploited
    if (TargetChooser * tc = parseSimpleTC(s, "exploited", card))
        return NEW TrCardExploited(observer, id, card, tc, once, limitOnceATurn);

    //Card is Discarded
    if (TargetChooser * tc = parseSimpleTC(s, "discarded", card))
    {
        TrCardDiscarded * trigger = NEW TrCardDiscarded(observer, id, card, tc, once, limitOnceATurn);
        trigger->oneOrMore = (s.find("oneormore") != string::npos);
        return trigger;
    }

    //Card is cycled
    if (TargetChooser * tc = parseSimpleTC(s, "cycled", card))
        return NEW TrCardDiscarded(observer, id, card, tc, once, limitOnceATurn, true);

    //Card Damaging non combat current controller
    if (TargetChooser * tc = parseSimpleTC(s, "noncombatdamageof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 2, false, false, once, true, false);
    }

    //Card Damaging non combat current opponent
    if (TargetChooser * tc = parseSimpleTC(s, "noncombatdamagefoeof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 2, false, false, once, false, true);
    }

    //Card Damaging non combat static
    if (TargetChooser * tc = parseSimpleTC(s, "noncombatdamaged", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 2, once);
    }

    //Card Damaging combat current controller
    if (TargetChooser * tc = parseSimpleTC(s, "combatdamageof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 1, sourceUntapped, limitOnceATurn, once, true, false);
    }

    //Card Damaging combat current opponent
    if (TargetChooser * tc = parseSimpleTC(s, "combatdamagefoeof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 1, sourceUntapped, limitOnceATurn, once, false, true);
    }

    //Card Damaging combat static
    if (TargetChooser * tc = parseSimpleTC(s, "combatdamaged", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 1, sourceUntapped, limitOnceATurn, once);
    }

    //Card Damaging current controller
    if (TargetChooser * tc = parseSimpleTC(s, "damageof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 0, sourceUntapped, limitOnceATurn, once, true, false);
    }

    //Card Damaging current opponent
    if (TargetChooser * tc = parseSimpleTC(s, "damagefoeof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrDamaged(observer, id, card, tc, fromTc, 0, sourceUntapped, limitOnceATurn, once, false, true);
    }

    //Card Damaging static
    if (TargetChooser * tc = parseSimpleTC(s, "damaged", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TrDamaged * damaged = NEW TrDamaged(observer, id, card, tc, fromTc, 0, sourceUntapped, limitOnceATurn, once);
        damaged->together = !fromTc && (s.find("damaged(this)") != string::npos || s.find("damaged(mytgt)") != string::npos);
        return damaged;
    }

    //Lifed current controller
    if (TargetChooser * tc = parseSimpleTC(s, "lifeof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a life gain/loss card exception in order to avoid life gain loop.
        if(exception)
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 0, sourceUntapped, once, true, false, limitOnceATurn, exception);
        else
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 0, sourceUntapped, once, true, false, limitOnceATurn);
    }

    //Lifed current opponent
    if (TargetChooser * tc = parseSimpleTC(s, "lifefoeof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a life gain/loss card exception in order to avoid life gain loop.
        if(exception)
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 0, sourceUntapped,once, false, true, limitOnceATurn, exception); 
        else
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 0, sourceUntapped,once, false, true, limitOnceATurn);
    }

    //Lifed static
    if (TargetChooser * tc = parseSimpleTC(s, "lifed", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a life gain/loss card exception in order to avoid life gain loop.
        if(exception)
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 0, sourceUntapped, once, false, false, limitOnceATurn, exception);
        else
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 0, sourceUntapped, once, false, false, limitOnceATurn);
    }

    //Life Loss current player
    if (TargetChooser * tc = parseSimpleTC(s, "lifelostof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a life gain/loss card exception in order to avoid life gain loop.
        if(exception)
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 1, sourceUntapped, once, true, false, limitOnceATurn, exception);
        else
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 1, sourceUntapped, once, true, false, limitOnceATurn);
    }

    //Life Loss current opponent
    if (TargetChooser * tc = parseSimpleTC(s, "lifelostfoeof", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a life gain/loss card exception in order to avoid life gain loop.
        if(exception)
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 1, sourceUntapped, once, false, true, limitOnceATurn,exception);
        else
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 1, sourceUntapped, once, false, true, limitOnceATurn);
    }

    //Life Loss static
    if (TargetChooser * tc = parseSimpleTC(s, "lifeloss", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a life gain/loss card exception in order to avoid life gain loop.
        if(exception)
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 1, sourceUntapped, once, false, false, limitOnceATurn, exception);
        else
            return NEW TrLifeGained(observer, id, card, tc, fromTc, 1, sourceUntapped, once, false, false, limitOnceATurn);
    }

    //Card Damaged and killed by a creature this turn
    if (TargetChooser * tc = parseSimpleTC(s, "vampired", card))
    {
        TargetChooser *fromTc = parseSimpleTC(s, "from", card);
        return NEW TrVampired(observer, id, card, tc, fromTc, once, limitOnceATurn);
    }

    //when you commit a crime
    if (s.find("opponentcommittedcrime") != string::npos)
        return NEW TrCommittedCrime(observer, id, card, once, limitOnceATurn, TrCommittedCrime::OPPONENT);
    if (s.find("anycommittedcrime") != string::npos)
        return NEW TrCommittedCrime(observer, id, card, once, limitOnceATurn, TrCommittedCrime::ANY);
    if (s.find("committedcrime") != string::npos)
        return NEW TrCommittedCrime(observer, id, card, once, limitOnceATurn);

    //when card becomes the target of a spell or ability
    if (TargetChooser * tc = parseSimpleTC(s, "targeted", card))
    {
        const bool beforeCost = s.find(" beforecost") != string::npos;
        string from = s;
        if (!beforeCost) //the spell has left the zone it is cast from, it is on the stack (heroic)
        {
            from = cReplaceString(from, "mycastingzone", "mycastingzone,mystack");
            from = cReplaceString(from, "opponentcastingzone", "opponentcastingzone,opponentstack");
        }
        TargetChooser *fromTc = parseSimpleTC(from, "from", card);
        TrTargeted * targeted = NEW TrTargeted(observer, id, card, tc, fromTc, 0, once, limitOnceATurn);
        targeted->beforeCost = beforeCost;
        const size_t fromAt = s.find("from(");
        targeted->castOnly = !beforeCost && fromAt != string::npos && s.find("castingzone", fromAt) != string::npos;
        return targeted;
    }

    if (s.find("totalcounteradded(") != string::npos)
    {
        vector<string>splitCounter = parseBetween(s,"totalcounteradded(",")");
        Counter * counter = NULL;
        bool nocost = false;
        bool duplicate = false;
        bool half = false;
        int plus = 0;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        if(s.find("(any)") == string::npos)
            counter = parseCounter(splitCounter[1],card,NULL);
        if(s.find("nocost") != string::npos)
            nocost = true;
        TargetChooser * tc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a counter add/remove exception in order to avoid counter loop.
        TrTotalCounter * trigger = exception
            ? NEW TrTotalCounter(observer, id, card, counter, tc, 1, once, duplicate, half, plus, nocost, limitOnceATurn, exception)
            : NEW TrTotalCounter(observer, id, card, counter, tc, 1, once, duplicate, half, plus, nocost, limitOnceATurn);
        trigger->onlycost = (s.find("onlycost") != string::npos);
        return trigger;
    }

    if (s.find("totalcounterremoved(") != string::npos)
    {
        vector<string>splitCounter = parseBetween(s,"totalcounterremoved(",")");
        Counter * counter = NULL;
        bool nocost = false;
        bool duplicate = false;
        bool half = false;
        int plus = 0;
        if(s.find("plus(1)") != string::npos)
            plus = 1;
        else if(s.find("plus(2)") != string::npos)
            plus = 2;
        else if(s.find("plus(3)") != string::npos)
            plus = 3;
        else if(s.find("plus(4)") != string::npos)
            plus = 4;
        else if(s.find("plus(5)") != string::npos)
            plus = 5;
        else if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        else if(s.find("half(all)") != string::npos)
            half = true;
        if(s.find("(any)") == string::npos)
            counter = parseCounter(splitCounter[1],card,NULL);
        if(s.find("nocost") != string::npos)
            nocost = true;
        TargetChooser * tc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a counter add/remove exception in order to avoid counter loop.
        TrTotalCounter * trigger = exception
            ? NEW TrTotalCounter(observer, id, card, counter, tc, 0, once, duplicate, half, plus, nocost, limitOnceATurn, exception)
            : NEW TrTotalCounter(observer, id, card, counter, tc, 0, once, duplicate, half, plus, nocost, limitOnceATurn);
        trigger->onlycost = (s.find("onlycost") != string::npos);
        return trigger;
    }

    if (s.find("counteradded(") != string::npos)
    {
        vector<string>splitCounter = parseBetween(s,"counteradded(",")");
        Counter * counter = NULL;
        bool duplicate = false;
        if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        if(s.find("(any)") == string::npos)
            counter = parseCounter(splitCounter[1],card,NULL);
        TargetChooser * tc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a counter add/remove exception in order to avoid counter loop.
        if(exception)
            return NEW TrCounter(observer, id, card, counter, tc, 1, once, duplicate, limitOnceATurn, exception);
        else
            return NEW TrCounter(observer, id, card, counter, tc, 1, once, duplicate, limitOnceATurn);
    }

    if (s.find("counterremoved(") != string::npos)
    {
        vector<string>splitCounter = parseBetween(s,"counterremoved(",")");
        Counter * counter = NULL;
        bool duplicate = false;
        if(s.find("duplicate(all)") != string::npos)
            duplicate = true;
        if(s.find("(any)") == string::npos)
            counter = parseCounter(splitCounter[1],card,NULL);
        TargetChooser * tc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a counter add/remove exception in order to avoid counter loop.
        if(exception)
            return NEW TrCounter(observer, id, card, counter, tc, 0, once, duplicate, limitOnceATurn, exception);
        else
            return NEW TrCounter(observer, id, card, counter, tc, 0, once, duplicate, limitOnceATurn);
    }

    if (s.find("countermod(") != string::npos)
    {
        vector<string>splitCounter = parseBetween(s,"countermod(",")");
        Counter * counter = NULL;
        if(s.find("(any)") == string::npos)
            counter = parseCounter(splitCounter[1],card,NULL);
        TargetChooser * tc = parseSimpleTC(s, "from", card);
        TargetChooser *exception = parseSimpleTC(s, "except", card); // Added a new keyword except to specify a counter add/remove exception in order to avoid counter loop.
        if(exception)
            return NEW TrCounter(observer, id, card, counter, tc, 2, once, false, limitOnceATurn, exception);
        else
            return NEW TrCounter(observer, id, card, counter, tc, 2, once, false, limitOnceATurn);
    }

    int who = 0;
    if (s.find(" my") != string::npos)
        who = 1;
    if (s.find(" opponent") != string::npos)
        who = -1;
    if (s.find(" targetcontroller") != string::npos)
        who = -2;
    if (s.find(" targetedplayer") != string::npos)
        who = -3;

    //Next Time...
    found = s.find("next");
    if (found != string::npos)
    {
        for (int i = 0; i < NB_MTG_PHASES; i++)
        {
            found = s.find(Constants::MTGPhaseCodeNames[i]);
            if (found != string::npos)
            {
                TriggerNextPhase * nextTime = NEW TriggerNextPhase(observer, id, card, target, i, who, sourceUntapped, once);
                nextTime->returns = wholeLine.find("previousbattlefield") != string::npos || wholeLine.find("ownerbattlefield") != string::npos;
                return nextTime;
            }
        }
    }

    //Each Time...
    found = s.find("each");
    if (found != string::npos)
    {
        for (int i = 0; i < NB_MTG_PHASES; i++)
        {
            found = s.find(Constants::MTGPhaseCodeNames[i]);
            if (found != string::npos)
            {
                return NEW TriggerAtPhase(observer, id, card, target, i, who, sourceUntapped, sourceTap, lifelost, lifeamount, once);
            }
        }
    }

    //rebound trigger controller upkeep...
    found = s.find("rebounded");
    if (found != string::npos)
    {
        return NEW TriggerRebound(observer, id, card, target, 2, 1, sourceUntapped, once);
    }

    return NULL;
}

// When abilities encapsulate each other, gets the deepest one (it is the one likely to have the most relevant information)
MTGAbility * AbilityFactory::getCoreAbility(MTGAbility * a)
{
    if(AForeach * fea = dynamic_cast<AForeach*>(a))
        return getCoreAbility(fea->ability);
        
    if( AAsLongAs * aea = dynamic_cast<AAsLongAs*>(a))
        return getCoreAbility(aea->ability);
        
    if (GenericTargetAbility * gta = dynamic_cast<GenericTargetAbility*> (a))
        return getCoreAbility(gta->ability);

    if (GenericActivatedAbility * gaa = dynamic_cast<GenericActivatedAbility*> (a))
        return getCoreAbility(gaa->ability);

    if (MultiAbility * abi = dynamic_cast<MultiAbility*>(a))
        return getCoreAbility(abi->abilities[0]);

    if (NestedAbility * na = dynamic_cast<NestedAbility*> (a))
    {
        if(na->ability)
            //only atempt to return a nestedability if it contains a valid ability. example where this causes a bug otherwise. AEquip is considered nested, but contains no ability.
            return getCoreAbility(na->ability);
    }
    
    if (MenuAbility * ma = dynamic_cast<MenuAbility*>(a))
        return getCoreAbility(ma->abilities[0]);

    return a;
}

namespace
{
    //Where the list of "transforms((" ends that begins at start: at the "))" that closes it, not at one inside, as in "tap(noevent))!"
    size_t endOfTransforms(const string& s, size_t start)
    {
        int depth = 0;
        for (size_t i = start; i < s.size(); ++i)
        {
            if (s[i] == '(')
                ++depth;
            else if (s[i] == ')' && --depth < 0)
            {
                if (i + 1 < s.size() && s[i + 1] == ')')
                    return i;
                break;
            }
        }
        //a bracket is missing on the card: the first "))" that is not of a transforms inside
        size_t end = s.find("))", start);
        for (size_t at = s.find("transforms((", start); at != string::npos && end != string::npos && at < end; at = s.find("transforms((", at + 12))
            end = s.find("))", end + 2);
        return end;
    }

    void putBack(string& s, const vector<string>& inner, size_t& next)
    {
        for (size_t at = s.find("transforms(())"); at != string::npos && next < inner.size(); at = s.find("transforms(())", at))
        {
            s.insert(at + 12, inner[next]);
            at += 12 + inner[next++].size();
        }
    }
}

//Parses a string and returns the corresponding MTGAbility object
//Returns NULL if parsing failed
//Beware, Spell CAN be null when the function is called by the AI trying to analyze the effects of a given card
MTGAbility * AbilityFactory::parseCoin(string s, int id, MTGCardInstance * card, MTGCardInstance * target)
{
    vector<string> splitFlipCoin = parseBetween(s, "flipacoin ", " flipend");
    if (splitFlipCoin.empty())
        return NULL;
    string a1 = splitFlipCoin[1];
    int userchoice = 0;
    if (a1[0] >= 48 && a1[0] <= 57)
    {
        userchoice = (a1[0] - 48);
        a1 = a1.substr(2);
    }
    MTGAbility * a = NEW GenericFlipACoin(observer, id, card, target, a1, NULL, userchoice);
    a->oneShot = 1;
    a->canBeInterrupted = false;
    return a;
}

MTGAbility * AbilityFactory::parseMagicLine(string s, int id, Spell * spell, MTGCardInstance *card, bool activated, bool forceUEOT,
                                            MTGGameZone * dest)
{
    size_t found;
    bool asAlternate = false;
    trim(s);
    //"{cost}:effect anyplayer" - "Any player may activate this ability" (Oona's Prowler, Land's
    //Edge). Taken out before anything else reads the line: "player" is a keyword elsewhere.
    bool anyPlayerActivation = false;
    {
        size_t anyPos = s.find(" anyplayer");
        size_t costEnd = s.find("}:");
        if (anyPos != string::npos && costEnd != string::npos && costEnd < anyPos)
        {
            s.erase(anyPos, 10);
            anyPlayerActivation = true;
        }
    }
    //TODO This block redundant with calling function
    if (!card && spell)
        card = spell->source;
    if (!card)
        return NULL;
    MTGCardInstance * target = card->target;
    if (!target)
        target = card;
    //clash with an opponent (CR 701.30): "clash [repeat] winability ... winabilityend loseability
    //... loseabilityend clashend" - see AAClash. Claimed before anything else reads the line: the
    //ability$!, dynamicability<! and pay( parsers below take their keyword from anywhere in it,
    //so they ate the win branch (Pulling Teeth discarded nothing; Weed Strangle gained life on a
    //loss). A trigger or "may" reaches here again with the text after its own prefix.
    if (s.find("clash ") == 0 && s.find(" clashend") != string::npos)
    {
        string branches = s.substr(6, s.rfind(" clashend") - 6);
        bool repeat = branches.find("repeat ") == 0;
        if (repeat)
            branches = branches.substr(7);
        MTGAbility * a = NEW AAClash(observer, id, card, target, branches, repeat);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //pay and castcard?
    if(s.find("castcard(restricted") != string::npos && (s.find("pay(") != string::npos || s.find("pay[[") != string::npos))
        asAlternate = true;
    //abilitycost(kind,amount,cards)
    if (StartsWith(s, "abilitycost("))
    {
        const size_t end = s.rfind(")");
        vector<string> parts = split(s.substr(12, end - 12), ',');
        if (end == string::npos || parts.size() < 3)
            return NULL;
        string cards = parts[2]; //the cards may have commas of their own
        for (size_t i = 3; i < parts.size(); ++i)
            cards += "," + parts[i];
        return NEW AAbilityCost(observer, id, card, parts[0], atoi(parts[1].c_str()), cards);
    }
    if (StartsWith(s, "redirectdamagetothis"))
        return NEW ARedirectDamage(observer, id, card);
    //flipacoin winability A winabilityend loseability B loseabilityend flipend: A and B may have an all(..) or && of their own (Wirefly Hive)
    if (StartsWith(s, "flipacoin ") && s.size() > 8 && s.find(" flipend") == s.size() - 8)
        return parseCoin(s, id, card, target);
    if (StartsWith(s, "redirectplayerdamage")) //"All damage that would be dealt to you is dealt to this creature (enchanted, equipped creature) instead"
        return NEW ARedirectDamage(observer, id, card, true);
    if (StartsWith(s, "counterability(") && s.find("&&") == string::npos)
    {
        MTGAbility * a = NEW AACounterAbilities(observer, id, card, s.find("(all)") != string::npos);
        a->oneShot = 1;
        return a;
    }
    //X thenonce Y: Y happens one time after X, however many targets X had. X whenprevented Y: Y for each damage that X prevents
    const string lastParts[] = { " thenonce ", " whenprevented " };
    for (int part = 0; part < 2; ++part)
    {
        const size_t cut = s.rfind(lastParts[part]);
        if (cut == string::npos || s[0] == '@')
            continue; //the part after the trigger comes here again
        const string tail = s.substr(cut);
        if (tail.find("!$") != string::npos || tail.find("))") != string::npos || tail.find(")!") != string::npos)
            continue; //it belongs to an ability inside this one
        MTGAbility * main = parseMagicLine(s.substr(0, cut), id, spell, card, activated, forceUEOT, dest);
        MTGAbility * then = main ? parseMagicLine(s.substr(cut + lastParts[part].size()), id, spell, card, true) : NULL;
        MTGAbility * holder = main;
        if (MayAbility * may = dynamic_cast<MayAbility *>(main))
            holder = may->ability;
        GenericTargetAbility * withTargets = part ? NULL : dynamic_cast<GenericTargetAbility *>(holder);
        APreventDamageTypes * prevents = part ? dynamic_cast<APreventDamageTypes *>(holder) : NULL;
        if (part)
            if (APreventDamageTypesUEOT * thisTurn = dynamic_cast<APreventDamageTypesUEOT *>(holder))
                prevents = thisTurn->ability;
        if (withTargets && then)
        {
            withTargets->after = then;
            if (dynamic_cast<InstantAbility *>(withTargets->ability))
                withTargets->ability->oneShot = true; //at once: added to the game it would come after "then"
        }
        else if (prevents && then)
            prevents->whenPrevented = then;
        else
        {
            DebugTrace("ABILITYFACTORY Error parsing: " << s);
            SAFE_DELETE(then);
            SAFE_DELETE(main);
        }
        return main;
    }
    //MTG Specific rules
    //adds the bonus credit system
    found = s.find("bonusrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGEventBonus(observer, -1));
        return NULL;
    }
    //putinplay/cast rule.. this is a parent rule and is required for all cost related rules.
    found = s.find("putinplayrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGPutInPlayRule(observer, -1));
        return NULL;
    }
    //rule for kicker handling
    found = s.find("kickerrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGKickerRule(observer, -1));
        return NULL;
    }
    //alternative cost types rule, this is a parent rule and is required for all cost related rules.
    found = s.find("alternativecostrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGAlternativeCostRule(observer, -1));
        return NULL;
    }
    //alternative cost type buyback
    found = s.find("buybackrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGBuyBackRule(observer, -1));
        return NULL;
    }
    //alternative cost type flashback
    found = s.find("flashbackrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGFlashBackRule(observer, -1));
        observer->addObserver(NEW MTGTempFlashBackRule(observer, -1));
        observer->addObserver(NEW MTGTempHarmonizeRule(observer, -1));
        return NULL;
    }
    //alternative cost type bestow
    found = s.find("bestowrule");
    if (found != string::npos)
    {
        observer->addObserver(NEW MTGBestowRule(observer, -1));
        return NULL;
    }
    //alternative cost type retrace
    found = s.find("retracerule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGRetraceRule(observer, -1));
        return NULL;
    }
    //alternative cost type suspend
    found = s.find("suspendrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGSuspendRule(observer, -1));
        return NULL;
    }
    //alternative cost type morph
    found = s.find("morphrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGMorphCostRule(observer, -1));
        return NULL;
    }
    found = s.find("payzerorule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGPayZeroRule(observer, -1));
        return NULL;
    }
    found = s.find("overloadrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGOverloadRule(observer, -1));
        return NULL;
    }
    //this rule handles attacking ability during attacker phase
    found = s.find("attackrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGAttackRule(observer, -1));
        return NULL;
    }
    //this rule handles attacking cost ability during attacker phase
    found = s.find("attackcostrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGAttackCostRule(observer, -1));
        return NULL;
    }
    //this rule handles blocking ability during blocker phase
    found = s.find("blockrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGBlockRule(observer, -1));
        return NULL;
    }
    //this rule handles blocking cost ability during blocker phase
    found = s.find("blockcostrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGBlockCostRule(observer, -1));
        return NULL;
    }
    //this rule handles cards that have soulbond
    found = s.find("soulbondrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGSoulbondRule(observer, -1));
        return NULL;
    }
    //this rule handles cards that have dredge
    found = s.find("dredgerule");
    if(found != string::npos)
    {
        observer->replacementEffects->add(NEW MTGDredgeRule(observer, -1));
        return NULL;
    }
    //this rule handles combat related triggers. note, combat related triggered abilities will not work without it.
    found = s.find("combattriggerrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGCombatTriggersRule(observer, -1));
        return NULL;
    }
    //this handles the legend rule
    found = s.find("legendrule");
    if(found != string::npos && s.find("legendruleremove") == string::npos) //that one is a keyword of cards
    {
        //observer->addObserver(NEW MTGLegendRule(observer, -1));
        observer->addObserver(NEW MTGNewLegend(observer, -1));
        return NULL;
    }
    //this handles the planeswalker named legend rule which is dramatically different from above.
    found = s.find("planeswalkerrule");
    if(found != string::npos)
    {
        //observer->addObserver(NEW MTGPlaneWalkerRule(observer, -1));
        observer->addObserver(NEW MTGNewPlaneswalker(observer, -1));
        return NULL;
    }
    found = s.find("planeswalkerdamage");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGPlaneswalkerDamage(observer, -1));
        return NULL;
    }
    found = s.find("planeswalkerattack");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGPlaneswalkerAttackRule(observer, -1));
        return NULL;
    }
    
        //this handles the clean up of tokens !!MUST BE ADDED BEFORE PERSIST RULE!!
    found = s.find("tokencleanuprule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGTokensCleanup(observer, -1));
        return NULL;
    }
        //this handles the returning of cards with persist to the battlefield.
    found = s.find("persistrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGPersistRule(observer, -1));
        return NULL;
    }
    //this handles the vectors of cards which attacked and were attacked and later died during that turn.
    found = s.find("vampirerule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGVampireRule(observer, -1));
        return NULL;
    }
    //this handles the removel of cards which were unearthed.
    found = s.find("unearthrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGUnearthRule(observer, -1));
        return NULL;
    }
    //this handles lifelink ability rules.
    found = s.find("lifelinkrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGLifelinkRule(observer, -1));
        return NULL;
    }
    //this handles death touch ability rule.
    found = s.find("deathtouchrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW MTGDeathtouchRule(observer, -1));
        return NULL;
    }

    if (StartsWith(s, "chooseacolor ") || StartsWith(s, "chooseatype ") || StartsWith(s, "chooseaname"))
    {
        if (storedAbilityString.size() && StartsWith(s, "chooseaname"))
        {
            bool chooseoppo = false;
            vector<string> splitChoose = parseBetween(s, "chooseaname ", " chooseend", false);
            if(!splitChoose.size()){
                splitChoose = parseBetween(s, "chooseanameopp ", " chooseend", false);
                chooseoppo = true;
            }
            if (splitChoose.size())
            {
                if(!chooseoppo)
                    s = "chooseaname ";
                else
                    s = "chooseanameopp ";

                s.append(storedAbilityString);
                s.append(" ");
                if(splitChoose[2].empty())
                    s.append(splitChoose[1]);
                else
                    s.append(splitChoose[2]);
            }
        }
        MTGAbility * choose = parseChooseActionAbility(s, card, spell, target, 0, id);
        choose = NEW GenericActivatedAbility(observer, "", "", id, card, choose, NULL);
        MayAbility * mainAbility = NEW MayAbility(observer, id, choose, card, true);
        return mainAbility;
    }

    //need to remove the section inside the transforms ability from the string before parsing
    //TODO: store string values of "&&" so we can remove the classes added just to add support
    //the current parser finds other abilities inside what should be nested abilities, and converts them into
    //actual abilities, this is a limitation.
    string unchangedS = "";
    unchangedS.append(s);

    //Reveal:x remove the core so we dont build them prematurely
    vector<string>transPayfound = parseBetween(s, "newability[pay(", " ");
    vector<string>transfound = parseBetween(s,"newability[reveal:"," ");//if we are using reveal inside a newability, let transforms remove the string instead.    
    vector<string>abilfound = parseBetween(s, "ability$!name(reveal) reveal:", " ");
    if(!abilfound.size())
        abilfound = parseBetween(s, "ability$!reveal:", " ");//see above. this allows us to nest reveals inside these 2 other master classes. while also allowing us to nest them inside reveals.
    
    found = s.find("pay(");
    if (found != string::npos && storedPayString.empty() && !transPayfound.size())
    {
        size_t pos1 = s.find("transforms(("); // Try to handle pay ability inside ability$! or transforms keywords.
        size_t pos2 = s.find("ability$!");
        if(pos2 == string::npos)
            pos2 = s.find("winability"); // Try to handle pay ability inside winability or loseability keywords.
        if(pos2 == string::npos)
            pos2 = s.find("loseability");
        vector<string> splitMayPaystr = parseBetween(s, "pay(", ")", true);
        if((pos1 == string::npos && pos2 == string::npos) || (pos2 != string::npos && pos1 != string::npos && found < pos1 && found < pos2) || 
            (pos2 == string::npos && pos1 != string::npos && found < pos1) || (pos1 == string::npos && pos2 != string::npos && found < pos2)){
            if (splitMayPaystr.size()){
                storedPayString.append(splitMayPaystr[2]);
                s = splitMayPaystr[0];
                s.append("pay(");
                s.append(splitMayPaystr[1]);
                s.append(")");
            } 
        } else 
              storedPayString.clear();
    }

    bool chooseoppo = false;
    vector<string> splitChoose = parseBetween(s, "chooseaname ", " chooseend", false);
    if(!splitChoose.size()){
        splitChoose = parseBetween(s, "chooseanameopp ", " chooseend", false);
        chooseoppo = true;
    }
    if (splitChoose.size() && storedAbilityString.empty())
    {
        storedAbilityString = splitChoose[1];
        size_t pos1 = s.find("transforms(("); // Try to handle chooseaname ability inside ability$! or transforms keywords.
        size_t pos2 = s.find("ability$!");
        if(pos2 == string::npos)
            pos2 = s.find("winability"); // Try to handle chooseaname ability inside winability or loseability keywords.
        if(pos2 == string::npos)
            pos2 = s.find("loseability");
        size_t pos3 = s.find(splitChoose[1]);
        if((pos1 == string::npos && pos2 == string::npos) || (pos2 != string::npos && pos1 != string::npos && pos3 <= pos1 && pos3 <= pos2) || 
            (pos2 == string::npos && pos1 != string::npos && pos3 <= pos1) || (pos1 == string::npos && pos2 != string::npos && pos3 <= pos2)){
            s = splitChoose[0];
            if(!chooseoppo)
                s.append("chooseaname ");
            else
                s.append("chooseanameopp ");
            s.append(splitChoose[2]);
        } else 
            storedAbilityString.clear();
    }

    vector<string> splitGrant = parseBetween(s, "grant ", " grantend", false);
    if (splitGrant.size() && storedAbilityString.empty())
    {
        storedAbilityString = splitGrant[1];
        size_t pos1 = s.find("transforms(("); // Try to handle grant ability inside ability$! or transforms keywords.
        size_t pos2 = s.find("ability$!");
        if(pos2 == string::npos)
            pos2 = s.find("winability"); // Try to handle grant ability inside winability or loseability keywords.
        if(pos2 == string::npos)
            pos2 = s.find("loseability");
        size_t pos3 = s.find(splitGrant[1]);
        if((pos1 == string::npos && pos2 == string::npos) || (pos2 != string::npos && pos1 != string::npos && pos3 <= pos1 && pos3 <= pos2) || 
            (pos2 == string::npos && pos1 != string::npos && pos3 <= pos1) || (pos1 == string::npos && pos2 != string::npos && pos3 <= pos2)){
            s = splitGrant[0];
            s.append("grant ");
            s.append(splitGrant[2]);
        } else 
            storedAbilityString.clear();
    }

    vector<string> splitRevealx = parseBetween(s, "reveal:", " revealend", false);
    if (!abilfound.size() && !transfound.size() && splitRevealx.size() && storedAbilityString.empty())
    {
        storedAbilityString = splitRevealx[1];
        size_t pos1 = s.find("transforms(("); // Try to handle reveal ability inside ability$! or transforms keywords.
        size_t pos2 = s.find("ability$!");
        if(pos2 == string::npos)
            pos2 = s.find("winability"); // Try to handle reveal ability inside winability or loseability keywords.
        if(pos2 == string::npos)
            pos2 = s.find("loseability");
        size_t pos3 = s.find(splitRevealx[1]);
        if((pos1 == string::npos && pos2 == string::npos) || (pos2 != string::npos && pos1 != string::npos && pos3 <= pos1 && pos3 <= pos2) || 
            (pos2 == string::npos && pos1 != string::npos && pos3 <= pos1) || (pos1 == string::npos && pos2 != string::npos && pos3 <= pos2)){
            s = splitRevealx[0];
            s.append("reveal: ");
            s.append(splitRevealx[2]);
        } else 
            storedAbilityString.clear();
    }

    vector<string> splitScryx = parseBetween(s, "scry:", " scryend", false);
    //what is paid for is read later, as a whole (Eyes of the Watcher: its scry was empty, and the window could never be closed)
    const bool scryIsPaid = splitScryx.size() && splitScryx[0].find("pay[[") != string::npos;
    if (splitScryx.size() && storedAbilityString.empty() && !scryIsPaid)
    {
        storedAbilityString = splitScryx[1];
        size_t pos1 = s.find("transforms(("); // Try to handle scry ability inside ability$! or transforms keywords.
        size_t pos2 = s.find("ability$!");
        if(pos2 == string::npos)
            pos2 = s.find("winability"); // Try to handle scry ability inside winability or loseability keywords.
        if(pos2 == string::npos)
            pos2 = s.find("loseability");
        size_t pos3 = s.find(splitScryx[1]);
        if((pos1 == string::npos && pos2 == string::npos) || (pos2 != string::npos && pos1 != string::npos && pos3 <= pos1 && pos3 <= pos2) || 
            (pos2 == string::npos && pos1 != string::npos && pos3 <= pos1) || (pos1 == string::npos && pos2 != string::npos && pos3 <= pos2)){
            s = splitScryx[0];
            s.append("scry: ");
            s.append(splitScryx[2]);
        } else 
            storedAbilityString.clear();
    }

    found = s.find("transforms((");
    if (found != string::npos && storedString.empty())
    {
        size_t pos1 = s.find("ability$!"); // Try to handle transforms ability inside ability$! keyword.
        if(pos1 == string::npos)
            pos1 = s.find("winability"); // Try to handle transforms ability inside winability or loseability keywords.
        if(pos1 == string::npos)
            pos1 = s.find("loseability");
        if(pos1 == string::npos || found < pos1){
            size_t stypesStartIndex = found + 12;
            size_t real_end = endOfTransforms(s, stypesStartIndex);
            storedString.append(s.substr(stypesStartIndex, real_end - stypesStartIndex).c_str());
            s.erase(stypesStartIndex, real_end - stypesStartIndex);
        }
    }

    found = s.find("ability$!");
    const size_t rolled = s.find("winability ") != string::npos ? s.find("winability ") : s.find("loseability ");
    const bool readLater = (rolled != string::npos && found != string::npos && rolled < found); //what a die or a coin does is read when it has fallen
    if (found != string::npos && insideClash(s, found))
        found = string::npos;   //belongs to a clash branch, parsed when the clash resolves
    //An ability$! in a pay[[...]] branch ("pay[[{2}]] name(Pay) donothing?ability$!...!$ opponent")
    //belongs to that branch: GenericPaidAbility parses its branches when it resolves. Lifted out
    //here it was parked in this factory and the branch kept an empty "ability$!!$" (Rhystic Tutor).
    if (found != string::npos && s.find("pay[[") != string::npos && s.find("pay[[") < found)
        found = string::npos;
    if (readLater)
    {
    }
    else if (found != string::npos && storedAbilityString.empty())
    {
        size_t real_end = abilityMenuEnd(s, found);
        size_t sIndex = found + 9;
        storedAbilityString.append(s.substr(sIndex, real_end - sIndex).c_str());
        s.erase(sIndex, real_end - sIndex);
    }
    else
    {
        found = unchangedS.find("ability$!");//did find it in a changed s, try unchanged.
        if (found != string::npos && unchangedS.find("pay[[") != string::npos && unchangedS.find("pay[[") < found)
            found = string::npos;
        if (found != string::npos && insideClash(unchangedS, found))
            found = string::npos;
        if (found != string::npos && storedAbilityString.empty())
        {
            size_t real_end = abilityMenuEnd(unchangedS, found);
            size_t sIndex = found + 9;
            storedAbilityString.append(unchangedS.substr(sIndex, real_end - sIndex).c_str());
            unchangedS.erase(sIndex, real_end - sIndex);
        }
    }

    found = s.find("pay[[");
    if (found != string::npos && s.find("phaseaction") < found)
        found = string::npos; //the line of a phaseaction is read when its phase comes, with all it has: "at the beginning of your next upkeep, pay .."
    if (found != string::npos && storedPayString.empty())
    {
        vector<string> splitMayPaystr = parseBetween(s, "pay[[", " ", true);
        //A cost with a space in it ("pay[[{H(other creature|myBattlefield)}]]", First Responder) was
        //cut at that space, and what was left cost nothing. Split after its closing brackets instead.
        size_t payEnd = s.find("]] ", found);
        if(splitMayPaystr.size() && payEnd != string::npos && s.find(" ", found) < payEnd)
        {
            splitMayPaystr[1] = s.substr(found + 5, payEnd + 2 - (found + 5));
            splitMayPaystr[2] = s.substr(payEnd + 3);
        }
        if(splitMayPaystr.size())
        {
            storedPayString.append(splitMayPaystr[2]);
            s = splitMayPaystr[0];
            s.append("pay[[");
            s.append(splitMayPaystr[1]);
            s.append("]]");
        }
    }

    found = findOutsideFlipBranch(s, "and!(");
    while (found != string::npos && insideNewability(s, found))
        found = findOutsideFlipBranch(s, "and!(", found + 1);
    if (found != string::npos && found + 6 != ')' && storedAndAbility.empty())
    {
        vector<string> splitAnd = parseBetween(s.substr(found), "and!(", ")!",false);
        if(splitAnd.size())
        {
            storedAndAbility.append(splitAnd[1]);
            size_t real_end = s.find(")!", found);
            size_t sIndex = found + 5;
            s.erase(sIndex, real_end - sIndex);
        }
    }

    vector<string> splitTrigger = parseBetween(s, "@", ":");
    if (splitTrigger.size())
    {
        TriggeredAbility * trigger = parseTrigger(splitTrigger[1], s, id, spell, card, target);
        //the other trigger kinds that know "oneormore" group their events themselves
        if (trigger && splitTrigger[1].find("oneormore") != string::npos
            && (dynamic_cast<TrCardTapped *>(trigger) || dynamic_cast<TrCardAddedToZone *>(trigger)))
            ((Trigger *) trigger)->batchOnce = true;
        if (Trigger * all = dynamic_cast<Trigger *>(trigger))
            all->oneOrMore = splitTrigger[1].find("oneormore") != string::npos;
        //parseTrigger returns NULL for a trigger name it does not recognise. The
        //`if (trigger)` test below shows that was already known -- but these two
        //restriction assignments run BEFORE it and dereferenced the null, so ANY card
        //combining an unrecognised trigger with a restriction{} clause killed the
        //engine while parsing it. That is one bad card taking down the whole game,
        //and it is how several malformed HOB cards presented.
        if (Trigger * instead = dynamic_cast<Trigger *>(trigger))
            instead->multiplies = splitTrigger[1].find(" doubled") != string::npos ? 2 : splitTrigger[1].find(" tripled") != string::npos ? 3 : 1;
        if (trigger && splitTrigger[1].find("restriction{") != string::npos)//using other/cast restrictions for abilities.
        {
            vector<string> splitRest = parseBetween(s,"restriction{","}");
            if (splitRest.size())
                trigger->castRestriction = splitRest[1];
        }
        if (trigger && splitTrigger[1].find("restriction{{") != string::npos)
        {
            vector<string> splitRest = parseBetween(s,"restriction{{","}}");
            if (splitRest.size())
                trigger->castRestriction = splitRest[1];
        }
        //Dirty way to remove the trigger text (could get in the way)
        if (trigger)
        {
            MTGAbility * a = parseMagicLine(splitTrigger[2], id, spell, card, activated);
            if (!a)
            {
                delete trigger;
                return NULL;
            }
            GenericTriggeredAbility * gta = NEW GenericTriggeredAbility(observer, id, card, trigger, a, NULL, target);
            gta->triggerSpec = splitTrigger[1];
            gta->effectLine = splitTrigger[2];
            gta->ofEquipped = s.find("mytgt") != string::npos;
            //"If a creature dealt damage by this would die this turn, exile it instead" does not wait on the stack while the creature dies
            if (dynamic_cast<TrDamaged *>(trigger) && splitTrigger[2].find("exiledeath") != string::npos && splitTrigger[2].find("castcard(") == string::npos)
                gta->canBeInterrupted = false;
            return gta;
        }
    }

    //This one is not a real ability, it displays a message on the screen. We use this for tutorials
    // Triggers need to be checked above this one, as events are usuallly what will trigger (...) these messages
    {
        vector<string> splitMsg = parseBetween(s, "tutorial(", ")");
        if (splitMsg.size())
        {
            string msg = splitMsg[1];
            return NEW ATutorialMessage(observer, card, msg);
        }

        splitMsg = parseBetween(s, "message(", ")");
        if (splitMsg.size())
        {
            string msg = splitMsg[1];
            return NEW ATutorialMessage(observer, card, msg, 0);
        }
    }

    int restrictions = parseRestriction(s);
    string castRestriction = "";
    if (s.find("restriction{") != string::npos)//using other/cast restrictions for abilities.
    {
        vector<string> splitRest = parseBetween(s,"restriction{","}");
        if (splitRest.size())
            castRestriction = splitRest[1];
    }
    if (s.find("restriction{{") != string::npos)
    {
        vector<string> splitRest = parseBetween(s,"restriction{{","}}");
        if (splitRest.size())
            castRestriction = splitRest[1];
    }
    string newName = "";
    vector<string> splitName = parseBetween(s, "name(", ")");
    //"teach(<who>) {cost}:name(X) effect" - the name belongs to the ability being granted. ATeach
    //has no menu text of its own, so taking the name off here lost it: Elspeth's Talent's +1 showed
    //the token's default "create soldier". Leave it for the inner parse of the granted ability.
    //(teach ... transforms((,newability[...])) lines keep the old parse; their names are doubled.)
    if (splitName.size() && s.find_first_not_of(" ") != string::npos && s.find("teach(") == s.find_first_not_of(" ")
        && s.find("transforms(") == string::npos && s.find("newability") == string::npos)
        splitName.clear();
    if (splitName.size())
    {
        newName = splitName[1];
        s = splitName[0];
        s.append(splitName[2]);
        //we erase the name section from the string to avoid 
        //accidently building an mtg ability with the text meant for menuText.
        //Removing "name(...) " leaves the rest of the line starting with a space, and the
        //keyword tests below are prefix matches (find(kw) == 0). "name(X) if C then E"
        //therefore lost its if/then entirely and ran E unconditionally - which is why a
        //capped prepare trigger still stacked a second Prepared counter.
        trim(s);
    }

    TargetChooser * tc = NULL;
    string sWithoutTc = s;
    string tcString = "";
    //Target Abilities - We also handle the case "notatarget" here, for things such as copy effects
    bool isTarget = true;
    vector<string> splitTarget;
    if (!insideAbilityMenu(s, s.find("notatarget(")))
        splitTarget = parseBetween(s, "notatarget(", ")");
    if (splitTarget.size())
        isTarget = false;
    else if (!insideAbilityMenu(s, s.find("target(")))
        splitTarget = parseBetween(s, "target(", ")");
    if (readLater && splitTarget.size() && splitTarget[0].rfind("ability$!") != string::npos
        && splitTarget[0].find("!$", splitTarget[0].rfind("ability$!")) == string::npos)
        splitTarget.clear(); //so is its target

    if (splitTarget.size())
    {
        TargetChooserFactory tcf(observer);
        tc = tcf.createTargetChooser(splitTarget[1], card);
        if (!tc)
            return NULL; //"creature[red],creature[blue]": a list takes only one [..]
        tcString = splitTarget[1];

        //createTargetChooser returns NULL for a selector it cannot parse (e.g. a
        //comma-separated type list written inside *[...] instead of as
        //target(a,b)). Dereferencing that killed the engine at card-parse time,
        //making one bad card fatal for the whole game rather than just broken.
        //Note the !isTarget branch also assumed targetter was non-NULL while the
        //else branch already checked it; both are guarded now.
        if (tc)
        {
            if (!isTarget)
            {
                if (tc->targetter)
                    tc->targetter->bypassTC = true;
                tc->targetter = NULL;
            }
            else if (tc->targetter)
                tc->targetter->bypassTC = false;
        }
        sWithoutTc = splitTarget[0];
        sWithoutTc.append(splitTarget[2]);
        //Let the AI judge the targeting decision by the ability's own effect
        //rather than by its source card. Historically this was only set for
        //activated abilities (below, with the cost prefix); triggered
        //abilities fell back to "is the source card good?", which made the
        //AI aim hostile triggers of its own good permanents at itself -
        //e.g. Hand of the Praetors handing its controller the poison
        //counter (issue #594). The activated-ability path overwrites this
        //with the full costed string, preserving its previous behavior.
        //
        //Inside the NULL check, not after it. The guard above exists precisely
        //because createTargetChooser returns NULL for a selector it cannot
        //parse, and this assignment was added later, outside it - so the very
        //case that guard was written for still dereferenced NULL and killed the
        //process. Found 2026-09-10 parsing Airship Crash's
        //"destroy target(artifact,enchantment,creature[flying])".
        if (tc)
            tc->belongsToAbility = sWithoutTc;
    }

    //Power-up (Marvel): "{cost}:effect powerup". The word is taken off before the effect is parsed.
    bool powerUp = false;
    if (sWithoutTc.find_first_not_of(" ") != string::npos && sWithoutTc[sWithoutTc.find_first_not_of(" ")] == '{')
    {
        size_t powerUpAt = sWithoutTc.rfind(" powerup");
        if (powerUpAt != string::npos && (powerUpAt + 8 == sWithoutTc.size() || sWithoutTc[powerUpAt + 8] == ' '))
        {
            powerUp = true;
            sWithoutTc.erase(powerUpAt, 8);
        }
    }
    size_t delimiter = sWithoutTc.find("}:");
    size_t firstNonSpace = sWithoutTc.find_first_not_of(" ");
    if (delimiter != string::npos && firstNonSpace != string::npos && sWithoutTc[firstNonSpace] == '{')
    {
        ManaCost * cost = ManaCost::parseManaCost(sWithoutTc.substr(0, delimiter + 1), NULL, card);
        int doTap = 0; //Tap in the cost ?
        if(cost && cost->extraCosts)
        {
            for(unsigned int i = 0; i < cost->extraCosts->costs.size();i++)
            {
                ExtraCost * tapper = dynamic_cast<TapCost*>(cost->extraCosts->costs[i]);
                if(tapper)
                    doTap = 1;

            }
        }
        if (doTap || cost)
        {
            string s1 = sWithoutTc.substr(delimiter + 2);
            //grabbing the sideffect string and amount before parsing abilities.
            //side effect ei:dragond whelp.
            MTGAbility * sideEffect = NULL;
            string usesBeforeSideEffect = "";
            size_t limiteffect_str = s1.find("limit^");
            if (limiteffect_str != string::npos)
            {
            size_t end = s1.rfind("^");
            string sideEffectStr = s1.substr(limiteffect_str + 6,end - limiteffect_str - 6);
            s1.erase(limiteffect_str,end - limiteffect_str);
            end = s1.find("^");
            usesBeforeSideEffect = s1.substr(end+1);
            s1.erase(end-1);
            sideEffect = parseMagicLine(sideEffectStr, id, spell, card, 1);
            }
            
            
            MTGAbility * a = parseMagicLine(s1, id, spell, card, 1);
            if (!a)
            {
                DebugTrace("ABILITYFACTORY Error parsing: " << sWithoutTc);
                return NULL;
            }
            string limit = "";
            size_t limit_str = sWithoutTc.find("limit:");
            if (limit_str != string::npos)
            {
                limit = sWithoutTc.substr(limit_str + 6);
            }
            ////A stupid Special case for ManaProducers, becuase Ai only understands manaabilities that are not nested.
            AManaProducer * amp = dynamic_cast<AManaProducer*> (a);
            if (amp)
            {
                amp->setCost(cost);
                if (cost)
                    cost->setExtraCostsAction(a, card);
                amp->oneShot = 0;
                amp->tap = doTap;
                amp->limit = limit;
                amp->sideEffect = sideEffect;
                amp->usesBeforeSideEffects = usesBeforeSideEffect;
                amp->restrictions = restrictions;
                amp->castRestriction = castRestriction;
                return amp;
            }
            
            AEquip *ae = dynamic_cast<AEquip*> (a);
            if (ae)
            {
                ae->setCost(cost);
                if (!tc)
                {
                    TargetChooserFactory tcf(observer);
                    tc = tcf.createTargetChooser("creature|mybattlefield", card);
                }
                ae->setActionTC(tc);
                ae->limit = limit; //"Activate only once each turn" (Dark Knight's Greatsword, Shredder's Armor)
                return ae;
            }
            if (tc)
            {
                tc->belongsToAbility = sWithoutTc;
                GenericTargetAbility * gta = NEW GenericTargetAbility(observer, newName,castRestriction,id, card, tc, a, cost, limit,sideEffect,usesBeforeSideEffect, restrictions, dest,tcString);
                if (powerUp)
                    gta->setPowerUp(cost);
                gta->anyPlayer = anyPlayerActivation;
                return gta;
            }
            GenericActivatedAbility * gaa = NEW GenericActivatedAbility(observer, newName,castRestriction,id, card, a, cost, limit,sideEffect,usesBeforeSideEffect,restrictions, dest);
            if (powerUp)
                gaa->setPowerUp(cost);
            gaa->anyPlayer = anyPlayerActivation;
            return gaa;
        }
        SAFE_DELETE(cost);
    }

    // figure out alternative cost effects
    for (size_t i = 0; i < sizeof(kAlternateCostIds)/sizeof(kAlternateCostIds[0]); ++i)
    {
        const string& keyword = kAlternateCostKeywords[i];
        if (s.find(keyword) == 0)
        {
            if (!(spell && spell->FullfilledAlternateCost(kAlternateCostIds[i])))
            {
                DebugTrace("INFO parseMagicLine: Alternative Cost was not fulfilled for " << spell << s);
                SAFE_DELETE(tc);
                return NULL;
            }
            return parseMagicLine(s.substr(keyword.length()), id, spell, card);
        }
    }
    //if/ifnot COND then DO EFFECT.
    const string ifKeywords[] = {"if ", "ifnot "};
    int checkIf[] = { 1, 2 };
    for (size_t i =0; i < sizeof(checkIf)/sizeof(checkIf[0]); ++i)
    {
        if (sWithoutTc.find(ifKeywords[i]) == 0)
        {
            string cond = sWithoutTc.substr(ifKeywords[i].length(),ifKeywords[i].length() + sWithoutTc.find(" then ")-6);
            size_t foundElse = s.find(" else ");
            MTGAbility * a2 = NULL;
            if(foundElse != string::npos)
            {
                string s2 = s.substr(foundElse+6);
                if(s2.size())
                {
                    s.erase(s.find(" else ")+1);
                    a2 = parseMagicLine(s2, id, spell, card);
                }
            }
            string s1 = s;
            MTGAbility * a1 = NULL;
            if (s1.find(" then ") != string::npos)
            a1 = parseMagicLine(s1.substr(s1.find(" then ") + 6), id, spell, card);
            if(!a1) return NULL;
            MTGAbility * a = NEW IfThenAbility(observer, id, a1,a2, card,(Targetable*)target,checkIf[i],cond);
            a->canBeInterrupted = false;
            a->oneShot = true;
            if(tc)
                SAFE_DELETE(tc);
            return a;
        }
    }
    //may pay ability
    vector<string> splitMayPay = parseBetween(s, "pay(", ")", true);
    if(splitMayPay.size())
    {
        //Spend the stored payload: the factory parses every option of an ability$! menu in turn,
        //so a payload left behind made each later pay option resolve the first one's (Elenda and Azor).
        string payString = storedPayString;
        storedPayString.clear();
        GenericPaidAbility * a = NEW GenericPaidAbility(observer, id, card, target,newName,castRestriction,splitMayPay[1],payString,asAlternate);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //When...comes into play, you may...
    //When...comes into play, choose one...
    const string mayKeywords[] = {"may ", "choice "};
    const bool mayMust[] = { false, true };
    for (size_t i =0; i < sizeof(mayMust)/sizeof(mayMust[0]); ++i)
    {
        if (sWithoutTc.find(mayKeywords[i]) == 0)
        {
            string s1 = sWithoutTc.substr(mayKeywords[i].length());
            //"choice notchosenthisturn ..." / "choice notchosen ...": a mode of "choose one that
            //hasn't been chosen [this turn]". The option drops out of the menu once its source has
            //picked it (MayAbility::modeAvailable). Keyed on the option's name(...).
            int modeOnce = 0;
            const string onceKeywords[] = {"notchosenthisturn ", "notchosen "};
            for (int k = 0; k < 2; k++)
            {
                if (s1.find(onceKeywords[k]) == 0)
                {
                    modeOnce = k + 1;
                    s1 = s1.substr(onceKeywords[k].length());
                    break;
                }
            }
            MTGAbility * a1 = parseMagicLine(s1, id, spell, card);
            if (!a1)
                return NULL;

            if (tc)
                a1 = NEW GenericTargetAbility(observer, newName,castRestriction,id, card, tc, a1);
            else
                a1 = NEW GenericActivatedAbility(observer, newName,castRestriction,id, card, a1, NULL);
            MayAbility * mainAbility = NEW MayAbility(observer, id, a1, card,mayMust[i],castRestriction);
            if (modeOnce)
            {
                mainAbility->modeOnce = modeOnce;
                mainAbility->modeKey = newName.size() ? newName : s1;
                std::transform(mainAbility->modeKey.begin(), mainAbility->modeKey.end(), mainAbility->modeKey.begin(), ::tolower);
            }
            return mainAbility;
        }
    }
    //A plain spell-effect line carrying its own target(...) - Agony
    //Warp's second line, Carom's redirect leg, Rites of Reaping... -
    //historically lost its chooser: no leaf parser consumes `tc` on
    //these paths, so the secondary effect silently fizzled when the
    //spell resolved. Give such lines the mandatory-choice treatment
    //(same wrapping the 'choice ' keyword gets) so the target is
    //prompted for at resolution. Spell context only: the same card
    //text parsed outside a resolving spell keeps its old meaning.
    if (tc && spell)
    {
        //Only plain leaf effects opt in: the target() extraction above is
        //not bracket-aware, so lines whose target(...) belongs to a NESTED
        //ability (teach/transforms/newability grants, conditionals...)
        //must fall through to their structural parsers untouched.
        string trimmed = sWithoutTc;
        size_t firstChar = trimmed.find_first_not_of(" ");
        if (firstChar != string::npos)
            trimmed = trimmed.substr(firstChar);
        bool plainDamage = (trimmed.find("damage:") == 0);
        bool plainPT = false;
        {
            size_t pos = 0;
            if (pos < trimmed.size() && (trimmed[pos] == '+' || trimmed[pos] == '-')) pos++;
            size_t digits = 0;
            while (pos < trimmed.size() && isdigit(trimmed[pos])) { pos++; digits++; }
            if (digits && pos < trimmed.size() && trimmed[pos] == '/')
                plainPT = true;
        }
        //A bare zone move with its own target() (Memory Leak's "exile a
        //nonland card from that player's hand") fizzled the same way.
        //Only the leaf form opts in: a chained/structural line keeps its
        //old parse, since its target() may belong to the nested part.
        bool plainMove = (trimmed.find("moveto(") == 0)
            && trimmed.find("and!(") == string::npos
            && trimmed.find("transforms(") == string::npos
            && trimmed.find("newability") == string::npos
            && trimmed.find("teach(") == string::npos
            && trimmed.find("&&") == string::npos;
        if (plainDamage || plainPT || plainMove)
        {
            MTGAbility * a1 = parseMagicLine(sWithoutTc, id, spell, card);
            if (a1)
            {
                a1 = NEW GenericTargetAbility(observer, newName, castRestriction, id, card, tc, a1);
                return NEW MayAbility(observer, id, a1, card, true, castRestriction);
            }
            SAFE_DELETE(tc);
            return NULL;
        }
    }

    // Generic "Until end of turn" effect
    if (s.find("ueot ") == 0)
    {
        string s1 = s.substr(5);
        MTGAbility * a1 = parseMagicLine(s1, id, spell, card);
        if (!a1)
            return NULL;

        return NEW GenericInstantAbility(observer, 1, card, (Damageable *) target, a1);
    }

    //add an ability to the game, this is the "addToGame" version of the above ability.
    if (s.find("activate ") == 0 || s.find(" activate ") == 0)
    {
        string s1 = s.substr(9);
        MTGAbility * a1 = parseMagicLine(s1, id, spell, card);
        if (!a1)
            return NULL;

        return NEW GenericAddToGame(observer,1, card, (Damageable *) target,a1);
    }
    
        // neverending effect
    if (s.find("emblem") == 0 && s.size() > 6 && (s[6] == ' ' || s[6] == '('))
    {
        string rest = s.substr(6);
        //Explicit-emblem marker (issue #23): a REAL, displayable emblem is
        //written  emblem("rules text") <effect> . The quoted text both marks it
        //as a true emblem (so a card is shown in the command zone) and becomes
        //the card's body. Plain  emblem <effect>  (no quoted text) stays an
        //invisible internal/global effect - this cleanly excludes the overloaded
        //non-emblem uses (perpetuals, ueot globals like High Tide) with no guess.
        string emblemText = "";
        //emblem("text",tnum.N): the shown card's picture id is <card id>N instead of the
        //default <card id>99 - the same idea as a token's tnum., for a card that shows two
        //emblems (Insult // Injury: Insult and No Prevention). wagic#39, 2026-11-26.
        string emblemSuffix = "99";
        size_t firstNonSpace = rest.find_first_not_of(" ");
        if (firstNonSpace != string::npos && rest[firstNonSpace] == '(')
        {
            size_t q1 = rest.find('"', firstNonSpace);
            size_t q2 = (q1 != string::npos) ? rest.find('"', q1 + 1) : string::npos;
            size_t closeParen = (q2 != string::npos) ? rest.find(')', q2) : string::npos;
            if (q1 != string::npos && q2 != string::npos && closeParen != string::npos)
            {
                emblemText = rest.substr(q1 + 1, q2 - q1 - 1);
                string tail = rest.substr(q2 + 1, closeParen - q2 - 1);
                size_t tn = tail.find("tnum.");
                if (tn != string::npos)
                    emblemSuffix = trim(tail.substr(tn + 5));
                rest = rest.substr(closeParen + 1);
            }
        }
        MTGAbility * a1 = parseMagicLine(rest, id, spell, card);
        if (!a1)
            return NULL;

        //The rules card the effect hangs off is the CONTROLLER's (ExtraRules[0] or [1]), so
        //"my"/"opponent" inside the effect mean the right players when the AI casts it. It
        //used to be ExtraRules[0] for everyone.
        MTGCardInstance * rulesCard = observer->ExtraRules;
        if (card->controller() == observer->players[1])
            rulesCard = &(observer->ExtraRules[1]);
        GenericAbilityMod * gmod = NEW GenericAbilityMod(observer, 1, rulesCard, rulesCard, a1);
        gmod->onRulesCard = true;
        if (!emblemText.empty())
        {
            gmod->isEmblem = true;
            gmod->emblemSource = card;
            gmod->emblemText = emblemText;
            gmod->emblemSuffix = emblemSuffix;
            //An effect that lasts "this turn" (the line ends in ueot) takes its shown card away
            //at end of turn too - an effect marker such as "Damage can't be prevented this turn".
            string r = trim(rest);
            gmod->emblemUntilEOT = r.size() >= 4 && r.substr(r.size() - 4) == "ueot";
        }
        return gmod;
    }

    //what was taken out of "and!( )!" belongs to what follows the choice (Oona, Queen of the Fae)
    if (storedAndAbility.size() && s.find(" activatechooseend") != string::npos)
    {
        const size_t hole = unchangedS.find("and!()!");
        if (hole != string::npos)
        {
            unchangedS.insert(hole + 5, storedAndAbility);
            storedAndAbility.clear();
        }
    }

    //choose a color
    vector<string> splitChooseAColor = parseBetween(s, "activatechooseacolor ", " activatechooseend");
    if (splitChooseAColor.size())
    {
        return parseChooseActionAbility(unchangedS,card,spell,target,restrictions,id);
    }

    //choose a type
    vector<string> splitChooseAType = parseBetween(s, "activatechooseatype ", " activatechooseend");
    if (splitChooseAType.size())
    {
        return parseChooseActionAbility(unchangedS,card,spell,target,restrictions,id);
    }

    //Upkeep Cost
    found = s.find("upcostmulti");
    if (found != string::npos)
    {
        return AbilityFactory::parseUpkeepAbility(s,card,spell,restrictions,id);
    }
    //Phase based actions
    found = s.find("phaseactionmulti");
    if (found != string::npos)
    {
        size_t grant = s.find("ability$!!$"); //"phaseaction[end once] ability$!..!$ controller": it does this then, and reads it then
        if (grant != string::npos && storedAbilityString.size())
        {
            s.insert(grant + 9, storedAbilityString);
            storedAbilityString.clear();
        }
        return parsePhaseActionAbility(s,card,spell,target,restrictions,id);
    }

    int forcedalive = 0;
    //force an ability to ignore destroy while source is still valid.
    //allow the lords to remove the ability instead of gameobserver checks.
    found = s.find("forcedalive");
    if (found != string::npos)
        forcedalive = 1;
    bool neverRemove = false;
    found = s.find("dontremove");
    if (found != string::npos)
        neverRemove = true;
    //rather dirty way to stop thises and lords from conflicting with each other.
    size_t lord = string::npos;
    for (size_t j = 0; j < kLordKeywordsCount; ++j)
    {
        size_t found2 = findOutsideFlipBranch(s, kLordKeywords[j]);
        if (found2 != string::npos && ((found == string::npos) || found2 < found))
        {
            lord = found2;
        }
    }

    //This, ThisForEach;
    found = string::npos;
    int i = -1;
    for (size_t j = 0; j < kThisKeywordsCount; ++j)
    {
        size_t found2 = s.find(kThisKeywords[j]);
        if (found2 != string::npos && ((found == string::npos) || found2 < found))
        {
            found = found2;
            i = j;
        }
    }
    if (found != string::npos && found < lord)
    {
        //why does tc even exist here? This shouldn't happen...
        SAFE_DELETE(tc); //http://code.google.com/p/wagic/issues/detail?id=424

        size_t header = kThisKeywords[i].size();
        size_t end = s.find(")", found + header);
        if (i == 2) //while(restriction{type(dinosaur|mybattlefield)~morethan~0})
        {
            int open = 1;
            for (size_t p = found + header; p < s.size() && open; ++p)
            {
                if (s[p] == '(')
                    ++open;
                else if (s[p] == ')' && !--open)
                    end = p;
            }
        }
        string s1;
        if (found == 0 || end != s.size() - 1)
        {
            s1 = s.substr(end + 1);
        }
        else
        {
            s1 = s.substr(0, found);
        }
        if (end != string::npos)
        {
            ThisDescriptor * td = NULL;
            string thisDescriptorString = s.substr(found + header, end - found - header);
            if (i != 2) //"while restriction{..}" is the condition itself
            {
                ThisDescriptorFactory tdf;
                td = tdf.createThisDescriptor(observer, thisDescriptorString);

                if (!td)
                {
                    DebugTrace("MTGABILITY: Parsing Error:" << s);
                    return NULL;
                }
            }

            MTGAbility * a = parseMagicLine(s1, id, spell, card, 0, activated);
            if (!a)
            {
                SAFE_DELETE(td);
                return NULL;
            }

            MTGAbility * result = NULL;
            bool oneShot = false;
            found = s.find(" oneshot");
            if (found != string::npos || activated ||
                card->hasType(Subtypes::TYPE_SORCERY) ||
                card->hasType(Subtypes::TYPE_INSTANT) ||
                a->oneShot)
            {
                oneShot = true;
            }
            found = s.find("while ");
            if (found != string::npos || (i == 2 && dynamic_cast<AAlterCost *>(a))) //Savage Stomp in the hand: asked all the time
                oneShot = false;

            Damageable * _target = NULL;
            if (spell)
                _target = spell->getNextDamageableTarget();
            if (!_target)
                _target = target;

            switch (i)
            {
            case 0:
                result = NEW AThis(observer, id, card, _target, td, a);
                break;
            case 1:
                result = NEW AThisForEach(observer, id, card, _target, td, a);
                break;
            case 2:
                result = NEW AThis(observer, id, card, _target, NULL, a, thisDescriptorString);
                break;
            default:
                result = NULL;
            }
            if (result)
            {
                result->oneShot = oneShot;
                if (AThis * thisCheck = dynamic_cast<AThis *>(result))
                    thisCheck->keepWatching = (s.find("while ") != string::npos);
                a->forcedAlive = forcedalive;
                if(neverRemove)
                {
                    result->forceDestroy = -1;
                    result->forcedAlive = 1;
                    a->forceDestroy = -1;
                    a->forcedAlive = 1;
                }

            }
            return result;
        }
        return NULL;
    }

    //Multiple abilities for ONE cost
    found = findOutsideFlipBranch(s, "&&");
    if (found != string::npos)
    {
        SAFE_DELETE(tc);
        vector<string> multiEffects;
        //Split only on "&&", never on a single "&": that one joins two conditions in a filter, and
        //cutting there left "draw:type:creature[geared" and an unreadable "attacking]..." as two
        //abilities (Cloud, Ex-SOLDIER). A "&&" inside a flip/roll branch does not split either
        //(Winter Sky's won flip is "damage:1 all(creature) && damage:1 all(player)", one branch).
        size_t start = 0;
        while (found != string::npos)
        {
            multiEffects.push_back(s.substr(start, found - start));
            start = found + 2;
            found = findOutsideFlipBranch(s, "&&", start);
        }
        multiEffects.push_back(s.substr(start));
        MultiAbility * multi = NEW MultiAbility(observer, id, card, target, NULL);
        for(unsigned int i = 0;i < multiEffects.size();i++)
        {
            if(!multiEffects[i].empty())
            {
                MTGAbility * addAbility = parseMagicLine(multiEffects[i], id, spell, card, activated);
                //An unreadable part is left out: a NULL in the list crashed the first trigger that
                //passed its target on to the parts.
                if (addAbility)
                    multi->Add(addAbility);
            }
        }
        multi->oneShot = 1;
        return multi;
    }


    //Lord, foreach, aslongas

    found = string::npos;
    i = -1;
    for (size_t j = 0; j < kLordKeywordsCount; ++j)
    {
        size_t found2 = findOutsideFlipBranch(s, kLordKeywords[j]);
        if (found2 != string::npos && ((found == string::npos) || found2 < found))
        {
            found = found2;
            i = j;
        }
    }
    if (found != string::npos)
    {
        SAFE_DELETE(tc);
        size_t header = kLordKeywords[i].size();
        size_t end = s.find(")", found + header);
        string s1;
        if (found == 0 || end != s.size() - 1)
        {
            s1 = s.substr(end + 1);
        }
        else
        {
            s1 = s.substr(0, found);
        }
        if (end != string::npos)
        {
            int lordIncludeSelf = 1;
            size_t other = s1.find(" other");
            if (other != string::npos)
            {
                lordIncludeSelf = 0;
                s1.replace(other, 6, "");
            }
            string lordTargetsString = s.substr(found + header, end - found - header);
            TargetChooserFactory tcf(observer);
            TargetChooser * lordTargets = tcf.createTargetChooser(lordTargetsString, card);

            if (!lordTargets)
            {
                DebugTrace("MTGABILITY: Parsing Error: " << s);
                return NULL;
            }

            //activated lords usually force an end of turn ability; "all(..) transforms((..)) uynt" says itself how long it lasts (Elspeth, Storm Slayer)
            const string duration = (i == 0 || i == 4) && s1.rfind("))") != string::npos ? s1.substr(s1.rfind("))")) : "";
            const bool untilNextTurn = duration.find("ueot") == string::npos && (duration.find("uynt") != string::npos || duration.find("uent") != string::npos);
            MTGAbility * a = parseMagicLine(s1, id, spell, card, false, activated && !untilNextTurn);
            if (!a)
            {
                SAFE_DELETE(lordTargets);
                return NULL;
            }
            MTGAbility * result = NULL;
            bool oneShot = false;
            if (activated || i == 4 || a->oneShot)
                oneShot = true;
            if (card->hasType(Subtypes::TYPE_SORCERY) || card->hasType(Subtypes::TYPE_INSTANT))
                oneShot = true;
            found = s.find("while ");
            if (found != string::npos)
                oneShot = false;
            found = s.find(" oneshot");
            if (found != string::npos)
                oneShot = true;
            Damageable * _target = NULL;
            if (spell)
                _target = spell->getNextDamageableTarget();
            if (!_target)
                _target = target;

            int mini = 0;
            int maxi = 0;
            bool miniFound = false;
            bool maxiFound = false;
            bool compareZone = false;

            found = s.find(" >");
            if (found != string::npos)
            {
                mini = atoi(s.substr(found + 2, 3).c_str());
                miniFound = true;
            }

            found = s.find(" <");
            if (found != string::npos)
            {
                maxi = atoi(s.substr(found + 2, 3).c_str());
                maxiFound = true;
            }
            
            found = s.find("compare");
            if (found != string::npos)
            {
                compareZone = true;
            }
            
            switch (i)
            {
            case 0:
                result = NEW ALord(observer, id, card, lordTargets, lordIncludeSelf, a);
                break;
            case 1:
                result = NEW AForeach(observer, id, card, _target, lordTargets, lordIncludeSelf, a, mini, maxi);
                break;
            case 2:
                {
                    if (!miniFound && !maxiFound)//for code without an operator treat as a mini.
                    {
                        miniFound = true;
                    }
                    result = NEW AAsLongAs(observer, id, card, _target, lordTargets, lordIncludeSelf, a, mini, maxi, miniFound, maxiFound, compareZone);
                }
                break;
            case 3:
                result = NEW ATeach(observer, id, card, lordTargets, lordIncludeSelf, a);
                break;
            case 4:
                result = NEW ALord(observer, id, card, lordTargets, lordIncludeSelf, a);
                ((ALord *) result)->lastsForever = (s.find("forever") != string::npos);
                break;
            default:
                result = NULL;
            }
            if (result)
            {
                result->oneShot = oneShot;
                a->forcedAlive = forcedalive;
                if (neverRemove)
                {
                    result->oneShot = false;
                    result->forceDestroy = -1;
                    result->forcedAlive = 1;
                    a->forceDestroy = -1;
                    a->forcedAlive = 1;
                }
            }
            return result;
        }
        return NULL;
    }

    //soulbond lord style ability.
    found = s.find("soulbond ");
    if (found != string::npos)
    {
        string s1 = s.substr(found + 9);
        MTGAbility * a = parseMagicLine(s1, id, spell, card, false, activated);
        if(a)
            return NEW APaired(observer,id, card,card->myPair,a);
        return NULL;
    }

    //mana of the listed type doesnt get emptied from the pools.
    vector<string>colorType = parseBetween(s,"poolsave(",")",false);
    if (colorType.size())
    {
        return NEW AManaPoolSaver(observer, id, card, colorType[1], s.find("opponentpool")!=string::npos, s.find("terminate") != string::npos);// Added a way to terminate effect when source card leave battlefield.
    }

    //opponent replace draw with
    found = s.find("opponentreplacedraw ");
    if (found != string::npos)
    {
        string s1 = s.substr(found + 19);
        MTGAbility * a = NULL;
        a = parseMagicLine(s1, id, spell, card, false, activated);
        if(a)
            return NEW ADrawReplacer(observer,id, card,a,true);
        return NULL;
    }

    //replace draw with
    found = s.find("replacedraw ");
    if (found != string::npos)
    {
        string s1 = s.substr(found + 11);
        MTGAbility * a = NULL;
        a = parseMagicLine(s1, id, spell, card, false, activated);
        if(a)
            return NEW ADrawReplacer(observer,id, card,a);
        return NULL;
    }

    if (!activated && tc)
    {
        MTGAbility * a = parseMagicLine(sWithoutTc, id, spell, card);
        if (!a)
        {
            DebugTrace("ABILITYFACTORY Error parsing: " << s);
            return NULL;
        }
        a = NEW GenericTargetAbility(observer, newName,castRestriction,id, card, tc, a);
        return NEW MayAbility(observer, id, a, card, true);
    }

    SAFE_DELETE(tc);
    
    //dynamic ability builder
    vector<string> splitDynamic = parseBetween(s, "dynamicability<!", "!>");
    if (splitDynamic.size())
    {
        string s1 = splitDynamic[1];
        int type = 0;
        int effect = 0;
        int who = 0;
        int amountsource = 0;

        //source
        for (size_t i = 0; i < sizeof(kDynamicSourceIds)/sizeof(kDynamicSourceIds[0]); ++i)
        {
            size_t abilityamountsource = s1.find(kDynamicSourceKeywords[i]);
            if (abilityamountsource != string::npos)
            {
                amountsource = kDynamicSourceIds[i];
                break;
            }
        }

        //main variable or type
        for (size_t i = 0; i < sizeof(kDynamicTypeIds)/sizeof(kDynamicTypeIds[0]); ++i)
        {
            size_t abilitytype = s1.find(kDynamicTypeKeywords[i]);
            if (abilitytype != string::npos)
            {
                type = kDynamicTypeIds[i];
                break;
            }
        }

        //effect
        for (size_t i = 0; i < sizeof(kDynamicEffectIds)/sizeof(kDynamicEffectIds[0]); ++i)
        {
            size_t abilityeffect = s1.find(kDynamicEffectKeywords[i]);
            if (abilityeffect != string::npos)
            {
                effect = kDynamicEffectIds[i];
                break;
            }
        }

        //target
        for (size_t i = 0; i < sizeof(kDynamicWhoIds)/sizeof(kDynamicWhoIds[0]); ++i)
        {
            size_t abilitywho = s1.find(kDynamicWhoKeywords[i]);
            if (abilitywho != string::npos)
            {
                who = kDynamicWhoIds[i];
                break;
            }
        }

        string sAbility = splitDynamic[2];
        MTGAbility * stored = NULL;
        if(!sAbility.empty())
            stored = parseMagicLine(sAbility, id, spell, card);

        MTGAbility * a = NEW AADynamic(observer, id, card, target,type,effect,who,amountsource,stored);
        a->oneShot = 1;
        return a;
   }

    //flip a coin
    const size_t later = s.find("phaseaction["); //"phaseaction[combatends] flipacoin .." (Fickle Efreet): the coin is for then
    MTGAbility * coin = later == string::npos || later > s.find("flipacoin ") ? parseCoin(s, id, card, target) : NULL;
    if (coin)
        return coin;

    //roll a d4 die
    vector<string> splitRollD4 = parseBetween(s, "rolld4 ", " rolld4end");
    if (splitRollD4.size())
    {
        string a1 = splitRollD4[1];
        int userchoice = 0;
        if(a1[0] >= 48 && a1[0] <= 57){
            userchoice = (a1[0] - 48);
            a1 = a1.substr(2);
        }
        MTGAbility * a = NEW GenericRollDie(observer, id, card, target, a1, NULL, userchoice, 4);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //roll a d6 die
    vector<string> splitRollD6 = parseBetween(s, "rolld6 ", " rolld6end");
    if (splitRollD6.size())
    {
        string a1 = splitRollD6[1];
        int userchoice = 0;
        if(a1[0] >= 48 && a1[0] <= 57){
            userchoice = (a1[0] - 48);
            a1 = a1.substr(2);
        }
        MTGAbility * a = NEW GenericRollDie(observer, id, card, target, a1, NULL, userchoice, 6);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //roll a d8 die
    vector<string> splitRollD8 = parseBetween(s, "rolld8 ", " rolld8end");
    if (splitRollD8.size())
    {
        string a1 = splitRollD8[1];
        int userchoice = 0;
        if(a1[0] >= 48 && a1[0] <= 57){
            userchoice = (a1[0] - 48);
            a1 = a1.substr(2);
        }
        MTGAbility * a = NEW GenericRollDie(observer, id, card, target, a1, NULL, userchoice, 8);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //roll a d10 die
    vector<string> splitRollD10 = parseBetween(s, "rolld10 ", " rolld10end");
    if (splitRollD10.size())
    {
        string a1 = splitRollD10[1];
        int userchoice = 0;
        if(a1[0] >= 48 && a1[0] <= 57){
            if(a1[1] >= 48 && a1[1] <= 57){
                userchoice = (a1[0] - 48)*10 + (a1[1] - 48);
                a1 = a1.substr(3);
            } else {
                userchoice = (a1[0] - 48);
                a1 = a1.substr(2);
            }
        }
        MTGAbility * a = NEW GenericRollDie(observer, id, card, target, a1, NULL, userchoice, 10);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //roll a d12 die
    vector<string> splitRollD12 = parseBetween(s, "rolld12 ", " rolld12end");
    if (splitRollD12.size())
    {
        string a1 = splitRollD12[1];
        int userchoice = 0;
        if(a1[0] >= 48 && a1[0] <= 57){
            if(a1[1] >= 48 && a1[1] <= 57){
                userchoice = (a1[0] - 48)*10 + (a1[1] - 48);
                a1 = a1.substr(3);
            } else {
                userchoice = (a1[0] - 48);
                a1 = a1.substr(2);
            }
        }
        MTGAbility * a = NEW GenericRollDie(observer, id, card, target, a1, NULL, userchoice, 12);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //roll a d20 die
    vector<string> splitRollD20 = parseBetween(s, "rolld20 ", " rolld20end");
    if (splitRollD20.size())
    {
        string a1 = splitRollD20[1];
        int userchoice = 0;
        if(a1[0] >= 48 && a1[0] <= 57){
            if(a1[1] >= 48 && a1[1] <= 57){
                userchoice = (a1[0] - 48)*10 + (a1[1] - 48);
                a1 = a1.substr(3);
            } else {
                userchoice = (a1[0] - 48);
                a1 = a1.substr(2);
            }
        }
        MTGAbility * a = NEW GenericRollDie(observer, id, card, target, a1, NULL, userchoice, 20);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //Phase based actions  
    found = s.find("phaseaction");
    if (found != string::npos)
    {
        //The and!( )! part was lifted out above, but it belongs to the DELAYED effect: put it back so the
        //phase action parses it when it fires (warp: "moveto(exile) and!( grant cast-from-exile )!").
        size_t emptyAnd = s.find("and!()!");
        if (storedAndAbility.size() && emptyAnd != string::npos && emptyAnd > found)
        {
            s.replace(emptyAnd, 7, "and!(" + storedAndAbility + ")!");
            storedAndAbility.clear();
        }
        //Same for a transforms((...)) or ability$!...!$ body lifted out at the top: without it the delayed
        //effect fired as an empty transforms(()) (warp's exile kept the card uncastable).
        size_t emptyTr = s.find("transforms(())", found);
        if (storedString.size() && emptyTr != string::npos)
        {
            s.insert(emptyTr + 12, storedString);
            storedString.clear();
        }
        size_t emptyAb = s.find("ability$!!$", found);
        if (storedAbilityString.size() && emptyAb != string::npos)
        {
            s.insert(emptyAb + 9, storedAbilityString);
            storedAbilityString.clear();
        }
        return parsePhaseActionAbility(s,card,spell,target,restrictions,id);
    }

    //may pay ability
    vector<string> splitMayPaysub = parseBetween(s, "pay[[","]]", true);
    if (splitMayPaysub.size())
    {
        //Spend the stored payload, as for pay( above.
        string payString = storedPayString;
        storedPayString.clear();
        GenericPaidAbility * a = NEW GenericPaidAbility(observer, id, card, target,newName,castRestriction,splitMayPaysub[1],payString,asAlternate);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //Upkeep Cost
    found = s.find("upcost");
    if (found != string::npos)
    {
       return AbilityFactory::parseUpkeepAbility(s,card,spell,restrictions,id);
    }

    //ninjutsu
    found = s.find("ninjutsu");
    if (found != string::npos)
    {
        MTGAbility * a = NEW ANinja(observer, id, card, target, true);
        a->oneShot = 1;
        return a;
    }

    //readytofight
    found = s.find("readytofight");
    if (found != string::npos)
    {
        MTGAbility * a = NEW ANinja(observer, id, card, target, false);
        a->oneShot = 1;
        return a;
    }

    //combat removal
    found = s.find("removefromcombat");
    if (found != string::npos)
    {
        MTGAbility * a = NEW ACombatRemoval(observer, id, card, target, s.find("removefromcombat(undo)") != string::npos);
        a->oneShot = 1;
        return a;
    }

    //gain control until source is untapped or leaves battlefield
    found = s.find("shackle");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AShackleWrapper(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

    //grant ability until source is untapped or leaves battlefield
    found = s.find("grant ");
    if (found != string::npos)
    {
        MTGAbility * toGrant = parseMagicLine(storedAbilityString, id, spell, card);
        MTGAbility * a = NEW AGrantWrapper(observer, id, card, target,toGrant);
        a->oneShot = 1;
        return a;
    }

   //momentary blink
    found = s.find("(blink)");
    if (found != string::npos)
    {
        bool ueoteffect = (s.find("(blink)ueot") != string::npos);
        bool forsource = (s.find("(blink)forsrc") != string::npos);
        bool blinkhand = (s.find("hand(blink)") != string::npos);
        size_t returnAbility = s.find("return(");
        string sAbility = s.substr(returnAbility + 7);
        MTGAbility * stored = NULL;
        if(!sAbility.empty())
        {
            stored = parseMagicLine(sAbility, id, spell, card);
        }
        ABlinkGeneric * a = NEW ABlinkGeneric(observer, id, card, target,ueoteffect,forsource,blinkhand,stored);
        a->ability->untilItLeaves = s.find("(blink)forsrcuntil") != string::npos;
        a->oneShot = 1;
        return a;
    }

    // Fizzle (counterspell...) and put to zone or Move spell to zone
    // This should always be above "fizzle" section
    vector<string> splitFizzle = parseBetween(s, "spellmover(", ")");
    if (!splitFizzle.size())
        splitFizzle = parseBetween(s, "fizzleto(", ")");
    if (splitFizzle.size())
    {
        // currently only hand, exile and library are supported
        string zone = splitFizzle[1];
        ActionStack::FizzleMode fizzleMode = ActionStack::PUT_IN_GRAVEARD;
        if (zone == "hand")
        {
            fizzleMode = ActionStack::PUT_IN_HAND;
        } else if (zone == "exile")
        {
            fizzleMode = ActionStack::PUT_IN_EXILE;
        }  else if (zone == "exileimp")
        {
            fizzleMode = ActionStack::PUT_IN_EXILE_IMPRINT;
        } else if (zone == "librarytop")
        {
            fizzleMode = ActionStack::PUT_IN_LIBRARY_TOP;
        } else if (zone == "librarysecond")
        {
            fizzleMode = ActionStack::PUT_IN_LIBRARY_SECOND;
        } else if (zone == "librarybottom")
        {
            fizzleMode = ActionStack::PUT_IN_LIBRARY_BOTTOM;
        }
        Spell * starget = NULL;
        if (spell)
            starget = spell->getNextSpellTarget();
        AAFizzler * a = NEW AAFizzler(observer, id, card, starget);
        a->fizzleMode = fizzleMode;
        a->spellMover = (s.find("spellmover(") != string::npos);
        a->oneShot = 1;
        return a;
    }

    //Fizzle (counterspell...)
    found = s.find("fizzle");
    if (found != string::npos && s.find("nofizzle") == string::npos) //Fix to allow adding nofizzle ability to cards which originally have not (e.g. with transforms or lord keywords)
    {
        Spell * starget = NULL;
        if (spell)
            starget = spell->getNextSpellTarget();
        MTGAbility * a = NEW AAFizzler(observer, id, card, starget);
        a->oneShot = 1;
        return a;
    }

    //Describes a player target in many abilities
    int who = TargetChooser::UNSET;
    if (s.find(" controller") != string::npos)
        who = TargetChooser::CONTROLLER;
    if (s.find(" opponent") != string::npos)
        who = TargetChooser::OPPONENT;
    if (s.find(" targetcontroller") != string::npos)
        who = TargetChooser::TARGET_CONTROLLER;
    if (s.find(" targetedplayer") != string::npos)
        who = TargetChooser::TARGETED_PLAYER;
    if (s.find(" owner") != string::npos)
        who = TargetChooser::OWNER;
    if (s.find(" targetowner") != string::npos)
        who = TargetChooser::TARGET_OWNER;

    //ability creator the target has to do the ability.
    if(s.find("ability$") != string::npos)
    {
        if (storedAbilityString.size())
        {
            vector<string> splitName = parseBetween(storedAbilityString, "name(", ")");
            //A menu body ("choice name(Odd) ... _ choice name(Even) ...") keeps its first name(:
            //it is the first option's label. Taking it out left that option showing its raw
            //text (Twins of Discord's "cantblock", John's scenarios 16 and 17). The ability
            //itself is still called by that name, as before.
            size_t firstChar = storedAbilityString.find_first_not_of(" ");
            bool menuBody = firstChar != string::npos && storedAbilityString.find("choice ") == firstChar;
            if (splitName.size())
            {
                newName = splitName[1];
                if (!menuBody)
                {
                    storedAbilityString = splitName[0];
                    storedAbilityString.append(splitName[2]);
                }
                //we erase the name section from the string to avoid 
                //accidently building an mtg ability with the text meant for menuText.
            }
            ATargetedAbilityCreator * abl = NEW ATargetedAbilityCreator(observer, id, card,target, NULL,newName, storedAbilityString, who);
            abl->oneShot = 1;
            storedString.clear();
            storedAbilityString.clear();
            return abl;
        }
    }
    //livingweapon (used for token below)
    bool aLivingWeapon = (s.find("livingweapon") != string::npos);

    //Token creator. Name, type, p/t, abilities
    vector<string> splitToken = parseBetween(s, "token(", ")");
    if (splitToken.size())
    {
        WParsedInt * multiplier = NULL;
        size_t star = s.find("*");
        string starfound = "";
        if (star != string::npos)
        {
            starfound = s.substr(star + 1);
            size_t starEnd= starfound.find_first_of(" ");
            starfound = starfound.substr(0,starEnd);
            multiplier = NEW WParsedInt(starfound, spell, card);
        }
        replace(splitToken[1].begin(), splitToken[1].end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using token keyword inside transforms)
        int tokenId = atoi(splitToken[1].c_str());
        MTGCardInstance * creator = NULL;
        if(card  && card->name.empty() && card->storedSourceCard) // Fix for token creation inside ability$!!$ keyword.
            creator = card->storedSourceCard;
        else
            creator = card;
        if (tokenId)
        {
            MTGCard * safetycard = MTGCollection()->getCardById(tokenId);
            if (!safetycard) //Error, card not foudn in DB
                return NEW ATokenCreator(observer, id, creator, target, NULL, "ID NOT FOUND", "ERROR ID", 0, 0, "", "", NULL, 0);

            ATokenCreator * tok = NEW ATokenCreator(observer, id, creator, target, NULL, tokenId, starfound, multiplier, who);
            tok->oneShot = 1;
            //Only the inline form read battleready before, so a registered token could not enter
            //tapped and attacking - Fire Navy Trebuchet needed both that and its art (John, 2026-09-23).
            if (s.find("battleready") != string::npos)
                tok->battleReady = true;
            if (s.find("attachtoit") != string::npos)
            {
                tok->attachToIt = true;
                tok->attachTarget = target;
            }
            //andability
            if(storedAndAbility.size())
            {
                string stored = storedAndAbility;
                storedAndAbility.clear();
                ((ATokenCreator*)tok)->andAbility = parseMagicLine(stored, id, spell, card);
            }
            return tok;
        }
        string tokenDesc = splitToken[1];
        vector<string> tokenParameters = split(tokenDesc, ',');
        string sabilities = "";
        //lets try finding a token by card name.
        if (splitToken[1].size() && (tokenParameters.size() ==1||tokenParameters.size() ==2))
        {
            string cardName = splitToken[1];
            size_t triggerpos = cardName.find(",notrigger");
            if(triggerpos != string::npos){
                cardName.replace(triggerpos, 10, ""); // To allow the usage of notrigger even with named token (e.g. Academy Manufactor)
                sabilities = "notrigger";
            }
            MTGCard * safetycard = MTGCollection()->getCardByName(cardName);
            if (safetycard) //lets try constructing it then,we didnt find it by name
            {
                ATokenCreator * tok = NEW ATokenCreator(observer, id, creator, target, NULL, cardName, starfound, multiplier, who);
                tok->oneShot = 1;
                if (s.find("battleready") != string::npos)
                    tok->battleReady = true;
                if(!sabilities.empty())
                    tok->sabilities = sabilities;
                //andability
                if(storedAndAbility.size())
                {
                    string stored = storedAndAbility;
                    storedAndAbility.clear();
                    ((ATokenCreator*)tok)->andAbility = parseMagicLine(stored, id, spell, card);
                }
                return tok;
            }
        }
        if (tokenParameters.size() < 3)
        {
            DebugTrace("incorrect Parameters for Token" << tokenDesc);
            return NULL;
        }
        string sname = tokenParameters[0];
        string stypes = tokenParameters[1];
        string spt = tokenParameters[2];
        string cID = "";
        //reconstructing string abilities from the split version,
        // then we re-split it again in the token constructor,
        // this needs to be improved
        sabilities = (tokenParameters.size() > 3)? tokenParameters[3] : "";
        for (size_t i = 4; i < tokenParameters.size(); ++i)
        {
            sabilities.append(",");
            sabilities.append(tokenParameters[i]);
        }
        //A token with no colour/abilities field ("token(Name,Types,P/T,tnum.=N)") has tnum. first.
        if(sabilities.find("tnum.") == 0)
            sabilities = "," + sabilities;
        if(sabilities.find(",tnum.") != string::npos)
        {
            size_t begins = sabilities.find(",tnum.");
            cID = sabilities.substr(begins+6);
            sabilities = cReplaceString(sabilities,",tnum."+cID,"");
        }
        int value = 0;
        if (spt.find("xx/xx") != string::npos)
            value = card->X / 2;
        else if (spt.find("x/x") != string::npos)
            value = card->X;

        int power, toughness;
        parsePowerToughness(spt, &power, &toughness);
        
        ATokenCreator * tok = NEW ATokenCreator(
            observer, id, creator, target, NULL, sname, stypes, power + value, toughness + value,
            sabilities, starfound, multiplier, who, aLivingWeapon, spt, cID);
        tok->oneShot = 1;
        if(aLivingWeapon)
            tok->forceDestroy = 1;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((ATokenCreator*)tok)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return tok;  
    }

    //Alternative Token creator. Name, type, p/t, abilities - uses ":" as delimeter
    vector<string> makeToken = parseBetween(s, "create(", ")");
    if (makeToken.size())
    {
        WParsedInt * multiplier = NULL;
        size_t myMultiplier = s.find("*");
        string myMultiplierfound = "";
        if (myMultiplier != string::npos)
        {
            myMultiplierfound = s.substr(myMultiplier + 1);
            size_t myMultiplierEnd= myMultiplierfound.find_first_of(" ");
            myMultiplierfound = myMultiplierfound.substr(0,myMultiplierEnd);
            multiplier = NEW WParsedInt(myMultiplierfound, spell, card);
        }

        MTGCardInstance * creator = NULL;
        if(card  && card->name.empty() && card->storedSourceCard) // Fix for token creation inside ability$!!$ keyword.
            creator = card->storedSourceCard;
        else
            creator = card;

        int mytokenId = atoi(makeToken[1].c_str());
        if (mytokenId)
        {
            MTGCard * mysafetycard = MTGCollection()->getCardById(mytokenId);
            if (!mysafetycard) //Error, card not foudn in DB
                return NEW ATokenCreator(observer, id, creator, target, NULL, "ID NOT FOUND", "ERROR ID", 0, 0, "", "", NULL, 0);

            ATokenCreator * mtok = NEW ATokenCreator(observer, id, creator, target, NULL, mytokenId, myMultiplierfound, multiplier, who);
            mtok->oneShot = 1;
            //andability
            if(storedAndAbility.size())
            {
                string stored = storedAndAbility;
                storedAndAbility.clear();
                ((ATokenCreator*)mtok)->andAbility = parseMagicLine(stored, id, spell, card);
            }
            return mtok;
        }
        
        string tokenDesc = makeToken[1];
        vector<string> tokenParameters = split(tokenDesc, ':');
        //lets try finding a token by card name.
        if (makeToken[1].size() && tokenParameters.size() ==1)
        {
            string cardName = makeToken[1];
            MTGCard * mysafetycard = MTGCollection()->getCardByName(cardName);
            if (mysafetycard) //lets try constructing it then,we didnt find it by name
            {
                ATokenCreator * mtok = NEW ATokenCreator(observer, id, creator, target, NULL, cardName, myMultiplierfound, multiplier, who);
                mtok->oneShot = 1;
                //andability
                if(storedAndAbility.size())
                {
                    string stored = storedAndAbility;
                    storedAndAbility.clear();
                    ((ATokenCreator*)mtok)->andAbility = parseMagicLine(stored, id, spell, card);
                }
                return mtok;
            }
        }
        if (tokenParameters.size() < 3)
        {
            DebugTrace("incorrect Parameters for Token" << tokenDesc);
            return NULL;
        }
        string sname = tokenParameters[0];
        string stypes = tokenParameters[1];
        string spt = tokenParameters[2];
        string cID = "";
        //reconstructing string abilities from the split version,
        // then we re-split it again in the token constructor,
        // this needs to be improved
        string sabilities = (tokenParameters.size() > 3)? tokenParameters[3] : "";
        for (size_t i = 4; i < tokenParameters.size(); ++i)
        {
            sabilities.append(",");
            sabilities.append(tokenParameters[i]);
        }
        //A token with no colour/abilities field ("token(Name,Types,P/T,tnum.=N)") has tnum. first.
        if(sabilities.find("tnum.") == 0)
            sabilities = "," + sabilities;
        if(sabilities.find(",tnum.") != string::npos)
        {
            size_t begins = sabilities.find(",tnum.");
            cID = sabilities.substr(begins+6);
            sabilities = cReplaceString(sabilities,",tnum."+cID,"");
        }
        int value = 0;
        if (spt.find("xx/xx") != string::npos)
            value = card->X / 2;
        else if (spt.find("x/x") != string::npos)
            value = card->X;

        int power, toughness;
        parsePowerToughness(spt, &power, &toughness);
        
        ATokenCreator * mtok = NEW ATokenCreator(
            observer, id, creator, target, NULL, sname, stypes, power + value, toughness + value,
            sabilities, myMultiplierfound, multiplier, who, aLivingWeapon, spt, cID);
        mtok->oneShot = 1;
        if(aLivingWeapon)
            mtok->forceDestroy = 1;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((ATokenCreator*)mtok)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return mtok;  
    }

    //Equipment
    found = s.find("equip");
    if (found != string::npos)
    {
        if ((s.find("equipment") == string::npos) && (s.find("equipped") == string::npos)) // Fix a bug on parser when reading the substring "equip" with a different meaning.
            return NEW AEquip(observer, id, card);
    }

    //Reconfiguration
    found = s.find("reconfigure");
    if (found != string::npos)
    {
        AEquip* a = NEW AEquip(observer, id, card);
        a->isReconfiguration = true;
        return a;
    }

    // TODO: deprecate this ability in favor of retarget
    //Equipment (attach)
    found = s.find("attach");
    if (found != string::npos)
    {
        return NEW AEquip(observer, id, card, 0, ActivatedAbility::NO_RESTRICTION);
    }

    //MoveTo Move a card from a zone to another
    vector<string> splitMove = parseBetween(s, "moveto(", ")");
    if (splitMove.size())
    {
        //hack for http://code.google.com/p/wagic/issues/detail?id=120
        //We assume that auras don't move their own target...
        if (card->hasType(Subtypes::TYPE_AURA))
            target = card;

        MTGAbility * a = NEW AAMover(observer, id, card, target, splitMove[1],newName);
        a->oneShot = true;
        ((AAMover*)a)->necro = s.find("hiddenmoveto") != string::npos?true:false;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAMover*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //random mover
     vector<string> splitRandomMove = parseBetween(s, "moverandom(", ")");
    if (splitRandomMove.size())
    {
         vector<string> splitfrom = parseBetween(splitRandomMove[2], "from(", ")");
         vector<string> splitto = parseBetween(splitRandomMove[2], "to(", ")");
         if(!splitfrom.size() || !splitto.size())
             return NULL;
         MTGAbility * a = NEW AARandomMover(observer, id, card, target, splitRandomMove[1],splitfrom[1],splitto[1]);
         a->oneShot = true;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AARandomMover*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
         return a;
    }

    //put a card in a specifc position of owners library from the top
    vector<string> splitPlaceFromTop = parseBetween(s, "placefromthetop(", ")");
    if (splitPlaceFromTop.size())
    {
        int position = 0;
        WParsedInt* parser = NEW WParsedInt(splitPlaceFromTop[1], card);
        if(parser){
            position = parser->intValue;
            SAFE_DELETE(parser);
        }
        MTGAbility * a = NEW AALibraryPosition(observer, id, card, target, NULL, position);
        a->oneShot = 1;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AALibraryBottom*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //put a card on bottom of library
    found = s.find("bottomoflibrary");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AALibraryBottom(observer, id, card, target);
        a->oneShot = 1;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AALibraryBottom*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //atrandom(<cards>) <effect>: the effect hits one matching permanent chosen at random (Yule Ooze).
    //Before "destroy", which would otherwise catch "atrandom(...) destroy".
    vector<string> splitAtRandom = parseBetween(s, "atrandom(", ")");
    if (splitAtRandom.size())
    {
        string rest = splitAtRandom[2];
        while (rest.size() && rest[0] == ' ')
            rest = rest.substr(1);
        MTGAbility * eff = parseMagicLine(rest, id, spell, card);
        if (!eff)
            return NULL;
        MTGAbility * a = NEW AAAtRandom(observer, id, card, splitAtRandom[1], eff);
        a->oneShot = true;
        a->canBeInterrupted = false;
        return a;
    }

    //redirectstack(activated) - change the target of an activated ability with a single target
    //(the player picks it); redirectstack(any:tothis) - change a target of a spell or ability to
    //this card; redirectstack(ability:tothis) - the same, for the nearest ability only. With a
    //target(*|stack) in the line, the targeted spell is the one changed. See AARedirectStack. Here, before keywords the line also contains ("stack").
    vector<string> splitRedirect = parseBetween(s, "redirectstack(", ")");
    if (splitRedirect.size())
    {
        string args = splitRedirect[1];
        int kind = args.find("activated") != string::npos ? 1 : args.find("ability") != string::npos ? 2 : 0;
        bool toSource = args.find("tothis") != string::npos;
        MTGAbility * a = NEW AARedirectStack(observer, id, card, kind, toSource, kind == 1);
        a->oneShot = true;
        return a;
    }

    //grantharmonize - the target card gains harmonize until end of turn at its mana cost
    //(Songcrafter Mage). See AAGrantHarmonize and MTGTempHarmonizeRule.
    if (s.find("grantharmonize") != string::npos)
    {
        MTGAbility * a = NEW AAGrantHarmonize(observer, id, card, target);
        a->oneShot = true;
        return a;
    }

    //shiftauras - target permanent's Auras move to another permanent with the same controller
    //(Glamer Spinners). See AAShiftAuras.
    if (s.find("shiftauras") != string::npos)
    {
        MTGAbility * a = NEW AAShiftAuras(observer, id, card, target);
        a->oneShot = true;
        return a;
    }

    //addcounterkind - a counter of a kind on one of your permanents onto the target, if it has
    //none of that kind (Aven Courier). See AAAddCounterKind.
    if (s.find("addcounterkind") != string::npos)
    {
        MTGAbility * a = NEW AAAddCounterKind(observer, id, card, target);
        a->oneShot = true;
        return a;
    }

    //reselectattack - target attacking creature attacks the defending player or one of their
    //planeswalkers, picked as it resolves (Portal Mage). See AAReselectAttack.
    if (s.find("reselectattack") != string::npos)
    {
        MTGAbility * a = NEW AAReselectAttack(observer, id, card, target);
        a->oneShot = true;
        return a;
    }

    //Counter an ability on the stack (AAStifleAbility). Before "fizzle", "destroy" and "copy".
    vector<string> splitStifle = parseBetween(s, "stifleability(", ")");
    if (splitStifle.size())
    {
        vector<string> parts = split(splitStifle[1], ':');
        string kindStr = parts.size() ? parts[0] : "any";
        int kind = (kindStr == "activated") ? 1 : (kindStr == "triggered") ? 2 : 0;
        bool destroySource = false;
        string types = "";
        for (size_t k = 1; k < parts.size(); k++)
        {
            if (parts[k] == "destroy")
                destroySource = true;
            else
                types = parts[k];
        }
        TargetChooser * sourceTc = NULL;
        if (types.size())
        {
            if (types.find("|") == string::npos)
                types.append("|*");
            TargetChooserFactory tcf(observer);
            sourceTc = tcf.createTargetChooser(types, card);
            if (!sourceTc)
                return NULL;
            sourceTc->targetter = NULL;
        }
        return NEW AAStifleAbility(observer, id, card, kind, sourceTc, destroySource);
    }

    //Copy an ability on the stack (AADuplicateAbility). Before "copy" below, which would match it.
    vector<string> splitDupAbility = parseBetween(s, "duplicateability(", ")");
    if (splitDupAbility.size())
    {
        string spec = splitDupAbility[1];
        string kindStr = spec, types = "", countStr = "";
        size_t c1 = spec.find(":");
        if (c1 != string::npos)
        {
            kindStr = spec.substr(0, c1);
            string rest = spec.substr(c1 + 1);
            size_t c2 = rest.rfind(":");
            types = (c2 != string::npos) ? rest.substr(0, c2) : rest;
            countStr = (c2 != string::npos) ? rest.substr(c2 + 1) : "";
        }
        int kind = (kindStr == "activated") ? 1 : (kindStr == "triggered") ? 2 : 0;
        TargetChooser * sourceTc = NULL;
        if (types.size())
        {
            if (types.find("|") == string::npos)
                types.append("|*");
            TargetChooserFactory tcf(observer);
            sourceTc = tcf.createTargetChooser(types, card);
            if (!sourceTc)
                return NULL;
            sourceTc->targetter = NULL;
        }
        int times = 1;
        if (countStr.size())
        {
            WParsedInt * w = NEW WParsedInt(countStr, NULL, card);
            times = w->getValue();
            SAFE_DELETE(w);
        }
        return NEW AADuplicateAbility(observer, id, card, kind, sourceTc, times);
    }

    //Copy a target
    found = s.find("copy");
    if (found != string::npos)
    {
        string options = "";
        vector<string> splitOptions = parseBetween(s, "options(", ")");
        if (splitOptions.size())
        {
            options = splitOptions[1];
        }
        MTGAbility * a = NEW AACopier(observer, id, card, target, NULL, options);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        ((AACopier*)a)->isactivated = activated;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AACopier*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //imprint
    found = s.find("imprint");
    if (found != string::npos)
    {
        if (s.find("imprintedcard") == string::npos)
        {
            MTGAbility * a = NEW AAImprint(observer, id, card, target);
            a->oneShot = 1;
            ((AAImprint*)a)->faceDown = s.find("facedown") != string::npos;
            //andability
            if(storedAndAbility.size())
            {
                string stored = storedAndAbility;
                storedAndAbility.clear();
                ((AAImprint*)a)->andAbility = parseMagicLine(stored, id, spell, card);
            }
            return a;
        }
    }

    //haunt a creature
    found = s.find("haunt");
    if (found != string::npos)
    {
        if (s.find("haunted") == string::npos)
        {
            MTGAbility * a = NEW AAHaunt(observer, id, card, target);
            a->oneShot = 1;
            //andability
            if(storedAndAbility.size())
            {
                string stored = storedAndAbility;
                storedAndAbility.clear();
                ((AAHaunt*)a)->andAbility = parseMagicLine(stored, id, spell, card);
            }
            return a;
        }
    }

    //train a creature
    found = s.find("dotrain");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AATrain(observer, id, card, target);
        a->oneShot = 1;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AATrain*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Conjure a card
    found = s.find("conjure");
    if (found != string::npos)
    {
        replace(s.begin(), s.end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using conjure keyword inside transforms)
        string cardName = "";
        vector<string> splitCard = parseBetween(s, "cards(", ")");
        if (splitCard.size())
        {
            cardName = splitCard[1];
        }
        if(cardName == "myname")
            cardName = card->name; // Added to refer the orginal source card name (e.g. "Clone Crafter").
        string cardZone = "";
        vector<string> splitZone = parseBetween(s, "zone(", ")");
        if (splitZone.size())
        {
            cardZone = splitZone[1];
        }
        MTGAbility * a = NEW AAConjure(observer, id, card, target, NULL, cardName, cardZone);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAConjure*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //foretell
    found = s.find("doforetell");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAForetell(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

    //phaseout
    found = s.find("phaseout");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAPhaseOut(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

    //manifest, and cloak (MKM: manifest with ward {2})
    found = s.find("manifest");
    bool cloak = (found == string::npos && s.find("cloak") != string::npos);
    if (found != string::npos || cloak)
    {//for cloudform, rageform and lightform
        bool withenchant = s.find("withenchant") != string::npos;
        MTGAbility * a = NEW AManifest(observer, id, card, target);
        ((AManifest*)a)->cloak = cloak;
        ((AManifest*)a)->forSourceController = (s.find("manifestmine") != string::npos);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AManifest*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        if(withenchant)
            ((AManifest*)a)->withenchant = true;
        return a;
    }
    //exert
    found = s.find("exert");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AExert(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AExert*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }
    //provoke
    found = s.find("provoke");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AProvoke(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AProvoke*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }
    //setblocker
    found = s.find("setblocker");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AProvoke(observer, id, card, target);
        a->oneShot = 1;
        ((AProvoke*)a)->setblocker = true;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AProvoke*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //clone
    found = s.find("clone");
    if (found != string::npos)
    {
        string with = "";
        string types = "";
        string options = "";
        replace(s.begin(), s.end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using clone keyword inside transforms)
        vector<string> splitWith = parseBetween(s, "with(", ")");
        if (splitWith.size())
        {
            with = splitWith[1];
        }
        vector<string> splitTypes = parseBetween(s, "addtype(", ")");
        if (splitTypes.size())
        {
            types = splitTypes[1];
        }
        vector<string> splitOptions = parseBetween(s, "options(", ")");
        if (splitOptions.size())
        {
            options = splitOptions[1];
        }
        MTGAbility * a = NEW AACloner(observer, id, card, target, 0, who, with, types, options);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AACloner*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Bury, destroy, sacrifice, reject(discard)
    if (s.find("bury") != string::npos)
    {
        MTGAbility *a = NEW AABuryCard(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AABuryCard*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    if (s.find("destroy") != string::npos)
    {
        MTGAbility * a = NEW AADestroyCard(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AADestroyCard*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //"sacrifice" must be the keyword, not part of "sacrificed": the counters psacrificedcount and
    //osacrificedcount contain it, so Sawblade Skinripper's damage:psacrificedcount became a SACRIFICE
    //of its target - itself with no target, a Player read as a card (crash) when aimed at one
    //(John, scenario, 2026-10-15).
    bool sacrificeKeyword = false;
    for (size_t at = s.find("sacrifice"); at != string::npos; at = s.find("sacrifice", at + 1))
        if (at + 9 >= s.size() || s[at + 9] != 'd')
            sacrificeKeyword = true;
    if (sacrificeKeyword || s.find("exploits") != string::npos)
    {
        MTGAbility *a = NEW AASacrificeCard(observer, id, card, target);
        a->oneShot = 1;
        ((AASacrificeCard*)a)->isExploited = (s.find("exploits") != string::npos)?true:false; // added to allow the Exploit trigger.
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AASacrificeCard*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    if (s.find("reject") != string::npos)
    {
        MTGAbility *a = NEW AADiscardCard(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AADiscardCard*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //cast a card without paying it's manacost
    vector<string> splitCastCard = parseBetween(s, "castcard(", ")");
    if (splitCastCard.size())
    {
        string builtHow = splitCastCard[1];
        bool withRestrictions = splitCastCard[1].find("restricted") != string::npos;
        bool asCopy = splitCastCard[1].find("copied") != string::npos;
        bool asNormal = splitCastCard[1].find("normal") != string::npos;
        bool asNormalMadness = splitCastCard[1].find("madness") != string::npos;
        bool sendNoEvent = splitCastCard[1].find("noevent") != string::npos;
        bool putinplay = splitCastCard[1].find("putinplay") != string::npos;
        bool alternative = splitCastCard[1].find("alternative") != string::npos;
        bool flashback = splitCastCard[1].find("flashback") != string::npos;
        bool flipped = splitCastCard[1].find("flipped") != string::npos;
        string nameCard = "";
        if(splitCastCard[1].find("named!:") != string::npos)
        {
            vector<string> splitCastName = parseBetween(splitCastCard[1], "named!:", ":!");
            if(splitCastName.size())
            {
                nameCard = splitCastName[1];
            }
        }
        int kicked = 0;
        if(splitCastCard[1].find("kicked!:") != string::npos)
        {
            vector<string> splitCastKicked = parseBetween(splitCastCard[1], "kicked!:", ":!");
            if(splitCastKicked.size())
            {
                WParsedInt * val = NEW WParsedInt(splitCastKicked[1], NULL, card);
                kicked = val->getValue();
            }
        }
        int costx = 0;
        if(splitCastCard[1].find("costx!:") != string::npos)
        {
            vector<string> splitCastCostX = parseBetween(splitCastCard[1], "costx!:", ":!");
            if(splitCastCostX.size())
            {
                WParsedInt * val = NEW WParsedInt(splitCastCostX[1], NULL, card);
                costx = val->getValue();
            }
        }
        MTGAbility *a = NEW AACastCard(observer, id, card, target, withRestrictions, asCopy, asNormal, nameCard, newName, sendNoEvent, putinplay, asNormalMadness, alternative, kicked, costx, flipped, flashback);
        a->oneShot = false;
        if(splitCastCard[1].find("spreadto!:") != string::npos)
        {
            vector<string> splitCopyEach = parseBetween(splitCastCard[1], "spreadto!:", ":!");
            if(splitCopyEach.size())
                ((AACastCard*)a)->spreadTo = splitCopyEach[1];
        }
        if(splitCastCard[1].find("trigger[to]") != string::npos)
        {
            a->setActionTC(NEW TriggerTargetChooser(observer, WEvent::TARGET_TO));
        }
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AACastCard*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        MTGCardInstance * _target = NULL;
        if (spell)
            _target = spell->getNextCardTarget();
        if(!_target)
            _target = target;
        a->target = _target;
        return a;
    }

    bool oneShot = false;
    bool forceForever = false;
    bool untilYourNextTurn = false;
    bool untilYourNextEndTurn = false;
    found = s.find("ueot");
    if (found != string::npos)
        forceUEOT = true;
    found = s.find("oneshot");
    if (found != string::npos)
        oneShot = true;
    found = s.find("forever");
    if (found != string::npos)
        forceForever = true;
    found = s.find("uynt");
    if (found != string::npos)
        untilYourNextTurn = true;
    found = s.find("uent");
    if (found != string::npos)
        untilYourNextEndTurn = true;
    //Prevent Damage
    const string preventDamageKeywords[] = { "preventallcombatdamage", "preventallnoncombatdamage", "preventalldamage", "preventpart(", "fog" };
    const int preventDamageTypes[] = {0, 2, 1, 1, 0}; //TODO enum ?
    const bool preventDamageForceOneShot[] = { false, false, false, false, true };

    for (size_t i = 0; i < sizeof(preventDamageTypes)/sizeof(preventDamageTypes[0]); ++i)
    {
        found = s.find(preventDamageKeywords[i]);
        if (found != string::npos)
        {
            string to = "";
            string from = "";

            vector<string> splitTo = parseBetween(s, "to(", ")");
            if (splitTo.size())
                to = splitTo[1];

            vector<string> splitFrom = parseBetween(s, "from(", ")");
            if (splitFrom.size())
                from = splitFrom[1];

            MTGAbility * ab;
            if (forceUEOT || preventDamageForceOneShot[i])
                ab = NEW APreventDamageTypesUEOT(observer, id, card, to, from, preventDamageTypes[i]);
            else
            {
                APreventDamageTypes * pdt = NEW APreventDamageTypes(observer, id, card, to, from, preventDamageTypes[i]);
                vector<string> splitMill = parseBetween(s, "millprevented(", ")");
                if (splitMill.size())
                    pdt->millPrevented = atoi(splitMill[1].c_str());
                vector<string> each = parseBetween(s, "preventpart(", ")");
                if (each.size())
                    pdt->ofEach = each[1];
                ab = pdt;
            }

            if (preventDamageForceOneShot[i])
                ab->oneShot = 1;

            return ab;
        }
    }
 
    //vote:<option> / firstvote:<option> (AAVote). Prefix match only: the line starts with the keyword.
    {
        size_t first = s.find_first_not_of(" ");
        string t = (first == string::npos) ? "" : s.substr(first);
        bool fresh = t.find("firstvote:") == 0;
        if (fresh || t.find("vote:") == 0)
        {
            string option = t.substr(fresh ? 10 : 5);
            size_t sp = option.find(" ");
            if (sp != string::npos)
                option = option.substr(0, sp);
            std::transform(option.begin(), option.end(), option.begin(), ::tolower);
            MTGAbility * a = NEW AAVote(observer, id, card, option, fresh);
            a->oneShot = 1;
            return a;
        }
    }

    //Reset damages on cards
    found = s.find("resetdamage");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAResetDamage(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

        //Do nothing
    found = s.find("donothing");
    if (found != string::npos)
    {
        
        MTGAbility * a = NEW AAFakeAbility(observer, id, card, target,newName);
        a->oneShot = 1;
        return a;
    }

        //Epic
    found = s.find("epic");
    if (found != string::npos)
    {
        
        MTGAbility * a = NEW AAEPIC(observer, id, card, target,newName);
        a->oneShot = 1;
        return a;
    }

        //Forcefield
    found = s.find("forcefield");
    if (found != string::npos)
    {
        
        MTGAbility * a = NEW AAEPIC(observer, id, card, target,"Forcefield",NULL,true);
        a->oneShot = 1;
        return a;
    }

    //Damage
    vector<string> splitDamage = parseBetween(s, "damage:", " ", false);
    if (splitDamage.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AADamager(observer, id, card, t, splitDamage[1], NULL, who);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AADamager*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //remove poison
    vector<string> splitPoison = parseBetween(s, "alterpoison:", " ", false);
    if (splitPoison.size())
    {
        int poison = 0;
        WParsedInt* parser = NEW WParsedInt(splitPoison[1], card);
        if(parser){
            poison = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterPoison(observer, id, card, t, poison, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //alter energy
    vector<string> splitEnergy = parseBetween(s, "alterenergy:", " ", false);
    if (splitEnergy.size())
    {
        int energy = 0;
        WParsedInt* parser = NEW WParsedInt(splitEnergy[1], card);
        if(parser){
            energy = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterEnergy(observer, id, card, t, energy, NULL, who);
        ((AAAlterEnergy*)a)->energyStr = splitEnergy[1];
        a->oneShot = 1;
        return a;
    }

    //alter experience
    vector<string> splitExperience = parseBetween(s, "alterexperience:", " ", false);
    if (splitExperience.size())
    {
        int exp = 0;
        WParsedInt* parser = NEW WParsedInt(splitExperience[1], card);
        if(parser){
            exp = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterExperience(observer, id, card, t, exp, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //alter speed (DFT)
    vector<string> splitSpeed = parseBetween(s, "alterspeed:", " ", false);
    if (splitSpeed.size())
    {
        int spd = 0;
        WParsedInt* parser = NEW WParsedInt(splitSpeed[1], card);
        if(parser){
            spd = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterSpeed(observer, id, card, t, spd, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //alter dungeon completed
    vector<string> splitDungeonCompleted = parseBetween(s, "completedungeon:", " ", false);
    if (splitDungeonCompleted.size())
    {
        int dungeoncompleted = 0;
        WParsedInt* parser = NEW WParsedInt(splitDungeonCompleted[1], card);
        if(parser){
            dungeoncompleted = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterDungeonCompleted(observer, id, card, t, dungeoncompleted, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //unlock a Room door (Duskmourn Rooms)
    vector<string> splitUnlockDoor = parseBetween(s, "unlockdoor:", " ", false);
    if (splitUnlockDoor.size())
    {
        int doorNum = atoi(splitUnlockDoor[1].c_str());
        if (doorNum != 1 && doorNum != 2) doorNum = 1;
        MTGAbility * a = NEW AAAlterDoorUnlocked(observer, id, card, card, doorNum, NULL);
        a->oneShot = 1;
        return a;
    }

    //alter yidaro counter
    vector<string> splitYidaroCounter = parseBetween(s, "alteryidarocount:", " ", false);
    if (splitYidaroCounter.size())
    {
        int yidarocount = 0;
        WParsedInt* parser = NEW WParsedInt(splitYidaroCounter[1], card);
        if(parser){
            yidarocount = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterYidaroCount(observer, id, card, t, yidarocount, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //Ring temptations
    vector<string> splitRingTemptations = parseBetween(s, "theringtempts:", " ", false);
    if (splitRingTemptations.size())
    {
        int temptations = 1;
        WParsedInt* parser = NEW WParsedInt(splitRingTemptations[1], card);
        if(parser){
            temptations = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterRingTemptations(observer, id, card, t, temptations, NULL, who);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAAlterRingTemptations*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //damage can't be prevented this turn
    if (s.find("shieldsdown") != string::npos)
        return NEW AAShieldsDown(observer, id, card);

    //becomes monarch
    vector<string> splitMonarch = parseBetween(s, "becomesmonarch", " ", false);
    if (splitMonarch.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterMonarch(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //that player can't gain life for the rest of the game (Screaming Nemesis)
    vector<string> splitCantGainLife = parseBetween(s, "cantgainlifeforgame", " ", false);
    if (splitCantGainLife.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AACantGainLifeForGame(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //takes the initiative
    vector<string> splitInitiative = parseBetween(s, "taketheinitiative", " ", false);
    if (splitInitiative.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterInitiative(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //alter mutation counter on target card with trigger activation
    vector<string> splitMutated = parseBetween(s, "altermutationcounter:", " ", false);
    if (splitMutated.size())
    {
        WParsedInt* parser = NEW WParsedInt(splitMutated[1], card);
        if(parser){
            card->mutation += parser->intValue;
            SAFE_DELETE(parser);
        }
        WEvent * e = NEW WEventCardMutated(card);
        card->getObserver()->receiveEvent(e);
    }

    //set mutation counter on source card with no trigger activation
    vector<string> splitMutatedOver = parseBetween(s, "mutationover:", " ", false);
    if (splitMutatedOver.size())
    {
        WParsedInt* parser = NEW WParsedInt(splitMutated[1], card);
        if(parser){
            card->mutation += parser->intValue;
            SAFE_DELETE(parser);
        }
    }
    vector<string> splitMutatedUnder = parseBetween(s, "mutationunder:", " ", false);
    if (splitMutatedUnder.size())
    {
        WParsedInt* parser = NEW WParsedInt(splitMutated[1], card);
        if(parser){
            card->mutation += parser->intValue;
            SAFE_DELETE(parser);
        }
    }

    //perform boast
    found = s.find("doboast");
    if (found != string::npos)
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AABoastEvent(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //perform surveil - the bare keyword only. "surveil" inside another word is not it: a counter named
    //"ScriedOrSurveiled" turned Saheeli, Consul of Oversight's counter lines into surveil events that
    //re-triggered her own @surveiled forever (soft lock at the end step).
    found = s.find("surveil");
    while (found != string::npos
        && ((found > 0 && isalpha((unsigned char) s[found - 1])) || (found + 7 < s.size() && isalpha((unsigned char) s[found + 7]))))
        found = s.find("surveil", found + 7);
    if (found != string::npos)
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AASurveilEvent(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //explore:N - target creature (or this card) explores N times. "explores" below is only the event.
    vector<string> splitExplore = parseBetween(s, "explore:", " ", false);
    if (splitExplore.size())
    {
        WParsedInt exploreTimes(splitExplore[1], spell, card);
        MTGAbility * a = NEW AAExplore(observer, id, card, target, exploreTimes.getValue());
        a->oneShot = 1;
        return a;
    }

    //millchoose(N,filter[,mylibrary]) - mill N, then you may put one milled card matching filter into
    //your hand, or on top of your library with the optional third argument (Lluwen, Imperfect Naturalist).
    vector<string> splitMillChoose = parseBetween(s, "millchoose(", ")");
    if (splitMillChoose.size())
    {
        string args = splitMillChoose[1];
        size_t comma = args.find(",");
        string countPart = (comma == string::npos) ? args : args.substr(0, comma);
        string filterPart = (comma == string::npos) ? "*" : args.substr(comma + 1);
        string destination = "myhand";
        size_t lastComma = filterPart.rfind(",");
        if (lastComma != string::npos && filterPart.substr(lastComma + 1) == "mylibrary")
        {
            destination = "mylibrary";
            filterPart = filterPart.substr(0, lastComma);
        }
        MTGAbility * a = NEW AAMillChoose(observer, id, card, countPart, filterPart, destination);
        a->oneShot = 1;
        return a;
    }

    //perform explores
    found = s.find("explores");
    if (found != string::npos)
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAExploresEvent(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //becomes the Ring bearer
    found = s.find("becomesringbearer");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AARingBearerChosen(observer, id, card, target, NULL);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AARingBearerChosen*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //set surveil offset of a player (eg. Enhanced Surveillance)
    vector<string> splitSurveilOffset = parseBetween(s, "altersurvoffset:", " ", false);
    if (splitSurveilOffset.size())
    {
        int surveilOffset = 0;
        WParsedInt* parser = NEW WParsedInt(splitSurveilOffset[1], card);
        if(parser){
            surveilOffset = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterSurveilOffset(observer, id, card, t, surveilOffset, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //set devotion offset of a player (eg. Altar of the Pantheon)
    vector<string> splitDevotionOffset = parseBetween(s, "alterdevoffset:", " ", false);
    if (splitDevotionOffset.size())
    {
        int devotionOffset = 0;
        WParsedInt* parser = NEW WParsedInt(splitDevotionOffset[1], card);
        if(parser){
            devotionOffset = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAAlterDevotionOffset(observer, id, card, t, devotionOffset, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //prevent next damage
    vector<string> splitPrevent = parseBetween(s, "prevent:", " ", false);
    if (splitPrevent.size())
    {
        int preventing = 0;
        WParsedInt* parser = NEW WParsedInt(splitPrevent[1], card);
        if(parser){
            preventing = parser->intValue;
            SAFE_DELETE(parser);
        }
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AADamagePrevent(observer, id, card, t, preventing, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //modify hand size - reduce maximum or increase
    vector<string> splitHandMod = parseBetween(s, "hmodifer:", " ", false);
    if (splitHandMod.size())
    {
        Damageable * t = spell ? spell->getNextDamageableTarget() : NULL;
        MTGAbility * a = NEW AModifyHand(observer, id, card, t, splitHandMod[1], who);
        return a;
    }

    //Extra for Bestow
    vector<string> splitAuraIncreaseReduce = parseBetween(s, "modbenchant(", ")", true);
    if(splitAuraIncreaseReduce.size())
    {
        if(splitAuraIncreaseReduce[1].size())
        {
            Damageable * t = spell ? spell->getNextDamageableTarget() : NULL;
            vector<string> ccParameters = split( splitAuraIncreaseReduce[1], ':');
            int amount = 0;
            WParsedInt* parser = NEW WParsedInt(ccParameters[1], card);
            if(parser){
                amount = parser->intValue;
                SAFE_DELETE(parser);
            }
            int color = Constants::GetColorStringIndex(ccParameters[0]);
            if(ccParameters[0] == "colorless")
                color = 0;
            if(ccParameters[0].size() && ccParameters[1].size())
            {
                MTGAbility * a = NEW AAuraIncreaseReduce(observer, id, card, t, amount, color, who);
                return a;
            }
        }
    }

    //set hand size
    vector<string> splitSetHand = parseBetween(s, "sethand:", " ", false);
    if (splitSetHand.size())
    {
        int hand = 0;
        WParsedInt* parser = NEW WParsedInt(splitSetHand[1], card);
        if(parser){
            hand = parser->intValue;
            SAFE_DELETE(parser);
        }
        Damageable * t = spell ? spell->getNextDamageableTarget() : NULL;
        MTGAbility * a = NEW AASetHand(observer, id, card, t, hand, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //set life total
    vector<string> splitLifeset = parseBetween(s, "lifeset:", " ", false);
    if (splitLifeset.size())
    {
        WParsedInt * life = NEW WParsedInt(splitLifeset[1], spell, card);
        Damageable * t = spell ? spell->getNextDamageableTarget() : NULL;
        MTGAbility * a = NEW AALifeSet(observer, id, card, t, life, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //gain/lose life
    vector<string> splitLife = parseBetween(s, "life:", " ", false);
    if (splitLife.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AALifer(observer, id, card, t, splitLife[1], false, NULL, who);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AALifer*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //siphon life - gain life lost this way
    vector<string> splitSiphonLife = parseBetween(s, "lifeleech:", " ", false);
    if (splitSiphonLife.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AALifer(observer, id, card, t, splitSiphonLife[1], true, NULL, who);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AALifer*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    // Win the game
    found = s.find("wingame");
    if (found != string::npos)
    {
        Damageable * d = spell ?  spell->getNextDamageableTarget() : NULL;
        AAWinGame * a = NEW AAWinGame(observer, id, card, d, NULL, who);
        a->named = newName;
        a->oneShot = 1;
        return a;
    }

    //Draw
    vector<string> splitDraw = parseBetween(s, "draw:", " ", false);
    if (splitDraw.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AADrawer(observer, id, card, t, NULL,splitDraw[1], who,s.find("noreplace") != string::npos);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AADrawer*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Deplete
    vector<string> splitDeplete = parseBetween(s, "deplete:", " ", false);
    if (splitDeplete.size())
    {
        bool namerepeat = false;
        bool colorrepeat = false;
        if (splitDeplete[0].find("color") != string::npos)
            colorrepeat = true;
        if (splitDeplete[0].find("name") != string::npos)
            namerepeat = true;
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AADepleter(observer, id, card, t , splitDeplete[1], NULL, who, false, colorrepeat, namerepeat);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AADepleter*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Ingest
    vector<string> splitIngest = parseBetween(s, "ingest:", " ", false);
    if (splitIngest.size())
    {
        bool namerepeat = false;
        bool colorrepeat = false;
        if (splitIngest[0].find("coloringest") != string::npos)
            colorrepeat = true;
        if (splitIngest[0].find("nameingest") != string::npos)
            namerepeat = true;
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AADepleter(observer, id, card, t , splitIngest[1], NULL, who, true, colorrepeat, namerepeat);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AADepleter*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Cascade
    vector<string> splitCascade = parseBetween(s, "cascade:", " ", false);
    if (splitCascade.size())
    {
        MTGAbility * a = NEW AACascade(observer, id, card, target, splitCascade[1], NULL);
        a->oneShot = 1;
        return a;
    }

    //discover:N - like cascade, but N is given and the found card may go to hand instead.
    vector<string> splitDiscover = parseBetween(s, "discover:", " ", false);
    if (splitDiscover.size())
    {
        MTGAbility * a = NEW AADiscover(observer, id, card, target, splitDiscover[1], NULL, who);
        a->oneShot = 1;
        return a;
    }

    //modify turns
    vector<string> splitModTurn = parseBetween(s, "turns:", " ", false);
    if (splitModTurn.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAModTurn(observer, id, card, t , splitModTurn[1], NULL, who);
        a->oneShot = 1;
        return a;
    }

    //Shuffle
    found = s.find("shuffle");
    if (found != string::npos)
    {
        Targetable * t = spell? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAShuffle(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAShuffle*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Serum Powder
    found = s.find("serumpowder");
    if (found != string::npos)
    {
        Targetable * t = spell? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAMulligan(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //Remove Mana from ManaPool
    vector<string> splitRemove = parseBetween(s, "removemana(", ")");
    if (splitRemove.size())
    {
        Targetable * t = spell? spell->getNextTarget() : NULL;
        bool forceclean = false;
        if(s.find("forceclean")!=string::npos)
            forceclean = true;
        MTGAbility *a = NEW AARemoveMana(observer, id, card, t, splitRemove[1], who, forceclean);
        a->oneShot = 1;
        return a;
    }

    //Lose subtypes of a given type
    vector<string> splitLoseTypes = parseBetween(s, "losesubtypesof(", ")");
    if (splitLoseTypes.size())
    {
        int parentType = MTGAllCards::findType(splitLoseTypes[1]);
        return NEW ALoseSubtypes(observer, id, card, target, parentType, false);
    }

    //Lose a specific type (e.g. "Conversion").
    vector<string> splitLoseSpecType = parseBetween(s, "losesatype(", ")");
    if (splitLoseSpecType.size())
    {
        int typeToLose = MTGAllCards::findType(splitLoseSpecType[1]);
        return NEW ALoseSubtypes(observer, id, card, target, typeToLose, true);
    }

    //Cast/Play Restrictions
    for (size_t i = 0; i < kMaxCastKeywordsCount; ++i)
    {
        vector<string> splitCast = parseBetween(s, kMaxCastKeywords[i], ")");
        if (splitCast.size())
        {
            TargetChooserFactory tcf(observer);
            TargetChooser * castTargets = tcf.createTargetChooser(splitCast[1], card);

            vector<string> splitValue = parseBetween(splitCast[2], "", " ", false);
            if (!splitValue.size())
            {
                DebugTrace ("MTGABILITY: Error parsing Cast/Play Restriction" << s);
                return NULL;
            }

            string valueStr = splitValue[1];
            bool modifyExisting = (valueStr.find("+") != string::npos || valueStr.find("-") != string::npos);

            WParsedInt * value = NEW WParsedInt(valueStr, spell, card);
            Targetable * t = spell? spell->getNextTarget() : NULL;
            if (((card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)) && !forceForever && !untilYourNextEndTurn && !untilYourNextTurn) || forceUEOT)
            {
                return NEW AInstantCastRestrictionUEOT(observer, id, card, t, castTargets, value, modifyExisting, kMaxCastZones[i], who);
            }
            return NEW ACastRestriction(observer, id, card, t, castTargets, value, modifyExisting, kMaxCastZones[i], who);
        }
    }

    //Discard
    vector<string> splitDiscard = parseBetween(s, "discard:", " ", false);
    if (splitDiscard.size())
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AARandomDiscarder(observer, id, card, t, splitDiscard[1], NULL, who);
        a->oneShot = 1;
        return a;
    }

    //rampage
    vector<string> splitRampage = parseBetween(s, "rampage(", ")");
    if (splitRampage.size())
    {
        replace(splitRampage[1].begin(), splitRampage[1].end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using rampage keyword inside transforms)
        vector<string> rampageParameters = split(splitRampage[1], ',');
        int power, toughness;
        if (!parsePowerToughness(rampageParameters[0], &power, &toughness))
        {
            DebugTrace("MTGAbility Parse error in rampage" << s);
            return NULL;
        }
        int MaxOpponent = 0;
        WParsedInt* parser = NEW WParsedInt(rampageParameters[1], card);
        if(parser){
            MaxOpponent = parser->intValue;
            SAFE_DELETE(parser);
        }
        return NEW ARampageAbility(observer, id, card, power, toughness, MaxOpponent);
    }

    //evole
    if (s.find("evolve") != string::npos)
    {
        return NEW AEvolveAbility(observer, id, card);
    }

    //produce additional mana when tapped for mana
    if (s.find("produceextra:") != string::npos)
    {
        return NEW AProduceMana(observer, id, card,s.substr(13));
    }

    //produce additional mana when a mana is engaged
    if (s.find("producecolor:") != string::npos)
    {
        return NEW AEngagedManaAbility(observer, id, card,s.substr(13));
    }

    //reducelife to specific value
    if (s.find("reduceto:") != string::npos)
    {
        return NEW AReduceToAbility(observer, id, card,s.substr(9));
    }

    //attack cost
    if (s.find("attackcost:") != string::npos)
    {
        return NEW AAttackSetCost(observer, id, card, s.substr(11));
    }

    //attack cost + planeswalker
    if (s.find("attackpwcost:") != string::npos)
    {
        return NEW AAttackSetCost(observer, id, card, s.substr(13),true);
    }

    //block cost
    if (s.find("blockcost:") != string::npos)
    {
        return NEW ABlockSetCost(observer, id, card, s.substr(10));
    }

    //flanking
    if (s.find("flanker") != string::npos)
    {
        return NEW AFlankerAbility(observer, id, card);
    }

    //spirit link
    //combat damage spirit link
    if (s.find("spiritlink") != string::npos)
    {
        bool combatOnly = false;
        if(s.find("combatspiritlink") != string::npos)
        {
            combatOnly = true;
        }
        return NEW ASpiritLinkAbility(observer, id, card, combatOnly);
    }

    //bushido
    vector<string> splitBushido = parseBetween(s, "bushido(", ")");
    if (splitBushido.size())
    {
        string power, toughness;
        vector<string>splitPT = split(splitBushido[1],'/');
        if(!splitPT.size())
            return NULL;
        return NEW ABushidoAbility(observer, id, card,splitBushido[1],splitPT[0]);
    }
    vector<string> splitPhaseAlter = parseBetween(s, "phasealter(", ")");
    if (splitPhaseAlter.size())
    {
        string power, toughness;
        replace(splitPhaseAlter[1].begin(), splitPhaseAlter[1].end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using phasealter keyword inside transforms)
        vector<string>splitPhaseAlter2 = split(splitPhaseAlter[1],',');
        if(splitPhaseAlter2.size() < 3)
            return NULL;
        string after = "";
        if(splitPhaseAlter2.size() > 3)
        {
            vector<string> splitPhaseAlterAfter = parseBetween(splitPhaseAlter2[3], "after<", ">");
            if(splitPhaseAlterAfter.size())
                after = splitPhaseAlterAfter[1];
        }
        MTGAbility * a1 = NEW APhaseAlter(observer, id, card, target,splitPhaseAlter2[0].find("add") != string::npos, splitPhaseAlter2[1],splitPhaseAlter2[2], s.find("nextphase") != string::npos,after);
        a1->canBeInterrupted = false;
        return NEW GenericAbilityMod(observer, 1, card,spell?spell->getNextDamageableTarget():(Damageable *) target, a1);
    }

    //loseAbilities
    if (s.find("loseabilities") != string::npos)
    {
        return NEW ALoseAbilities(observer, id, card, target);
    }

    //counter
    vector<string> splitCounter = parseBetween(s, "counter(", ")");
    if (splitCounter.size())
    {
        string counterString = splitCounter[1];
        Counter * counter = parseCounter(counterString, target, spell);
        if (!counter)
        {
            DebugTrace("MTGAbility: can't parse counter:" << s);
            return NULL;
        }
        bool noevent = (s.find("notrg") != string::npos)?true:false; // Added a way to don't trigger @counter effect.
        MTGAbility * a =
            NEW AACounter(observer, id, card, target,counterString, counter->name.c_str(), counter->power, counter->toughness, counter->nb, counter->maxNb, noevent);
        delete (counter);
        a->oneShot = 1;
        return a;
    }

    //bestow
    found = s.find("bstw");
    if (found != string::npos)
    {
        MTGAbility * a = NEW ABestow(observer, id, card, target);
        a->oneShot = 1;
        return a;

    }

    //no counters on target of optional type
    vector<string> splitCounterShroud = parseBetween(s, "countershroud(", ")");
    if (splitCounterShroud.size())
    {
        string counterShroudString = splitCounterShroud[1];
        Counter * counter = NULL;
        if(splitCounterShroud[1] == "any")
        {
            counter = NULL;
        }
        else
        {
            counter = parseCounter(counterShroudString, target, spell);
            if (!counter)
            {
                DebugTrace("MTGAbility: can't parse counter:" << s);
                return NULL;
            }
        }
        TargetChooser * csTc = NULL;
        if(splitCounterShroud[2].size() > 1)
        {
            TargetChooserFactory af(card->getObserver());
            csTc = af.createTargetChooser(splitCounterShroud[2],card);
        }
        MTGAbility * a = NEW ACounterShroud(observer, id, card, target,csTc,counter);
        return a;
    }
    //use counters to track by counters to track an efect by counter name.
    vector<string> splitCounterTracking = parseBetween(s, "countertrack(", ")");
    if (splitCounterTracking.size())
    {
        string splitCounterTrack = splitCounterTracking[1];
        return NEW ACounterTracker(observer, id, card, target,splitCounterTrack);
    }
    //duplicate counters
    vector<string> splitDuplicateCounters = parseBetween(s, "duplicatecounters(", ")");
    if (splitDuplicateCounters.size())
    {
        MTGAbility * a = NEW AADuplicateCounters(observer, id, card, target, NULL);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        string counterString = splitDuplicateCounters[1];
        if(counterString.find("all") != string::npos)
            ((AADuplicateCounters*)a)->allcounters = true;
        if(counterString.find("single") != string::npos)
            ((AADuplicateCounters*)a)->single = true;
        return a;
    }
    //remove single counter of any type
    if (s.find("movecounters") != string::npos)
    {
        MTGAbility * a = NEW AAMoveCounters(observer, id, card, target);
        ((AAMoveCounters*)a)->toSource = s.find("movecounterstosource") != string::npos;
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    vector<string> splitRemoveSpecificCounters = parseBetween(s, "removesinglecountertype(", ")");
    if (splitRemoveSpecificCounters.size())
    {
        int nb = 0;
        bool allcounters = false;
        string counterString = splitRemoveSpecificCounters[1];
        if(counterString.find("all") != string::npos){
            allcounters = true;
            size_t pos = counterString.find(",all");
            if(pos != string::npos)
                counterString.replace(pos, 4, "");
            pos = counterString.find("all,");
            if(pos != string::npos)
                counterString.replace(pos, 4, "");
        }
        WParsedInt* parser = NEW WParsedInt(counterString, card);
        if(parser){
            nb = parser->intValue;
            SAFE_DELETE(parser);
        }
        MTGAbility * a = NEW AARemoveSingleCounter(observer, id, card, target, NULL, nb);
        ((AARemoveSingleCounter*)a)->allcounters = allcounters;
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //removes all counters of the specifified type.
    vector<string> splitRemoveCounter = parseBetween(s, "removeallcounters(", ")");
    if (splitRemoveCounter.size())
    {
        string counterString = splitRemoveCounter[1];
        if(counterString.find("all") != string::npos)
        {
            MTGAbility * a = NEW AARemoveAllCounter(observer, id, card, target, "All", 0, 0, 1, true);
            a->oneShot = 1;
            return a;
        }

        Counter * counter = parseCounter(counterString, target, spell);
        if (!counter)
        {
            DebugTrace("MTGAbility: can't parse counter:" << s);
            return NULL;
        }

        MTGAbility * a =
            NEW AARemoveAllCounter(observer, id, card, target, counter->name.c_str(), counter->power, counter->toughness, counter->nb,false);
        delete (counter);
        a->oneShot = 1;
        return a;
    }
    
    //Becomes... (animate artifact...: becomes(Creature, manacost/manacost)
    vector<string> splitBecomes = parseBetween(s, "becomes(", ")");
    if (splitBecomes.size())
    {
        replace(splitBecomes[1].begin(), splitBecomes[1].end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using becomes keyword inside transforms)
        vector<string> becomesParameters = split(splitBecomes[1], ',');
        string stypes = becomesParameters[0];
        string newPower = "";
        string newToughness = "";
        bool ptFound = false;
        if(becomesParameters.size() >1)
        {
            vector<string> pt = split(becomesParameters[1], '/');
            if(pt.size() > 1)
            {
                newPower = pt[0];
                newToughness = pt[1];
                ptFound = true;
            }
        }
        string sabilities = "";
        unsigned int becomesSize = ptFound?2:1;
        if(becomesParameters.size() > becomesSize)
        {
            for(unsigned int i = becomesSize;i < becomesParameters.size();i++)
            { 
                sabilities.append(becomesParameters[i].c_str());
                if(i+1 < becomesParameters.size())
                    sabilities.append(",");
            }
        }
        if (oneShot || forceUEOT || forceForever)
            return NEW ATransformerInstant(observer, id, card, target, stypes, sabilities,newPower,ptFound,newToughness,ptFound,vector<string>(),false,forceForever,untilYourNextTurn,untilYourNextEndTurn);

        return  NEW ATransformer(observer, id, card, target, stypes, sabilities,newPower,ptFound,newToughness,ptFound,vector<string>(),false,forceForever,untilYourNextTurn,untilYourNextEndTurn);
    }

    //Remake... (animate artifact...: Remake(Creature: manacost/manacost) - alternative
    vector<string> splitRemake = parseBetween(s, "remake(", ")");
    if (splitRemake.size())
    {
        vector<string> RemakeParameters = split(splitRemake[1], ':');
        string stypes = RemakeParameters[0];
        string newPower = "";
        string newToughness = "";
        bool ptFound = false;
        if(RemakeParameters.size() >1)
        {
            vector<string> pt = split(RemakeParameters[1], '/');
            if(pt.size() > 1)
            {
                newPower = pt[0];
                newToughness = pt[1];
                ptFound = true;
            }
        }
        string sabilities = "";
        unsigned int RemakeSize = ptFound?2:1;
        if(RemakeParameters.size() > RemakeSize)
        {
            for(unsigned int i = RemakeSize;i < RemakeParameters.size();i++)
            { 
                sabilities.append(RemakeParameters[i].c_str());
                if(i+1 < RemakeParameters.size())
                    sabilities.append(",");
            }
        }
        if (oneShot || forceUEOT || forceForever)
            return NEW ATransformerInstant(observer, id, card, target, stypes, sabilities,newPower,ptFound,newToughness,ptFound,vector<string>(),false,forceForever,untilYourNextTurn,untilYourNextEndTurn);

        return  NEW ATransformer(observer, id, card, target, stypes, sabilities,newPower,ptFound,newToughness,ptFound,vector<string>(),false,forceForever,untilYourNextTurn,untilYourNextEndTurn);
    }

    //bloodthirst
    vector<string> splitBloodthirst = parseBetween(s, "bloodthirst:", " ", false);
    if (splitBloodthirst.size())
    {
        int nb = 0;
        WParsedInt* parser = NEW WParsedInt(splitBloodthirst[1], card);
        if(parser){
            nb = parser->intValue;
            SAFE_DELETE(parser);
        }
        return NEW ABloodThirst(observer, id, card, target, nb);
    }

    //Vanishing
    vector<string> splitVanishing = parseBetween(s, "vanishing:", " ", false);
    if (splitVanishing.size())
    {
        int nb = 0;
        WParsedInt* parser = NEW WParsedInt(splitVanishing[1], card);
        if(parser){
            nb = parser->intValue;
            SAFE_DELETE(parser);
        }
        return NEW AVanishing(observer, id, card, NULL, restrictions, nb, "time");
    }

    //Fading
    vector<string> splitFading = parseBetween(s, "fading:", " ", false);
    if (splitFading.size())
    {
        int nb = 0;
        WParsedInt* parser = NEW WParsedInt(splitFading[1], card);
        if(parser){
            nb = parser->intValue;
            SAFE_DELETE(parser);
        }
        return NEW AVanishing(observer, id, card, NULL, restrictions, nb, "fade");
    }

    //Activated abilities cost less (Training Grounds): abilitycostless(N) or abilitycostless(N,nonmana).
    //abilitycostless(N,eqptarget): equip abilities its controller activates that target this card
    //cost N less, and may go below one mana (Fervent Champion). Not "equiptarget": any line holding
    //"equip" is taken by the equip branch above.
    vector<string> splitCostLess = parseBetween(s, "abilitycostless(", ")", false);
    if (splitCostLess.size())
    {
        string amount = splitCostLess[1];
        bool nonMana = false;
        bool equipTarget = false;
        size_t comma = amount.find(",");
        if (comma != string::npos)
        {
            nonMana = amount.substr(comma + 1).find("nonmana") != string::npos;
            equipTarget = amount.substr(comma + 1).find("eqptarget") != string::npos;
            amount = amount.substr(0, comma);
        }
        MTGCardInstance * t = dynamic_cast<MTGCardInstance *>(target);
        return NEW AAbilityCostLess(observer, id, card, t ? t : card, amount, nonMana, equipTarget);
    }

    //Alter cost
    if (s.find("altercost(") != string::npos)
        return getManaReduxAbility(s.substr(s.find("altercost(") + 10), id, spell, card, target);

    //transforms (e.g. hivestone,living enchantment)
    found = s.find("transforms((");
    if (found != string::npos)
    {
        vector<string> inner; //the lists of the transforms inside this one: they have commas of their own
        size_t nextInner = 0;
        string transformsParamsString = "";
        transformsParamsString.append(storedString);//the string between found and real end is removed at start.
        
        for (found = transformsParamsString.find("transforms(("); found != string::npos; found = transformsParamsString.find("transforms((", found + 12))
        {
            const size_t stypesStartIndex = found + 12;
            const size_t real_end = endOfTransforms(transformsParamsString, stypesStartIndex);
            if (real_end == string::npos)
                break;
            inner.push_back(transformsParamsString.substr(stypesStartIndex, real_end - stypesStartIndex));
            transformsParamsString.erase(stypesStartIndex, real_end - stypesStartIndex);
        }
        vector<string> effectParameters = split( transformsParamsString, ',');
        //An empty transforms(()) -- which earlier extraction passes can produce, and
        //which a malformed card can also spell directly -- leaves nothing to split,
        //so effectParameters[0] read off the end of the vector and crashed inside
        //std::string's copy ctor. Treat it as an unparseable line instead.
        if (effectParameters.empty())
            return NULL;
        string stypes = effectParameters[0];

        string sabilities = transformsParamsString.substr(stypes.length());
        bool newpowerfound = false;
        string newpower = "";
        bool newtoughnessfound = false;
        string newtoughness = "";
        vector <string> abilities = split(sabilities, ',');
        bool newAbilityFound = false;
        vector<string> newAbilitiesList;
        storedString.erase();
        for (unsigned int i = 0 ; i < abilities.size() ; i++)
        {
            if(abilities[i].empty())
                abilities.erase(abilities.begin()+i);
        }            
        for(unsigned int j = 0;j < abilities.size();j++)
        {
            vector<string> splitPower = parseBetween(abilities[j], "setpower=", ",", false);
            if(splitPower.size())
            {
                newpowerfound = true;
                newpower = splitPower[1];
            }
            vector<string> splitToughness = parseBetween(abilities[j], "settoughness=", ",", false);
            if(splitToughness.size())
            {
                newtoughnessfound = true;
                newtoughness = splitToughness[1];
            }
            if(abilities[j].find("newability[") != string::npos)
            {
                size_t NewSkill = abilities[j].find("newability[");
                size_t NewSkillEnd = abilities[j].find_last_of("]");
                string newAbilities = abilities[j].substr(NewSkill + 11,NewSkillEnd - NewSkill - 11);
                putBack(newAbilities, inner, nextInner);
                newAbilitiesList.push_back(newAbilities);
                newAbilityFound = true;
            }
        }
        //the inner list stays out of sabilities: its keywords and colours are not for this card (Case of the Shattered Pact flew for ever)

        if (oneShot || forceUEOT || forceForever)
            return NEW ATransformerInstant(observer, id, card, target, stypes, sabilities,newpower,newpowerfound,newtoughness,newtoughnessfound,newAbilitiesList,newAbilityFound,forceForever,untilYourNextTurn,untilYourNextEndTurn,newName);
        
        return NEW ATransformer(observer, id, card, target, stypes, sabilities,newpower,newpowerfound,newtoughness,newtoughnessfound,newAbilitiesList,newAbilityFound,forceForever,untilYourNextTurn,untilYourNextEndTurn,newName);

    }
    
    //Reveal:x (activate aility) 
    vector<string> splitReveal = parseBetween(s, "reveal:", "revealend", false);
    if (splitReveal.size())
    {
        string backup = storedAbilityString;
        storedAbilityString = "";//we clear the string here for cards that contain more than 1 reveal.
        GenericRevealAbility * a = NEW GenericRevealAbility(observer, id, card, target, backup);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        a->named = newName;
        return a;
    }

    //scry:x (activate aility) 
    vector<string> splitScry = parseBetween(s, "scry:", "scryend", false);
    if (splitScry.size())
    {
        string backup = storedAbilityString;
        storedAbilityString = "";//we clear the string here for cards that contain more than 1 reveal.
        GenericScryAbility * a = NEW GenericScryAbility(observer, id, card, target, backup);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }

    //meld helper class
    vector<string> splitMeldFrom = parseBetween(s, "meldfrom(", ")", true);
    if (splitMeldFrom.size())
    {
        string splitMeldNames = "";
        if (splitMeldFrom[1].size())
        {
            splitMeldNames = splitMeldFrom[1];
            replace(splitMeldNames.begin(), splitMeldNames.end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using meldfrom keyword inside transforms)
        }
        MTGAbility * a = NEW AAMeldFrom(observer, id, card, target, splitMeldNames);
        a->oneShot = true;
        return a;
    }

    //meld
    vector<string> splitMeld = parseBetween(s, "meld(", ")", true);
    if (splitMeld.size())
    {
        string splitMeldName = "";
        if (splitMeld[1].size())
        {
            splitMeldName = splitMeld[1];
            replace(splitMeldName.begin(), splitMeldName.end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using meld keyword inside transforms)
        }
        MTGAbility * a = NEW AAMeld(observer, id, card, target, splitMeldName);
        a->oneShot = true;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAMeld*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //doubleside
    vector<string> splitSide = parseBetween(s, "doubleside(", ")", true);
    if (splitSide.size() && card->currentZone != card->controller()->game->battlefield) // It's not allowed to turn side on battlefield.
    {
        string splitSideName = "";
        if (splitSide[1].size())
        {
            splitSideName = splitSide[1];
            replace(splitSideName.begin(), splitSideName.end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using doubleside keyword inside transforms)
        }
        MTGAbility * a = NEW AATurnSide(observer, id, card, target, splitSideName);
        a->oneShot = true;
        return a;
    }

    //flip
    vector<string> splitFlipStat = parseBetween(s, "flip(", ")", true);
    if(splitFlipStat.size())
    {
        string flipStats = "";
        if(splitFlipStat[1].size())
        {
            /*vector<string>FlipStats = split(splitFlipStat[1],'%');*/
            flipStats = splitFlipStat[1];
            replace(flipStats.begin(), flipStats.end(), '^', ','); // To allow the usage of ^ instead of , char (e.g. using flip keyword inside transforms)
        }
        vector<string> splitType = parseBetween(s, "forcetype(", ")", true); // Added to flip instants and sorceries as permanents (es. Zendikar Rising Modal Double Faced cards).
        string forcetype = "";
        if(splitType.size() && splitType[1].size())
        {
            forcetype = splitType[1];
        }
        bool backfromcopy = (s.find("undocpy") != string::npos)?true:false; // Added to undo the copy effect at end of turn (es. Scion of the Ur-Dragon).
        bool transmode = card->getdoubleFaced() == "kamiflip"?true:false;
        MTGAbility * a = NEW AAFlip(observer, id, card, target, flipStats, transmode, false, forcetype, backfromcopy);
        //andability
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAFlip*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //changecost - alternate for altercost
    vector<string> splitChangeCost = parseBetween(s, "changecost(", ")", true);
    if(splitChangeCost.size())
    {
        if(splitChangeCost[1].size())
        {
            vector<string> ccParameters = split( splitChangeCost[1], ':');
            int amount = 0;
            WParsedInt * value = NEW WParsedInt(ccParameters[1], NULL, card);
            if(value){
                amount = value->getValue();
                SAFE_DELETE(value);
            }
            int color = Constants::GetColorStringIndex(ccParameters[0]);
            if(ccParameters[0] == "colorless")
                color = 0;
            if(ccParameters[0].size() && ccParameters[1].size())
            {
                AAlterCost * a = NEW AAlterCost(observer, id, card, target, amount, color);
                //"recompute": a formula (Volcanic Salvo's -powertotalinplay) is re-read every update. Without it the
                //amount is fixed when the ability is made (Kaza, Elminster: "as this ability resolves").
                string amt = ccParameters[1];
                size_t firstNon = amt.find_first_not_of("+-0123456789");
                if (firstNon != string::npos && s.find("recompute") != string::npos)
                    a->amountExpr = amt;
                return a;
            }
        }
    }

    //Mana Producer
    found = s.find("add");
    if (found != string::npos)
    {
        bool doesntEmptyTilueot = s.find("doesntempty") != string::npos;
        ManaCost * output = ManaCost::parseManaCost(s.substr(found),NULL,card);
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AManaProducer(observer, id, card, t, output, NULL, who,s.substr(found),doesntEmptyTilueot);
        a->oneShot = 1;
        AManaProducer * mp = (AManaProducer*)a;
        vector<string> sp = parseBetween(s, "spendspells(", ")");
        vector<string> sa = parseBetween(s, "spendabilities(", ")");
        mp->spendSpells = sp.size() ? sp[1] : "";
        mp->spendAbilities = sa.size() ? sa[1] : "";
        mp->spendNotHand = (s.find("spendnothand") != string::npos);
        mp->tagged = sp.size() || sa.size() || mp->spendNotHand;
        mp->untilEndOfCombat = (s.find("untilendofcombat") != string::npos);
        if(newName.size())
            ((AManaProducer*)a)->menutext = newName;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AManaProducer*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //another mana producer exempted for canproduce
    found = s.find("out");
    if (found != string::npos)
    {
        bool doesntEmptyTilueot = s.find("doesntempty") != string::npos;
        ManaCost * output = ManaCost::parseManaCost(s.substr(found),NULL,card);
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AManaProducer(observer, id, card, t, output, NULL, who,s.substr(found),doesntEmptyTilueot);
        a->oneShot = 1;
        if(newName.size())
            ((AManaProducer*)a)->menutext = newName;
        return a;
    }

    //"<this> has all activated abilities of <selector>". The selector carries its own
    //zone, so allactivatedabilities(creature|graveyard) is Necrotic Ooze and
    //allactivatedabilities(*[exiledwith]|exile) is Myr Welder - see AAllActivatedAbilitiesOf.
    vector<string> splitBorrow = parseBetween(s, "allactivatedabilities(", ")");
    if (splitBorrow.size())
    {
        TargetChooserFactory tcf(observer);
        TargetChooser * donors = tcf.createTargetChooser(splitBorrow[1], card);
        if (!donors)
        {
            DebugTrace("MTGABILITY: Parsing Error: " << s);
            return NULL;
        }
        //trailing "nonmana" = "...except mana abilities" (Sharkey, Tyrant of the Shire)
        bool nonMana = s.find(" nonmana") != string::npos;
        return NEW AAllActivatedAbilitiesOf(observer, id, card, donors, splitBorrow[1], nonMana);
    }

    //Protection from...
    vector<string> splitProtection = parseBetween(s, "protection from(", ")");
    if (splitProtection.size())
    {
        TargetChooserFactory tcf(observer);
        TargetChooser * fromTc = tcf.createTargetChooser(splitProtection[1], card);
        if (!fromTc)
            return NULL;
        if (splitProtection[1].find("|opponentzones") == string::npos) //"protection from each of your opponents"
            fromTc->setAllZones();
        if (!activated)
        {
            if (((card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)) && !forceForever && !untilYourNextEndTurn && !untilYourNextTurn) || forceUEOT)
            {
                MTGAbility * aPF = NEW AProtectionFrom(observer, id, card, target, fromTc, splitProtection[1]);
                return NEW GenericInstantAbility(observer, 1, card, (Damageable *) target, aPF);
            }
            return NEW AProtectionFrom(observer, id, card, target, fromTc, splitProtection[1]);
        }
        return NULL; //TODO
    }

    //targetter can not target...
    vector<string> splitCantTarget = parseBetween(s, "cantbetargetof(", ")");
    if (splitCantTarget.size())
    {
        TargetChooserFactory tcf(observer);
        TargetChooser * fromTc = tcf.createTargetChooser(splitCantTarget[1], card);
        if (!fromTc)
            return NULL;
        fromTc->setAllZones();
        fromTc->onlyOpponents = splitCantTarget[1].find("|opponentzones") != string::npos;
        if (!activated)
        {
            if (((card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)) && !forceForever && !untilYourNextEndTurn && !untilYourNextTurn) || forceUEOT)
            {
                return NULL; //TODO
            }
            if (splitCantTarget[1].find("castingzone") != string::npos) //only spells: what is on the battlefield has abilities
            {
                SAFE_DELETE(fromTc);
                fromTc = tcf.createTargetChooser(splitCantTarget[1], card);
            }
            return NEW ACantBeTargetFrom(observer, id, card, target, fromTc);
        }
        return NULL; //TODO
    }
    
    //Can't be blocked by...need cantdefendagainst(
    vector<string> splitCantBlock = parseBetween(s, "cantbeblockedby(", ")");
    if (splitCantBlock.size())
    {
        TargetChooserFactory tcf(observer);
        TargetChooser * fromTc = tcf.createTargetChooser(splitCantBlock[1], card);
        if (!fromTc)
            return NULL;
        //default target zone to opponentbattlefield here?
        if (!activated)
        {
            if (((card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)) && !forceForever && !untilYourNextEndTurn && !untilYourNextTurn) || forceUEOT)
            {
                return NULL; //TODO
            }
            return NEW ACantBeBlockedBy(observer, id, card, target, fromTc);
        }
        return NULL; //TODO
    }

    //cant be the blocker of targetchooser.
    vector<string> splitCantBeBlock = parseBetween(s, "cantbeblockerof(", ")");
    if (splitCantBeBlock.size())
    {
        TargetChooserFactory tcf(observer);
        TargetChooser * fromTc = NULL;
        if (splitCantBeBlock[1].find("this") == string::npos)
        {
            fromTc = tcf.createTargetChooser(splitCantBeBlock[1], card);
        }

            if(fromTc)
                return NEW ACantBeBlockerOf(observer, id, card, target, fromTc, false);//of a targetchooser
            else
                return NEW ACantBeBlockerOf(observer, id, card, target, fromTc, true);//blocker of the card source.

        return NULL;
    }
    
    //affinity based on targetchooser (before the next one: "counter{1/1}" in it is no bonus)
    vector<string> splitNewAffinity = parseBetween(s, "affinity(", ")");
    if (splitNewAffinity.size())
    {
        string tcString = splitNewAffinity[1];
        string manaString = "";
        vector<string> splitNewAffinityMana = parseBetween(splitNewAffinity[2], "reduce(", ")");
        if(splitNewAffinityMana.size())
            manaString = splitNewAffinityMana[1];
        if(!manaString.size())
            return NULL;
        return NEW ANewAffinity(observer, id, card, tcString, manaString);
    }

    //Change Power/Toughness
    WParsedPT * wppt = NEW WParsedPT(s, spell, card);
    bool nonstatic = false;
    if (wppt->ok)
    {
        if(s.find("nonstatic") != string::npos)
            nonstatic = true;
        //"until your next turn" from an activated ability or a spell (Oko, Lorwyn Liege +1): it used
        //to be a PTInstant like any other, so it ended at end of turn
        bool ptUynt = untilYourNextTurn && !forceUEOT && !forceForever;
        if (ptUynt && (activated || card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)))
        {
            PTInstant * pti = NEW PTInstant(observer, id, card, target, wppt, s, nonstatic);
            pti->uynt = true;
            return pti;
        }
        if (!activated)
        {
            if (((card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)) && !forceForever && !untilYourNextEndTurn && !untilYourNextTurn) || forceUEOT)
            {
                return NEW PTInstant(observer, id, card, target, wppt,s,nonstatic);
            }
            else if(s.find("cdaactive") != string::npos)
            {
                MTGAbility * a = NEW APowerToughnessModifier(observer, id, card, target, wppt,s,true);
                a->forcedAlive = 1;
                //a->forceDestroy = -1;
                return a;
                //return NEW APowerToughnessModifier(observer, id, card, target, wppt,s,true);
            }
            else
                return NEW APowerToughnessModifier(observer, id, card, target, wppt,s,nonstatic);
        }
        return NEW PTInstant(observer, id, card, target, wppt,s,nonstatic);
    }
    else
    {
        delete wppt;
    }   

    //proliferate, rule changes in War of the Spark set
    found = s.find("proliferate");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAProliferate(observer, id, card, target);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        bool noevent = (s.find("noproftrg") != string::npos)?true:false; // Added a way to don't trigger @proliferate effect.
        ((AAProliferate*)a)->allcounters = true;
        ((AAProliferate*)a)->notrigger = noevent;
        return a;
    }

    //proliferate all counters
    found = s.find("propagate");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAProliferate(observer, id, card, target);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        bool noevent = (s.find("noproftrg") != string::npos)?true:false; // Added a way to don't trigger @proliferated effect.
        ((AAProliferate*)a)->allcounters = true;
        ((AAProliferate*)a)->notrigger = noevent;
        return a;
    }

    //frozen, next untap this does not untap.
    found = s.find("frozen");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAFrozen(observer, id, card, target,false);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAFrozen*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //frozen, next untap this does not untap.
    found = s.find("freeze");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAFrozen(observer, id, card, target,true);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAFrozen*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //get a new target - retarget and newtarget makes the card refreshed - from exile to play (or from play to play)...
    if ((s.find("retarget") != string::npos) || s.find("newtarget") != string::npos)
    {
        MTGAbility * a = NEW AANewTarget(observer, id, card, target, NULL, (s.find("retarget") != string::npos), false, false, 0, (s.find("fromplay") != string::npos));
        a->oneShot = 1;
        if(s.find("untp") != string::npos)
            ((AANewTarget*)a)->untap = true;
        return a;
    }

    //get a new target for puresteel paladin...etc for equipments inplay only.. newhook & rehook supports stone hewer basic... the card is reequipped
    if ((s.find("rehook") != string::npos) || s.find("newhook") != string::npos)
    {
        MTGAbility * a = NEW AANewTarget(observer, id, card,target, NULL, false, true, (s.find("newhook") != string::npos));
        a->oneShot = 1;
        if(s.find("untp") != string::npos)
            ((AANewTarget*)a)->untap = true;
        return a;
    }

    //augment: combine this augment card with the targeted host (Unstable)
    if (s.find("combinehost") != string::npos)
    {
        MTGAbility * a = NEW AAAugment(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

    //get a new target for mutations
    if ((s.find("mutateover") != string::npos) || s.find("mutateunder") != string::npos)
    {
        MTGAbility * a = NEW AANewTarget(observer, id, card, target, NULL, false, false, false, (s.find("mutateover") != string::npos)?1:2);
        a->oneShot = 1;
        return a;
    }

    //morph
    found = s.find("morph");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAMorph(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }
    //morph
    found = s.find("manafaceup");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAMorph(observer, id, card, target);
        a->oneShot = 1;
        ((AAMorph*)a)->face = true;
        return a;
    }

    //Trigger doubling: doubletrigger(<scope>) - abilities of permanents matching
    //<scope> that you control trigger one additional time (Harmonic Prodigy,
    //Sanctum of All, Panharmonicon...). Use an "other ..." scope for cards that
    //say "another". Unrelated to Doubling Season, which doubles tokens/counters.
    vector<string> splitDoubleTrigger = parseBetween(s, "doubletrigger(", ")");
    if (splitDoubleTrigger.size())
    {
        TargetChooserFactory tcf(observer);
        TargetChooser * doubleScope = tcf.createTargetChooser(splitDoubleTrigger[1], card);
        if (!doubleScope)
            return NULL;
        ATriggerDoubler * doubler = NEW ATriggerDoubler(observer, id, card, doubleScope);
        doubler->scopeIsAttached = (splitDoubleTrigger[1] == "mytgt");
        //cause(<kind>[:<cards>]) - only triggers caused by that event are doubled
        vector<string> splitCause = parseBetween(s, "cause(", ")");
        if (splitCause.size())
        {
            string spec = splitCause[1], kind = spec, cards = "";
            size_t colon = spec.find(":");
            if (colon != string::npos) { kind = spec.substr(0, colon); cards = spec.substr(colon + 1); }
            const char * kinds[] = { "any", "enters", "leaves", "entersorleaves", "dies", "attacks",
                                     "combatdamageplayer", "damaged", "targeted", "draw", "lifegain", "faceup" };
            doubler->causeKind = -1;
            for (int k = 0; k < 12; k++)
                if (kind == kinds[k]) doubler->causeKind = k;
            if (doubler->causeKind < 0)
            {
                SAFE_DELETE(doubler);
                return NULL;
            }
            if (cards.size())
            {
                if (cards.find("|") == string::npos)
                    cards.append("|*");
                doubler->causeTc = tcf.createTargetChooser(cards, card);
                if (!doubler->causeTc)
                {
                    SAFE_DELETE(doubler);
                    return NULL;
                }
                doubler->causeTc->targetter = NULL;
            }
        }
        return doubler;
    }

    //identify what a leveler creature will max out at.
    vector<string> splitMaxlevel = parseBetween(s, "maxlevel:", " ", false);
    if (splitMaxlevel.size())
    {
        int level = 0;
        WParsedInt* parser = NEW WParsedInt(splitMaxlevel[1], card);
        if(parser){
            level = parser->intValue;
            SAFE_DELETE(parser);
        }
        MTGAbility * a = NEW AAWhatsMax(observer, id, card, card, NULL, level);
        a->oneShot = 1;
        return a;
    }

    vector<string> splitCountObject = parseBetween(s, "count(", ")", false);
    if (splitCountObject.size())
    {
        MTGAbility * a = NEW AACountObject(observer, id, card, card, NULL, splitCountObject[1]);
        a->oneShot = 1;
        return a;
    }

    vector<string> splitCountObjectB = parseBetween(s, "countb(", ")", false);
    if (splitCountObjectB.size())
    {
        MTGAbility * a = NEW AACountObjectB(observer, id, card, card, NULL, splitCountObjectB[1]);
        a->oneShot = 1;
        return a;
    }

    //switch targest power with toughness
    found = s.find("swap");
    if (found != string::npos)
    {
        MTGAbility * a = NEW ASwapPTUEOT(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }
    //exchange life with target; if creature then toughness is life.
    found = s.find("exchangelife");
    if (found != string::npos)
    {
        Targetable * t = spell ? spell->getNextTarget() : NULL;
        MTGAbility * a = NEW AAExchangeLife(observer, id, card, t, NULL, who);
        a->oneShot = 1;
        return a;
    }

    //Regeneration
    found = s.find("regenerate");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AStandardRegenerate(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }
    
    //Gain/loose simple Ability
    int keyword = -1;
    for (int j = 0; j < Constants::NB_BASIC_ABILITIES; j++) //the longest name that fits: "nolifegainopponent" is not "nolifegain"
        if (s.find(Constants::MTGBasicAbilities[j]) <= 1 && (keyword < 0 || strlen(Constants::MTGBasicAbilities[j]) > strlen(Constants::MTGBasicAbilities[keyword])))
            keyword = j;
    if (keyword >= 0)
    {
        const int j = keyword;
        found = s.find(Constants::MTGBasicAbilities[j]);
        int modifier = 0;
        if(s.find("absorb") || s.find("flanking"))
            modifier += 1;
        else
            modifier = 1;

        if (found > 0 && s[found - 1] == '-')
            modifier = 0;
        else if(found > 0  && s[found - 1] == '-' && (s.find("absorb") || s.find("flanking")))
            modifier -= 1;

        if (!activated)
        {
            if (((card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY)) && !forceForever && !untilYourNextEndTurn && !untilYourNextTurn) || forceUEOT)
            {
                return NEW AInstantBasicAbilityModifierUntilEOT(observer, id, card, target, j, modifier);
            }
            return NEW ABasicAbilityModifier(observer, id, card, target, j, modifier);
        }
        return NEW ABasicAbilityAuraModifierUntilEOT(observer, id, card, target, NULL, j, modifier);
    }

    //Untapper (Ley Druid...)
    found = s.find("untap");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAUntapper(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AAUntapper*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //Tapper (icy manipulator)
    found = s.find("tap");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AATapper(observer, id, card, target, NULL, bool(s.find("tap(noevent)") != string::npos));
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((AATapper*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    //adds the rule to destroy children if parent dies
    found = s.find("connectrule");
    if(found != string::npos)
    {
        observer->addObserver(NEW ParentChildRule(observer, -1));
        observer->connectRule = true;
        return NULL;
    }
    //standard block
        found = s.find("block");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AABlock(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

    //create an association between cards.
    found = s.find("connect");
    if (found != string::npos)
    {
        MTGAbility * a = NEW AAConnect(observer, id, card, target);
        a->oneShot = 1;
        return a;
    }

    //steal target until source leaves battlefield
    found = s.find("steal");
    if (found != string::npos)
    {
        MTGAbility * a = NEW ASeizeWrapper(observer, id, card, target);
        a->oneShot = 1;
        if(storedAndAbility.size())
        {
            string stored = storedAndAbility;
            storedAndAbility.clear();
            ((ASeizeWrapper*)a)->andAbility = parseMagicLine(stored, id, spell, card);
        }
        return a;
    }

    DebugTrace(" no matching ability found. " << s);
    return NULL;
}

MTGAbility * AbilityFactory::parseUpkeepAbility(string s,MTGCardInstance * card,Spell * spell,int restrictions,int id)
{
    bool Cumulative = false;
    size_t cumulative = s.find("cumulativeupcost");
    if(cumulative != string::npos)
        Cumulative = true;
    size_t start = s.find("[");
    size_t end = s.find("]", start);
    for (size_t inner = s.find("[", start + 1); inner < end && end != string::npos; inner = s.find("[", inner + 1))
        end = s.find("]", end + 1); //the cards of the cost may have a [...] of their own
    string s1 = s.substr(start + 1, end - start - 1);
    size_t seperator = s1.find(";");
    int phase = MTG_PHASE_UPKEEP;
    int once = 0;
    if (seperator != string::npos)
    {
        for (int i = 0; i < NB_MTG_PHASES; i++)
        {
            if (s1.find("next") != string::npos)
                once = 1;

            string phaseStr = Constants::MTGPhaseCodeNames[i];
            if (s1.find(phaseStr) != string::npos)
            {
                phase = PhaseRing::phaseStrToInt(phaseStr);
                break;
            }

        }
        s1 = s1.substr(0, seperator);
    }
    ManaCost * cost = ManaCost::parseManaCost(s1);

    if (!cost)
    {
        DebugTrace("MTGABILITY: Parsing Error: " << s);
        return NULL;
    }

    string sAbility = s.substr(end + 1);
    MTGAbility * a = parseMagicLine(sAbility, id, spell, card);

    if (!a)
    {
        DebugTrace("MTGABILITY: Parsing Error: " << s);
        delete (cost);
        return NULL;
    }
    return  NEW AUpkeep(observer, id, card, a, cost, restrictions, phase, once,Cumulative);;
}

MTGAbility * AbilityFactory::parsePhaseActionAbility(string s,MTGCardInstance * card,Spell * spell,MTGCardInstance * target, int restrictions,int id)
{
    vector<string> splitActions = parseBetween(s, "[", "]");
    if (!splitActions.size())
    {
        DebugTrace("MTGABILITY:Parsing Error " << s);
        return NULL;
    }
    string s1 = splitActions[1];
    int phase = MTG_PHASE_UPKEEP;
    for (int i = 0; i < NB_MTG_PHASES; i++)
    {
        string phaseStr = Constants::MTGPhaseCodeNames[i];
        if (s1.find(phaseStr) != string::npos)
        {
            phase = PhaseRing::phaseStrToInt(phaseStr);
            break;
        }
    }

    bool opponentturn = (s1.find("my") == string::npos);
    bool myturn = (s1.find("opponent") == string::npos);
    bool sourceinPlay = (s1.find("sourceinplay") != string::npos);
    bool checkexile = (s1.find("checkex") != string::npos);
    bool next = (s1.find("next") == string::npos); //Why is this one the opposite of the two others? That's completely inconsistent
    bool once = (s1.find("once") != string::npos);

    MTGCardInstance * _target = NULL;
    bool stackTargetSuppressed = false;
    if (spell)
    {
        _target = spell->getNextCardTarget();
        //Counterspells target a spell on the stack, which is gone by the
        //time a delayed phase action fires; their delayed effects act from
        //the casting card instead ("You draw a card at the beginning of
        //the next turn's upkeep" - Arcane Denial, upstream issue #1126).
        //Card-directed delayed effects on countered spells go through
        //transforms(newability[...]), which does not pass a spell here.
        if (_target && _target->currentZone && _target->currentZone == _target->controller()->game->stack)
        {
            _target = NULL;
            stackTargetSuppressed = true;
        }
    }
    if(!_target && !stackTargetSuppressed)
        _target = target;

    return NEW APhaseActionGeneric(observer, id, card, _target, trim(splitActions[2]), restrictions, phase, sourceinPlay, next, myturn, opponentturn, once, checkexile);
}

MTGAbility * AbilityFactory::parseChooseActionAbility(string s,MTGCardInstance * card,Spell *,MTGCardInstance * target, int, int id)
{
    vector<string> splitChooseAColor2 = parseBetween(s, "activatechooseacolor ", " activatechooseend");
    if (splitChooseAColor2.size())
    {
        string a1 = splitChooseAColor2[1];
        MTGAbility * a = NEW GenericChooseTypeColorName(observer, id, card, target,a1,true);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //choose a type
    vector<string> splitChooseAType2 = parseBetween(s, "activatechooseatype ", " activatechooseend");
    if (splitChooseAType2.size())
    {
        string a1 = splitChooseAType2[1];
        MTGAbility * a = NEW GenericChooseTypeColorName(observer, id, card, target,a1,false,false,false,s.find("nonwall")!=string::npos);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //choose a color
    vector<string> splitChooseAColor = parseBetween(s, "chooseacolor ", " chooseend");
    if (splitChooseAColor.size())
    {
        string a1 = splitChooseAColor[1];
        MTGAbility * a = NEW GenericChooseTypeColorName(observer, id, card, target,a1,true);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //choose a type
    vector<string> splitChooseAType = parseBetween(s, "chooseatype ", " chooseend");
    if (splitChooseAType.size())
    {
        string a1 = splitChooseAType[1];
        MTGAbility * a = NEW GenericChooseTypeColorName(observer, id, card, target,a1,false,false,false,s.find("nonwall")!=string::npos);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    //choose a name
    vector<string> splitChooseAName = parseBetween(s, "chooseaname ", " chooseend");
    vector<string> splitChooseAOppName = parseBetween(s, "chooseanameopp ", " chooseend");
    if (splitChooseAName.size() || splitChooseAOppName.size())
    {
        bool oppName = (splitChooseAOppName.size() > 0);
        string a1 = oppName?splitChooseAOppName[1]:splitChooseAName[1];
        MTGAbility * a = NEW GenericChooseTypeColorName(observer, id, card, target,a1,false,!oppName,oppName,false,s.find("nonbasicland")!=string::npos,s.find("nonland")!=string::npos);
        a->oneShot = 1;
        a->canBeInterrupted = false;
        return a;
    }
    return NULL;
}

//Tells the AI if the ability should target itself or an ennemy
int AbilityFactory::abilityEfficiency(MTGAbility * a, Player * p, int mode, TargetChooser * tc,Targetable * target)
{
    if (!a)
        return BAKA_EFFECT_DONTKNOW;

    if (GenericTargetAbility * abi = dynamic_cast<GenericTargetAbility*>(a))
    {
        if (mode == MODE_PUTINTOPLAY)
            return BAKA_EFFECT_GOOD;
        return abilityEfficiency(abi->ability, p, mode, abi->getActionTc());
    }
    if (GenericActivatedAbility * abi = dynamic_cast<GenericActivatedAbility*>(a))
    {
        if (mode == MODE_PUTINTOPLAY)
            return BAKA_EFFECT_GOOD;
        return abilityEfficiency(abi->ability, p, mode, tc);
    }
    if (MultiAbility * abi = dynamic_cast<MultiAbility*>(a))
        return abilityEfficiency(abi->abilities[0], p, mode, tc);
    if (MayAbility * abi = dynamic_cast<MayAbility*>(a))
        return abilityEfficiency(abi->ability, p, mode, tc);
    if (ALord * abi = dynamic_cast<ALord *>(a))
    {
        int myCards = countCards(abi->getActionTc(), p);
        int theirCards = countCards(abi->getActionTc(), p->opponent());
        int efficiency = abilityEfficiency(abi->ability, p, mode, tc);
        if (efficiency == BAKA_EFFECT_GOOD)
        {
            myCards < theirCards? efficiency = BAKA_EFFECT_BAD : efficiency = BAKA_EFFECT_GOOD;
        }
        else if (efficiency == BAKA_EFFECT_BAD)
        {
            myCards >= theirCards? efficiency = BAKA_EFFECT_BAD : efficiency = BAKA_EFFECT_GOOD;
        }
        return efficiency;
        /*this method below leads to too many undesired effects, basically it doesn't work how the original coder thought it would.
        leaving it for reference to avoid it reaccuring during a refactor.
        if ( ((myCards <= theirCards) && efficiency == BAKA_EFFECT_GOOD) || ((myCards >= theirCards) && efficiency == BAKA_EFFECT_BAD)   )
        return efficiency;
        return -efficiency; */
    }
    if (AAsLongAs * abi = dynamic_cast<AAsLongAs *>(a))
        return abilityEfficiency(abi->ability, p, mode, tc);
    if (AForeach * abi = dynamic_cast<AForeach *>(a))
        return abilityEfficiency(abi->ability, p, mode, tc);
    if (ATeach * abi = dynamic_cast<ATeach *>(a))
        return abilityEfficiency(abi->ability, p, mode, tc);
    if (ATargetedAbilityCreator * atac = dynamic_cast<ATargetedAbilityCreator *>(a))
    {
        Player * targetedPlyr;
        switch(atac->who)
        {
        case TargetChooser::CONTROLLER:
            targetedPlyr = atac->source->controller();
            break;
        case TargetChooser::OPPONENT:
            targetedPlyr = atac->source->controller()->opponent();
            break;
        case TargetChooser::TARGET_CONTROLLER:
            if(dynamic_cast<MTGCardInstance*>(target))
            {
                targetedPlyr = ((MTGCardInstance*)atac->target)->controller();
                break;
            }
        case TargetChooser::TARGETED_PLAYER:
            {
                targetedPlyr = atac->source->playerTarget?atac->source->playerTarget:p;
                break;
            }
        default:
            targetedPlyr = atac->source->controller()->opponent();
            break;
        }
        int result = 0;
        if(targetedPlyr)
        {
            MTGCardInstance  * testDummy = NEW MTGCardInstance();
            testDummy->setObserver(targetedPlyr->getObserver());
            testDummy->owner = targetedPlyr;
            testDummy->storedSourceCard = atac->source;
            testDummy->lastController = targetedPlyr;
            vector<string>magictextlines = split(atac->sabilities,'_');
            if(magictextlines.size())
            {
                for(unsigned int i = 0; i < magictextlines.size(); i++)
                {
                    MTGAbility * ata = parseMagicLine(magictextlines[i],-1,NULL,testDummy);
                    if(ata)
                    {
                        result += abilityEfficiency(getCoreAbility(ata), targetedPlyr,mode);
                        SAFE_DELETE(ata);
                    }
                }
            }
            SAFE_DELETE(testDummy);
        }
        return result;
    }
    if (dynamic_cast<AAFizzler *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AADamagePrevent *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AACloner *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<ASwapPTUEOT *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AAUntapper *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AATapper *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AManaProducer *> (a))
        return BAKA_EFFECT_GOOD;
     if (dynamic_cast<AARemoveAllCounter *> (a))
         return BAKA_EFFECT_BAD;
     if (dynamic_cast<AAProliferate *> (a))
         return BAKA_EFFECT_GOOD;

    // Equipment that gets immediately attached. Todo: check the abilities associated with Equip, to make sure they're good (for now it seems to be the majority of the cases)?
    if (dynamic_cast<AEquip *> (a))
        return BAKA_EFFECT_GOOD;

    // For now, ACounterTracker is only used for Creatures that "belong" to one of our domains, need to target one of our own lands, so we return a "positive" value
    if (dynamic_cast<ACounterTracker *>(a))
        return BAKA_EFFECT_GOOD;

    if (AACounter * ac = dynamic_cast<AACounter *>(a))
    {
        bool negative_effect = ac->power < 0 || ac->toughness < 0;
        if ((ac->nb > 0 && negative_effect) || (ac->nb < 0 && !negative_effect))
            return BAKA_EFFECT_BAD;
        return BAKA_EFFECT_GOOD;
    }

    if (dynamic_cast<ATokenCreator *> (a))
        return BAKA_EFFECT_GOOD;

    if (AAMover * aam = dynamic_cast<AAMover *>(a))
    {
        MTGGameZone * z = aam->destinationZone(target);
        if ((tc && tc->targetsZone(p->game->library)) || (tc && tc->targetsZone(p->game->graveyard)) || (tc && tc->targetsZone(p->game->hand)))
        {
            if (z == p->game->hand || z == p->game->inPlay)
                return BAKA_EFFECT_GOOD;
        }
         return BAKA_EFFECT_BAD; //TODO
    }

    if (dynamic_cast<AACopier *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AABuryCard *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AADestroyCard *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AStandardRegenerate *> (a))
        return BAKA_EFFECT_GOOD;
    if (AALifer * abi = dynamic_cast<AALifer *>(a))
        return abi->getLife() > 0 ? BAKA_EFFECT_GOOD : BAKA_EFFECT_BAD;
    if (AAAlterPoison * abi = dynamic_cast<AAAlterPoison *>(a))
        //Getting poison counters is bad for the affected player (10 = death),
        //losing them is good. This was inverted, making the AI aim its own
        //infect triggers (Hand of the Praetors...) at itself (issue #594).
        return abi->poison > 0 ? BAKA_EFFECT_BAD : BAKA_EFFECT_GOOD;
    if (dynamic_cast<AADepleter *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AADrawer *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AARandomDiscarder *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<ARampageAbility *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<ABushidoAbility *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AACascade *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AACastCard *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AAFlip *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AAImprint *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AAHaunt *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AATrain *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<ABestow *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AExert *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<ALoseAbilities *> (a))
        return BAKA_EFFECT_BAD;
    if (dynamic_cast<AModularAbility *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<APaired *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AProduceMana *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AACloner *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AAModTurn *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<ATransformer *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AADamager *> (a))
        return BAKA_EFFECT_BAD;

    if (PTInstant * abi = dynamic_cast<PTInstant *>(a)) //its own wppt is not kept: the ability inside replaces it as soon as its text is shown
        return (abi->ability->wppt->power.getValue() >= 0 && abi->ability->wppt->toughness.getValue() >= 0) ? BAKA_EFFECT_GOOD : BAKA_EFFECT_BAD;
    if (APowerToughnessModifier * abi = dynamic_cast<APowerToughnessModifier *>(a))
        return (abi->wppt->power.getValue() >= 0 && abi->wppt->toughness.getValue() >= 0) ? BAKA_EFFECT_GOOD : BAKA_EFFECT_BAD;
    if (PTInstant * abi = dynamic_cast<PTInstant *>(a))
        return abilityEfficiency(abi->ability, p, mode, tc);

    if (dynamic_cast<ACantBeBlockedBy *> (a))
        return BAKA_EFFECT_GOOD;
    if (dynamic_cast<AProtectionFrom *> (a))
        return BAKA_EFFECT_GOOD;

    map<int, bool> badAbilities;
    badAbilities[(int)Constants::CANTATTACK] = true;
    badAbilities[(int)Constants::CANTBLOCK] = true;
    badAbilities[(int)Constants::CLOUD] = true;
    badAbilities[(int)Constants::DEFENDER] = true;
    badAbilities[(int)Constants::DOESNOTUNTAP] = true;
    badAbilities[(int)Constants::MUSTATTACK] = true;
    badAbilities[(int)Constants::CANTREGEN] = true;
    badAbilities[(int)Constants::NOACTIVATED] = true;
    badAbilities[(int)Constants::NOACTIVATEDTAP] = true;
    badAbilities[(int)Constants::NOMANA] = true;
    badAbilities[(int)Constants::ONLYMANA] = true;
    badAbilities[(int)Constants::EXILEDEATH] = true;
    badAbilities[(int)Constants::GAINEDEXILEDEATH] = true;
    badAbilities[(int)Constants::HANDDEATH] = true;
    badAbilities[(int)Constants::GAINEDHANDDEATH] = true;
    badAbilities[(int)Constants::INPLAYDEATH] = true;
    badAbilities[(int)Constants::COUNTERDEATH] = true;
    badAbilities[(int)Constants::INPLAYTAPDEATH] = true;
    badAbilities[(int)Constants::DOUBLEFACEDEATH] = true;
    badAbilities[(int)Constants::GAINEDDOUBLEFACEDEATH] = true;
    badAbilities[(int)Constants::WEAK] = true;
    badAbilities[(int)Constants::NOLIFEGAIN] = true;
    badAbilities[(int)Constants::NOLIFEGAINOPPONENT] = true;
    badAbilities[(int)Constants::MUSTBLOCK] = true;
    badAbilities[(int)Constants::FLYERSONLY] = true;
    badAbilities[(int)Constants::TREASON] = true;
    badAbilities[(int)Constants::SHACKLER] = true;

    if (AInstantBasicAbilityModifierUntilEOT * abi = dynamic_cast<AInstantBasicAbilityModifierUntilEOT *>(a))
    {
        int result = badAbilities[abi->ability] ? BAKA_EFFECT_BAD : BAKA_EFFECT_GOOD;
        return (abi->value > 0) ? result : -result;
    }
    if (ABasicAbilityModifier * abi = dynamic_cast<ABasicAbilityModifier *>(a))
    {
        int result = (badAbilities[abi->ability]) ? BAKA_EFFECT_BAD : BAKA_EFFECT_GOOD;
        return (abi->modifier > 0) ? result : -result;
    }
    if (ABasicAbilityAuraModifierUntilEOT * abi = dynamic_cast<ABasicAbilityAuraModifierUntilEOT *>(a))
        return abilityEfficiency(abi->ability, p, mode);
    if (dynamic_cast<AManaProducer*> (a))
        return BAKA_EFFECT_GOOD;
    return BAKA_EFFECT_DONTKNOW;
}

//Returns the "X" cost that was paid for a spell
int AbilityFactory::computeX(Spell * spell, MTGCardInstance * card)
{
    if (spell)
        return spell->computeX(card);
    if(card) return card->X;
    return 0;
}

//Does this auto= line act on the target the spell was cast with? A line without a target of its own
//does (damage:2, destroy && life:2 controller); one that names whom it affects does not (draw:1
//controller, token(...), all(...), target(...)). Only the first effect of a && chain decides, and text
//nested in brackets is ignored. The second kind happens once however many targets were chosen:
//Tandem Tactics gained 2 life per target (2026-12-14).
static bool lineUsesSpellTarget(const string & line)
{
    string s = line;
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    if (s.find("mytgt") != string::npos)
        return true;
    string flat = " ";
    int depth = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        if (c == '(' || c == '[' || c == '{')
        {
            if (!depth) flat += c;
            depth++;
        }
        else if (c == ')' || c == ']' || c == '}')
        {
            if (depth) depth--;
        }
        else if (!depth && c != '\r')
            flat += c;
    }
    size_t end = flat.find("&&");
    if (end != string::npos)
        flat = flat.substr(0, end);
    end = flat.find(" and!(");
    if (end != string::npos)
        flat = flat.substr(0, end);
    flat += " ";
    if (flat.find("targetcontroller") != string::npos || flat.find("targetedplayer") != string::npos
        || flat.find("dynamicability") != string::npos)
        return true;
    static const char * own[] = { " controller ", " opponent ", "target(", "all(", "lord(", "token(", "create(",
        "reveal:", "scry:", " emblem", "ability$!", " donothing " };
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); ++i)
        if (flat.find(own[i]) != string::npos)
            return false;
    return true;
}

int AbilityFactory::getAbilities(vector<MTGAbility *> * v, Spell * spell, MTGCardInstance * card, int id, MTGGameZone * dest)
{
    if (!card && spell)
        card = spell->source;
    if (!card)
        return 0;

    string magicText;
    if (dest)
    {
        card->graveEffects = false;
        card->exileEffects = false;
        card->commandZoneEffects = false;
        card->handEffects = false;
        for (int i = 0; i < 2; ++i)
        {
            MTGPlayerCards * zones = observer->players[i]->game;
            if (dest == zones->hand)
            {
                magicText = card->magicTexts["hand"];
                card->handEffects = true;
                break;
            }
            if (dest == zones->graveyard)
            {
                magicText = card->magicTexts["graveyard"];
                card->graveEffects = true;
                break;
            }
            if (dest == zones->stack)
            {
                magicText = card->magicTexts["stack"];
                break;
            }
            if (dest == zones->exile)
            {
                magicText = card->magicTexts["exile"];
                card->exileEffects = true;
                break;
            }
            if (dest == zones->commandzone)
            {
                magicText = card->magicTexts["commandzone"];
                card->commandZoneEffects = true;
                break;
            }
            if (dest == zones->library)
            {
                magicText = card->magicTexts["library"];
                break;
            }
            //Other zones needed ?
        }
    }
    else
    {
        if(card->previous && card->previous->morphed && !card->turningOver)
        {
            magicText = card->magicTexts["facedown"];
            card->power = 2;
            card->life = 2;
            card->toughness = 2;
            card->setColor(0,1);
            card->name = "Morph";
            card->types.clear();
            string cre = "Creature";
            card->setType(cre.c_str());
            for(size_t i = 0; i < card->basicAbilities.size(); i++) {
                if(i != Constants::GAINEDEXILEDEATH && i != Constants::GAINEDHANDDEATH && i != Constants::GAINEDDOUBLEFACEDEATH && 
                    i != Constants::DUNGEONCOMPLETED && i != Constants::PERPETUALDEATHTOUCH && i != Constants::PERPETUALLIFELINK)
                    card->basicAbilities[i] = 0; // Try to keep the original special abilities on card morph.
            }
            card->getManaCost()->resetCosts();
        }
        else if(card && !card->morphed && card->turningOver)
        {
            card->power += card->origpower-2;
            card->life += card->origtoughness-2;
            card->toughness += card->origtoughness-2;
            card->setColor(0,1);
            card->name = card->model->data->name;
            card->types = card->model->data->types;
            card->colors = card->model->data->colors;
            card->basicAbilities |= card->model->data->basicAbilities;
            ManaCost * copyCost = card->model->data->getManaCost();
            card->getManaCost()->copy(copyCost);
            magicText = card->model->data->magicText;
            string faceupC= card->magicTexts["faceup"];
            magicText.append("\n");
            magicText.append(faceupC);
        }
        else if(card && card->hasType(Subtypes::TYPE_EQUIPMENT) && card->target)
        {
            //A flipped card (craft, transform) keeps its FRONT face as its model; its current face's text is
            //magicText. Reading the model made an attached Sovereign's Macuahuitl (crafted from Idol of the
            //Deep King) re-run Idol's "2 damage to any target" and lose its own +2/+0 (John, 2026-09-13).
            //isFlipped cannot tell: AAFlip::testDestroy resets it to 0 straight after the flip. nameOrig is
            //set by the first flip and stays, and magicText always holds the face currently showing.
            magicText = (!card->nameOrig.empty() && card->magicText.size()) ? card->magicText : card->model->data->magicText;
            string equipText = card->magicTexts["skill"];
            magicText.append("\n");
            magicText.append(equipText);
        }
        else
        {
            magicText = card->magicText;
        }
    }
    if (card->alias && magicText.size() == 0 && !dest)
    {
        MTGCard * c = MTGCollection()->getCardById(card->alias);
        if (!c)
            return 0;
        magicText = c->data->magicText;
    }
    string line;
    int size = magicText.size();
    if (size == 0)
        return 0;
    size_t found;
    int result = id;

    magicText = AutoLineMacro::Process(magicText);

    while (magicText.size())
    {
        found = magicText.find("\n");
        if (found != string::npos)
        {
            line = magicText.substr(0, found);
            magicText = magicText.substr(found + 1);
        }
        else
        {
            line = magicText;
            magicText = "";
        }
        //Each line starts clean. A part lifted out of one line and not used up there (the inside of
        //"emblem transforms((...)) uynt") stayed here, so the next line's own part was not lifted out
        //and the parser read what was nested in it as the whole effect: chapter III of Summon:
        //Yojimbo did nothing while chapter II, the same text, worked.
        storedPayString.clear();
        storedString.clear();
        storedAbilityString.clear();
        storedAndAbility.clear();
        MTGAbility * a = parseMagicLine(line, result, spell, card, false, false, dest);
        if (a)
        {
            a->usesSpellTarget = lineUsesSpellTarget(line);
            v->push_back(a);
            result++;
        }
        else
        {
            DebugTrace("ABILITYFACTORY ERROR: Parser returned NULL " + magicText);
        }
    }
    return result;
}

//Some basic functionalities that can be added automatically in the text file
/*
 * Several objects are computed from the text string, and have a direct influence on what action we should take
 * (direct impact on the game such as draw a card immediately, or create a New GameObserver and add it to the Abilities,etc..)
 * These objects are:
 *   - trigger (if there is an "@" in the string, this is a triggered ability)
 *   - target (if there ie a "target(" in the string, then this is a TargetAbility)
 *   - doTap (a dirty way to know if tapping is included in the cost...
 */
//"up to two" and none is chosen: what is done to them must not be done to the card itself
static bool isForTheTarget(MTGAbility * a)
{
    MTGAbility * core = AbilityFactory::getCoreAbility(a);
    if (dynamic_cast<MayAbility *>(a) || dynamic_cast<TargetAbility *>(a) || dynamic_cast<ALord *>(a) || dynamic_cast<ATokenCreator *>(core)
        || dynamic_cast<ATargetedAbilityCreator *>(core))
        return false;
    int who = TargetChooser::UNSET;
    if (AbilityTP * mine = dynamic_cast<AbilityTP *>(core))
        who = mine->who;
    else if (ActivatedAbilityTP * other = dynamic_cast<ActivatedAbilityTP *>(core))
        who = other->who;
    return who == TargetChooser::UNSET || who == TargetChooser::TARGET_CONTROLLER || who == TargetChooser::TARGET_OWNER;
}

int AbilityFactory::magicText(int id, Spell * spell, MTGCardInstance * card, int mode, TargetChooser * tc, MTGGameZone * dest)
{try{
    int dryMode = 0;
    if (!spell && !dest)
        dryMode = 1;

    vector<MTGAbility *> v;
    int result = getAbilities(&v, spell, card, id, dest);
    //Humility, Blood Moon: a card that enters while they are here has no abilities, also not those that do something at once
    MTGGameZone * here = spell ? spell->source->currentZone : NULL;
    const bool isSilent = spell && here && (here == observer->players[0]->game->inPlay || here == observer->players[1]->game->inPlay) && observer->mLayers->actionLayer()->lordGives(spell->source, -1);

    for (size_t i = 0; i < v.size(); ++i)
    {
        MTGAbility * a = v[i];
        if (a && isSilent && (a->oneShot || dynamic_cast<MayAbility *>(a)))
        {
            delete a;
            continue;
        }
        if (!a)
        {
            DebugTrace("ABILITYFACTORY ERROR: Parser returned NULL");
            continue;
        }

        if (dryMode)
        {
            result = abilityEfficiency(a, card->controller(), mode, tc);
            for (size_t i = 0; i < v.size(); ++i)
                SAFE_DELETE(v[i]);
            return result;
        }

        if (!a->oneShot)
        {
            // Anything involving Mana Producing abilities cannot be interrupted
            MTGAbility * core = getCoreAbility(a);
            if (dynamic_cast<AManaProducer*> (core))
                a->canBeInterrupted = false;
        }

        //"Up to N" or "any number", cast with none: what would have happened to the targets happens to
        //nothing. Left to run it hit the default target, the spell itself (moveto(hand) returned it).
        if (a->usesSpellTarget && spell && spell->source && !spell->getNbTargets()
            && observer->mayHaveNoTargets(spell->source)
            && (spell->source->hasType(Subtypes::TYPE_INSTANT) || spell->source->hasType(Subtypes::TYPE_SORCERY)))
        {
            SAFE_DELETE(a);
            continue;
        }

        bool moreThanOneTarget = a->usesSpellTarget && spell && spell->tc && spell->tc->getNbTargets() > 1;

        if(moreThanOneTarget)
            a->target = spell->getNextTarget();

        if(a->target && moreThanOneTarget) 
        {
            MayAbility * aMay = dynamic_cast<MayAbility*>(a);
            while(a->target)
            {
                if(a->oneShot)
                {
                    a->resolve();
                }
                else
                {
                    if(!aMay || (aMay && a->target == spell->tc->getNextTarget(0)))
                    {
                        MTGAbility * mClone = a->clone();
                        mClone->addToGame();
                    }
                }
                a->target = spell->getNextTarget(a->target);
            }
            SAFE_DELETE(a);
        }
        else
        {
            MTGCardInstance * etbCard = (spell && spell->source) ? spell->source : card;
            if (a->oneShot && spell && etbCard && etbCard->isInPlay(observer) && observer->mLayers
                && observer->mLayers->stackLayer() && !dynamic_cast<MayAbility *>(a)
                && observer->mLayers->stackLayer()->hasReadyTriggerCopier(etbCard->controller()))
            {
                //A bare auto= ETB normally resolves at once and never exists on the stack, so "copy target
                //triggered ability" had nothing to target (Strionic Resonator on Elvish Visionary, scenario
                //175). While its controller has such a copier ready, the ETB goes on the stack as a trigger
                //instead. The stack does not own its abilities, so `a` is not deleted (see copyStackAbility).
                a->etbTrigger = true;
                a->canBeInterrupted = true;
                observer->mLayers->stackLayer()->addAbility(a);
                for (int extra = countTriggerDoublers(observer, etbCard, NULL, etbCard); extra > 0; extra--)
                    observer->mLayers->stackLayer()->addAbility(a->clone());
            }
            else if (a->oneShot)
            {
                a->resolve();
                //Trigger doubling for ENTER-THE-BATTLEFIELD abilities. A permanent's
                //bare auto= lines are its ETB triggers, but they are oneShots resolved
                //here rather than through TriggeredAbility, so the doubler has to be
                //applied at this point too (this is the Panharmonicon path).
                //Gated on the source actually being in play, so a resolving instant or
                //sorcery - whose effects are oneShots on this same path - is untouched.
                MTGCardInstance * etbSource = (spell && spell->source) ? spell->source : card;
                if (etbSource && etbSource->isInPlay(observer))
                {
                    for (int extra = countTriggerDoublers(observer, etbSource, NULL, etbSource); extra > 0; extra--)
                        a->resolve();
                }
                delete (a);
            }
            else
            {
                a->addToGame();
                MayAbility * dontAdd = dynamic_cast<MayAbility*>(a);
                if(!dontAdd)
                {
                if (a->source)
                    a->source->cardsAbilities.push_back(a);
                else if(spell && spell->source)
                    spell->source->cardsAbilities.push_back(a);
                }
                //keep track of abilities being added to the game on each card it belongs to, this ignores p/t bonuses given
                //from other cards, or ability bonuses, making it generally easier to strip a card of it's abilities.
            }
        }
    }

    return result;
    }
    catch(exception) {
     DebugTrace("MAGIC TEST ERROR: Parser returned NULL");
    }
    return 0;
}

void AbilityFactory::addAbilities(int _id, Spell * spell)
{
    MTGCardInstance * card = spell->source;

    bool noneLeft = false;
    if (spell->tc && spell->tc->targetter && spell->getNbTargets() > 1) //those that are no legal targets any more are left alone
    {
        const vector<Targetable *> aims = spell->tc->getTargetsFrom();
        for (size_t i = 0; i < aims.size(); ++i)
        {
            if (Player * who = dynamic_cast<Player *>(aims[i]))
            {
                if (!spell->tc->canTarget(who))
                    spell->tc->removeTarget(who);
                continue;
            }
            MTGCardInstance * aim = dynamic_cast<MTGCardInstance *>(aims[i]);
            if (aim && (aim->isPhased || !spell->tc->canTarget(aim)))
                spell->tc->removeTarget(aim);
        }
        noneLeft = !spell->tc->getNbTargets();
    }
    if (noneLeft || spell->getNbTargets() == 1)
    {
        card->target = spell->getNextCardTarget();
        Player * who = noneLeft || !spell->tc->targetter ? NULL : spell->getNextPlayerTarget();
        if (noneLeft || (who && !spell->tc->canTarget(who)) || (card->target && (!spell->tc->canTarget(card->target) || card->target->isPhased)))
        {
            MTGPlayerCards * zones = card->controller()->game;
            zones->putInZone(card, spell->from, card->alternateCostPaid[ManaCost::MANA_PAID_WITH_FLASHBACK] > 0 ? static_cast<MTGGameZone *>(card->owner->game->exile) : card->owner->game->graveyard);
            return; //fizzle
        }
        card->playerTarget = spell->getNextPlayerTarget();
    } 
    if(!card->playerTarget && card->previous && card->previous->playerTarget)
        card->playerTarget = card->previous->playerTarget;//instants seem to forget as they travel from zone to zone.
    _id = magicText(_id, spell);

    MTGPlayerCards * zones = card->controller()->game;

    int id = card->alias;
    switch (id)
    {
    //what these do, they do to their target: a copy, or a card that was put into play without being cast, may have none
    case 1143: case 1176: case 1194: case 1215: case 1288: case 129767:
        if (!card->target)
            id = 0;
        break;
    case 1152: case 1191: case 1227: case 1257: case 1282: case 1312: case 1358:
        if (!card->target && !spell->getNextSpellTarget())
            id = 0;
        break;
    case 1156: case 129750: case 130369:
        if (!spell->getNextDamageableTarget())
            id = 0;
        break;
    default:
        break;
    }
    switch (id)
    {
    case 1092: //Aladdin's lamp
    {
        AAladdinsLamp * ability = NEW AAladdinsLamp(observer, _id, card);
        observer->addObserver(ability);
        break;
    }
    case 1095: //Armageddon clock
    {
        AArmageddonClock * ability = NEW AArmageddonClock(observer, _id, card);
        observer->addObserver(ability);
        break;
    }

    case 1191: //Blue Elemental Blast
    {
        if (card->target)
        {
            card->target->controller()->game->putInGraveyard(card->target);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            observer->mLayers->stackLayer()->Fizzle(starget);
        }
        break;
    }
    case 1282: //Chaoslace
    {
        if (card->target)
        {
            card->target->setColor(Constants::MTG_COLOR_RED, 1);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            starget->source->setColor(Constants::MTG_COLOR_RED, 1);
        }
        break;
    }
    case 1335: //Circle of protection : black
    {
        observer->addObserver(NEW ACircleOfProtection(observer, _id, card, Constants::MTG_COLOR_BLACK));
        break;
    }
    case 1336: //Circle of protection : blue
    {
        observer->addObserver(NEW ACircleOfProtection(observer, _id, card, Constants::MTG_COLOR_BLUE));
        break;
    }
    case 1337: //Circle of protection : green
    {
        observer->addObserver(NEW ACircleOfProtection(observer, _id, card, Constants::MTG_COLOR_GREEN));
        break;
    }
    case 1338: //Circle of protection : red
    {
        observer->addObserver(NEW ACircleOfProtection(observer, _id, card, Constants::MTG_COLOR_RED));
        break;
    }
    case 1339: //Circle of protection : white
    {
        observer->addObserver(NEW ACircleOfProtection(observer, _id, card, Constants::MTG_COLOR_WHITE));
        break;
    }
    case 1102: //Conservator
    {
        observer->addObserver(NEW AConservator(observer, _id, card));
        break;
    }

    case 1103: //Crystal Rod
    {
        
        std::vector<int16_t> cost;
        cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        cost.push_back(1);
        ASpellCastLife* ability = NEW ASpellCastLife(observer, _id, card, Constants::MTG_COLOR_BLUE, NEW ManaCost(cost, 1), 1);
        observer->addObserver(ability);
        break;
    }
    case 1152: //Deathlace
    {
        if (card->target)
        {
            card->target->setColor(Constants::MTG_COLOR_BLACK, 1);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            starget->source->setColor(Constants::MTG_COLOR_BLACK, 1);
        }
        break;
    }

    case 1291: //Fireball
    {
        int x = computeX(spell, card);
        observer->addObserver(NEW AFireball(observer, _id, card, spell, x));
        break;
    }
    case 1113: //Iron Star
    {
        
        std::vector<int16_t> cost;
        cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        cost.push_back(1);
        ASpellCastLife* ability = NEW ASpellCastLife(observer, _id, card, Constants::MTG_COLOR_RED, NEW ManaCost(cost, 1), 1);
        observer->addObserver(ability);
        break;
    }
    case 1351: // Island Sanctuary
    {
        observer->addObserver(NEW AIslandSanctuary(observer, _id, card));
        break;
    }
    case 1114: //Ivory cup
    {
        std::vector<int16_t> cost;
        cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        cost.push_back(1);
        ASpellCastLife* ability = NEW ASpellCastLife(observer, _id, card, Constants::MTG_COLOR_WHITE, NEW ManaCost(cost, 1), 1);
        observer->addObserver(ability);
        break;
    }
    case 1117: //Jandors Ring
    {
        observer->addObserver(NEW AJandorsRing(observer, _id, card));
        break;
    }
    case 1257: //Lifelace
    {
        if (card->target)
        {
            card->target->setColor(Constants::MTG_COLOR_GREEN, 1);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            starget->source->setColor(Constants::MTG_COLOR_GREEN, 1);
        }
        break;
    }
    case 1124: //Mana Vault (the rest is softcoded!)
    {
        observer->addObserver(NEW ARegularLifeModifierAura(observer, _id + 2, card, card, MTG_PHASE_DRAW, -1, 1));
        break;
    }
    case 1215: //Power Leak
    {
        observer->addObserver(NEW APowerLeak(observer, _id, card, card->target));
        break;
    }
    case 1358: //Purelace
    {
        if (card->target)
        {
            card->target->setColor(Constants::MTG_COLOR_WHITE, 1);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            starget->source->setColor(Constants::MTG_COLOR_WHITE, 1);
        }
        break;
    }
    case 1312: //Red Elemental Blast
    {
        if (card->target)
        {
            card->target->controller()->game->putInGraveyard(card->target);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            observer->mLayers->stackLayer()->Fizzle(starget);
        }
        break;
    }

    case 1139: //The Rack
    {
        observer->addObserver(NEW ALifeZoneLink(observer, _id, card, MTG_PHASE_UPKEEP, -3));
        break;
    }

    case 1140: //Throne of Bone
    {
        std::vector<int16_t> cost;
        cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        cost.push_back(1);
        ASpellCastLife* ability = NEW ASpellCastLife(observer, _id, card, Constants::MTG_COLOR_BLACK, NEW ManaCost(cost, 1), 1);
        observer->addObserver(ability);
        break;
    }

    case 1142: //Wooden Sphere
    {
        std::vector<int16_t> cost;
        cost.push_back(Constants::MTG_COLOR_ARTIFACT);
        cost.push_back(1);
        ASpellCastLife* ability = NEW ASpellCastLife(observer, _id, card, Constants::MTG_COLOR_GREEN, NEW ManaCost(cost, 1), 1);
        observer->addObserver(ability);
        break;
    }
    case 1143: //Animate Dead
    {
        AAnimateDead * a = NEW AAnimateDead(observer, _id, card, card->target);
        if (!a->target) //enchants nothing
        {
            delete a;
            card->target = NULL;
            card->controller()->game->putInGraveyard(card);
            break;
        }
        observer->addObserver(a);
        card->target = ((MTGCardInstance *) a->target);
        break;
    }
    case 1156: //Drain Life
    {
        Damageable * target = spell->getNextDamageableTarget();
        int x = spell->cost->getConvertedCost() - 2; //TODO Fix that !!! + X should be only black mana, that needs to be checked !
        observer->mLayers->stackLayer()->addDamage(card, target, x);
        if (target->life < x)
            x = target->life;
        observer->currentlyActing()->gainLife(x, card);
        break;
    }
    case 1159: //Erg Raiders
    {
        AErgRaiders* ability = NEW AErgRaiders(observer, _id, card);
        observer->addObserver(ability);
        break;
    }
    case 1202: //Hurkyl's Recall
    {
        Player * player = spell->getNextPlayerTarget();
        if (player)
        {
            for (int i = 0; i < 2; i++)
            {
                MTGInPlay * inplay = observer->players[i]->game->inPlay;
                for (int j = inplay->nb_cards - 1; j >= 0; j--)
                {
                    MTGCardInstance * card = inplay->cards[j];
                    if (card->owner == player && card->hasType(Subtypes::TYPE_ARTIFACT))
                    {
                        player->game->putInZone(card, inplay, player->game->hand);
                    }
                }
            }
        }
        break;
    }
    case 1209: //Mana Short
    {
        Player * player = spell->getNextPlayerTarget();
        if (player)
        {
            MTGInPlay * inplay = player->game->inPlay;
            for (int i = 0; i < inplay->nb_cards; i++)
            {
                MTGCardInstance * current = inplay->cards[i];
                if (current->hasType(Subtypes::TYPE_LAND))
                    current->tap();
            }
            player->getManaPool()->Empty();
        }
        break;
    }
    case 1167: //Mind Twist
    {
        int xCost = computeX(spell, card);
        for (int i = 0; i < xCost; i++)
        {
            observer->opponent()->game->discardRandom(observer->opponent()->game->hand, card);
        }
        break;
    }
    case 1176: //Sacrifice
    {
        ASacrifice * ability = NEW ASacrifice(observer, _id, card, card->target);
        observer->addObserver(ability);
        break;
    }
    case 1194: //Control Magic
    {
        observer->addObserver(NEW AControlStealAura(observer, _id, card, card->target));
        break;
    }
    case 1231: //Volcanic Eruption
    {
        int x = computeX(spell, card);
        int _x = x;
        MTGCardInstance * target = spell->getNextCardTarget();
        while (target && _x)
        {
            target->destroy();
            _x--;
            target = spell->getNextCardTarget(target);
        }
        x -= _x;
        for (int i = 0; i < 2; i++)
        {
            observer->mLayers->stackLayer()->addDamage(card, observer->players[i], x);
            for (int j = 0; j < observer->players[i]->game->inPlay->nb_cards; j++)
            {
                MTGCardInstance * current = observer->players[i]->game->inPlay->cards[j];
                if (current->isCreature())
                {
                    observer->mLayers->stackLayer()->addDamage(card, current, x);
                }
            }
        }
        break;
    }
    case 1288: //EarthBind
    {
        observer->addObserver(NEW AEarthbind(observer, _id, card, card->target));
        break;
    }
    case 1344: //Eye for an Eye
    {
        Damage * damage = spell->getNextDamageTarget();
        if (damage)
        {
            observer->mLayers->stackLayer()->addDamage(card, damage->source->controller(), damage->damage);
        }
        break;
    }
    case 1243: //Fastbond
    {
        observer->addObserver(NEW AFastbond(observer, _id, card));
        break;
    }
    case 1227: //Toughtlace
    {
        if (card->target)
        {
            card->target->setColor(Constants::MTG_COLOR_BLUE, 1);
        }
        else
        {
            Spell * starget = spell->getNextSpellTarget();
            starget->source->setColor(Constants::MTG_COLOR_BLUE, 1);
        }
        break;
    }

    case 2732: //Kjeldoran Frostbeast
    {
        observer->addObserver(NEW AKjeldoranFrostbeast(observer, _id, card));
        break;
    }

        // --- addon Mirage ---

    case 3410: //Seed of Innocence
    {
        for (int i = 0; i < 2; i++)
        {
            for (int j = 0; j < observer->players[i]->game->inPlay->nb_cards; j++)
            {
                MTGCardInstance * current = observer->players[i]->game->inPlay->cards[j];
                if (current->hasType("Artifact"))
                {
                    observer->players[i]->game->putInGraveyard(current);
                    current->controller()->gainLife(current->getManaCost()->getConvertedCost(), card);
                }
            }
        }
        break;
    }

        //-- addon 10E---

    case 129767: //Threaten
    {
        observer->addObserver(NEW AInstantControlSteal(observer, _id, card, card->target));
        break;
    }
  
    case 129774: // Traumatize
    {
        int nbcards;
        Player * player = spell->getNextPlayerTarget();
        MTGLibrary * library = player->game->library;
        nbcards = (library->nb_cards) / 2;
        for (int i = 0; i < nbcards; i++)
        {
            if (library->nb_cards)
                player->game->putInZone(library->cards[library->nb_cards - 1], library, player->game->graveyard);
        }
        break;
    }
    case 130553:// Beacon of Immortality
    {
        Player * player = spell->getNextPlayerTarget();
        if (!player->inPlay()->hasAbility(Constants::CANTCHANGELIFE))
        {
            if (player->life < (INT_MAX / 4))
                player->life += player->life;
        }
        zones->putInZone(card, spell->from, zones->library);
        zones->library->shuffle();
        break;
    }
    case 135262:// Beacon of Destruction & unrest
    {
        zones->putInZone(card, spell->from, zones->library);
        zones->library->shuffle();
        break;
    }
    case 1352620:// no card: goes on the bottom of its owner's library, which is not shuffled
    {
        MTGLibrary * library = card->owner->game->library;
        MTGCardInstance * moved = zones->putInZone(card, spell->from, library);
        vector<MTGCardInstance *>::iterator it = std::find(library->cards.begin(), library->cards.end(), moved);
        if (it != library->cards.end())
        {
            library->cards.erase(it);
            library->cards.insert(library->cards.begin(), moved);
        }
        break;
    }
    case 129750: //Sudden Impact
    {
        Damageable * target = spell->getNextDamageableTarget();
        Player * p = spell->getNextPlayerTarget();
        MTGHand * hand = p->game->hand;
        int damage = hand->nb_cards;
        observer->mLayers->stackLayer()->addDamage(card, target, damage);
        break;
    }
    case 130369: // Soulblast
    {
        int damage = 0;
        Damageable * target = spell->getNextDamageableTarget();
        for (int j = card->controller()->game->inPlay->nb_cards - 1; j >= 0; --j)
        {
            MTGCardInstance * current = card->controller()->game->inPlay->cards[j];
            if (current->hasType(Subtypes::TYPE_CREATURE))
            {
                card->controller()->game->putInGraveyard(current);
                damage += current->getCurrentPower();
            }
        }
        observer->mLayers->stackLayer()->addDamage(card, target, damage);
        break;
    }

    case 129698: // Reminisce
    {
        int nbcards;
        Player * player = spell->getNextPlayerTarget();
        MTGLibrary * library = player->game->library;
        MTGGraveyard * graveyard = player->game->graveyard;
        nbcards = (graveyard->nb_cards);
        for (int i = 0; i < nbcards; i++)
        {
            if (graveyard->nb_cards)
                player->game->putInZone(graveyard->cards[graveyard->nb_cards - 1], graveyard, library);
        }
        library->shuffle();
        break;
    }

        // --- addon Ravnica---

    case 89114: //Psychic Drain
    {
        Player * player = spell->getNextPlayerTarget();
        MTGLibrary * library = player->game->library;
        int x = computeX(spell, card);
        for (int i = 0; i < x; i++)
        {
            if (library->nb_cards)
                player->game->putInZone(library->cards[library->nb_cards - 1], library, player->game->graveyard);
        }
        observer->currentlyActing()->gainLife(x, card);
        break;
    }

    default:
        break;
    }

    /* We want to get rid of these basicAbility things.
     * basicAbilities themselves are alright, but creating New object depending on them is dangerous
     * The main reason is that classes that add an ability to a card do NOT create these objects, and therefore do NOT
     * Work.
     * For example, setting EXALTED for a creature is not enough right now...
     * It shouldn't be necessary to add an object. State based abilities could do the trick
     */

    if (card->basicAbilities[(int)Constants::EXALTED])
    {
        observer->addObserver(NEW AExalted(observer, _id, card));
    }

    //Prowess. Constants::PROWESS was declared and never read, so every card wrote the trigger
    //out longhand - 49 of the 50 that carry the keyword had the identical auto= line, and the
    //ones that forgot (Agent of Atlas, Iguana Parrot, Queen Brahne) simply had prowess in name
    //only, twice slipping past an audit because the keyword LOOKED like the implementation.
    //Parsing the canonical line here rather than writing a new ability class is deliberate:
    //the semantics are then identical to what those 49 cards already shipped, by construction.
    //Same trick the crew marker uses in TapTargetCost::doPay.
    //NOTE the caveat in the comment above: this fires from the card's own abilities, so prowess
    //GRANTED to a creature later does not come through here. Wizard's Staff, which grants it to
    //the equipped creature, therefore keeps its teach(creature) transforms(...) form.
    if (card->basicAbilities[(int)Constants::PROWESS])
    {
        MTGAbility * prowess = parseMagicLine("@movedto(*[-creature]|mystack):1/1 ueot", _id, spell, card);
        if (prowess)
        {
            prowess->addToGame();
            if (prowess->source)
                prowess->source->cardsAbilities.push_back(prowess);
        }
    }

    if (card->basicAbilities[(int)Constants::FLANKING])
    {
        observer->addObserver(NEW AFlankerAbility(observer, _id, card));
    }

    if(card->basicAbilities[(int)Constants::MODULAR])
    {
        AModularAbility * ability = NEW AModularAbility(observer, _id, card, card, card->getModularValue());
        observer->addObserver(ability);
    }

    const int HomeAbilities[] = {(int)Constants::FORESTHOME, (int)Constants::ISLANDHOME, (int)Constants::MOUNTAINHOME, (int)Constants::SWAMPHOME, (int)Constants::PLAINSHOME};
    const char * HomeLands[] = {"forest", "island", "mountain", "swamp", "plains"};

    for (unsigned int i = 0; i < sizeof(HomeAbilities)/sizeof(HomeAbilities[0]); ++i)
    {
        if (card->basicAbilities[HomeAbilities[i]])
            observer->addObserver(NEW AStrongLandLinkCreature(observer, _id, card, HomeLands[i]));
    }

    if(card->previous && card->previous->previous && card->previous->previous->suspended)
        card->basicAbilities[(int)Constants::HASTE] = 1;

    if (card->hasType(Subtypes::TYPE_INSTANT) || card->hasType(Subtypes::TYPE_SORCERY))
    {
        MTGPlayerCards * zones = card->controller()->game;
        MTGPlayerCards * Endzones = card->owner->game;//put them in thier owners respective zones as per rules.
        if (card->basicAbilities[(int)Constants::EXILEDEATH] || card->basicAbilities[(int)Constants::GAINEDEXILEDEATH] || (card->basicAbilities[(int)Constants::HASDISTURB] && card->alternateCostPaid[ManaCost::MANA_PAID_WITH_RETRACE] == 1))
        {
            card->basicAbilities[(int)Constants::GAINEDEXILEDEATH] = 0;
            card->controller()->game->putInZone(card, card->getCurrentZone(), card->owner->game->exile);
        }
        else if (card->basicAbilities[(int)Constants::DOUBLEFACEDEATH] || card->basicAbilities[(int)Constants::GAINEDDOUBLEFACEDEATH])
        {
            card->basicAbilities[(int)Constants::GAINEDDOUBLEFACEDEATH] = 0;
            card->controller()->game->putInZone(card, card->getCurrentZone(), card->owner->game->temp);
        }
        else if (card->basicAbilities[(int)Constants::HANDDEATH] || card->basicAbilities[(int)Constants::GAINEDHANDDEATH])
        {
            card->basicAbilities[(int)Constants::GAINEDHANDDEATH] = 0;
            card->controller()->game->putInZone(card, card->getCurrentZone(), card->owner->game->hand);
        }
        else if (card->alternateCostPaid[ManaCost::MANA_PAID_WITH_BUYBACK] > 0)
        {
            card->alternateCostPaid[ManaCost::MANA_PAID_WITH_BUYBACK] = 0;
            zones->putInZone(card, zones->stack, Endzones->hand);
        }
        else if (card->alternateCostPaid[ManaCost::MANA_PAID_WITH_FLASHBACK] > 0)
        {
            zones->putInZone(card, zones->stack, Endzones->exile);
        }
        else
        {
            zones->putInZone(card, zones->stack, Endzones->graveyard);
        }
    }

}

//mehods used in parseMagicLine()

//ManaRedux -> manaredux(colorless,+2)
//          -> manaredux(green,-2)
MTGAbility * AbilityFactory::getManaReduxAbility(string s, int id, Spell *, MTGCardInstance *card, MTGCardInstance *target)
{
    int color = -1;
    string manaCost = s.substr(s.find(",") + 1);
    replace(manaCost.begin(), manaCost.end(), ')', ' ');
    trim(manaCost);
    const string ColorStrings[] = { Constants::kManaColorless, Constants::kManaGreen, Constants::kManaBlue, Constants::kManaRed, Constants::kManaBlack, Constants::kManaWhite };

    for (unsigned int i = 0; i < sizeof(ColorStrings)/sizeof(ColorStrings[0]); ++i)
    {
        if (s.find(ColorStrings[i]) != string::npos)
        {
            color = i;
            break;
        }
    }
    if (color == -1)
    {
        DebugTrace("An error has happened in creating a Mana Redux Ability! " << s );
        return NULL;
    }
    // figure out the mana cost
    int amount = 0;
    WParsedInt * value = NEW WParsedInt(manaCost, NULL, card);
    if(value){
        amount = value->getValue();
        SAFE_DELETE(value);
    }
    AAlterCost * change = NEW AAlterCost(observer, id, card, target, amount, color);
    if (s.find("odrewcount") != string::npos)
        change->changing = manaCost;
    return change;
}

vector<void*> MTGAbility::deletedpointers;

MTGAbility::MTGAbility(const MTGAbility& a): ActionElement(a)
{
    //Todo get rid of menuText, it is only used as a placeholder in getMenuText, for something that could be a string
    for (int i = 0; i < 50; ++i)
    {
        menuText[i] = a.menuText[i];
    }

    game = a.game;

    oneShot = a.oneShot;
    forceDestroy = a.forceDestroy;
    forcedAlive = a.forcedAlive;
    menuPreviewCard = a.menuPreviewCard;
    menuPreviewCard2 = a.menuPreviewCard2;
    canBeInterrupted = a.canBeInterrupted;
    etbTrigger = a.etbTrigger;
    usesSpellTarget = a.usesSpellTarget;

    //costs get copied, and will be deleted in the destructor
    mCost = a.mCost ? NEW ManaCost(a.mCost) : NULL;

    //alternative costs are not deleted in the destructor...who deletes them???
    alternative = a.alternative; // ? NEW ManaCost(a.alternative) : NULL;
    BuyBack = a.BuyBack; //? NEW ManaCost(a.BuyBack) : NULL;
    FlashBack = a.FlashBack; // ? NEW ManaCost(a.FlashBack) : NULL;
    Retrace = a.Retrace;// ? NEW ManaCost(a.Retrace) : NULL;
    Bestow = a.Bestow;
    morph =  a.morph;  //? NEW ManaCost(a.morph) : NULL;
    suspend = a.suspend;// ? NEW ManaCost(a.suspend) : NULL;

    //Those two are pointers, but we don't delete them in the destructor, no need to copy them
    target = a.target;
    source = a.source;

    aType = a.aType;
    naType = a.naType;
    abilitygranted = a.abilitygranted;
    
};

MTGAbility::MTGAbility(GameObserver* observer, int id, MTGCardInstance * card) :
    ActionElement(id)
{
    game = observer;
    source = card;
    target = card;
    aType = MTGAbility::UNKNOWN;
    naType = MTGAbility::UNKNOWN;
    abilitygranted = 0;
    alternative = BuyBack = FlashBack = Retrace = Bestow = morph = suspend = NULL;
    menuText[0] = 0;
    mCost = NULL;
    forceDestroy = 0;
    forcedAlive = 0;
    menuPreviewCard = NULL;
    menuPreviewCard2 = NULL;
    oneShot = 0;
    canBeInterrupted = true;
    etbTrigger = false;
    usesSpellTarget = true;
}

MTGAbility::MTGAbility(GameObserver* observer, int id, MTGCardInstance * _source, Targetable * _target) :
    ActionElement(id)
{
    game = observer;
    source = _source;
    target = _target;
    aType = MTGAbility::UNKNOWN;
    naType = MTGAbility::UNKNOWN;
    abilitygranted = 0;
    alternative = BuyBack = FlashBack = Retrace = Bestow = morph = suspend = NULL;
    menuText[0] = 0;
    mCost = NULL;
    forceDestroy = 0;
    forcedAlive = 0;
    menuPreviewCard = NULL;
    menuPreviewCard2 = NULL;
    oneShot = 0;
    canBeInterrupted = true;
    etbTrigger = false;
    usesSpellTarget = true;
}

void MTGAbility::setCost(ManaCost * cost, bool forceDelete)
{
    if (mCost) {
        DebugTrace("WARNING: Mtgability.cpp, attempt to set cost when previous cost is not null");
        if (forceDelete)
            delete(mCost);
    }
    mCost = cost;
}

void MTGAbility::reach(CardRefs & refs)
{
    ActionElement::reach(refs);
    refs.add(source);
    refs.add(target);
    refs.add(mCost);
    if (NestedAbility * nested = dynamic_cast<NestedAbility *>(this))
        refs.add(nested->ability);
}

void MTGAbility::forget(const std::set<ActionElement *> & gone)
{
    if (NestedAbility * nested = dynamic_cast<NestedAbility *>(this))
    {
        if (gone.count(nested->ability))
            nested->ability = NULL;
        else if (nested->ability)
            nested->ability->forget(gone);
    }
}

void ActivatedAbility::reach(CardRefs & refs)
{
    MTGAbility::reach(refs);
    refs.add(sideEffect);
}

void ListMaintainerAbility::reach(CardRefs & refs)
{
    MTGAbility::reach(refs);
    for (map<MTGCardInstance *, bool>::iterator it = cards.begin(); it != cards.end(); ++it)
        refs.add(it->first);
    for (map<MTGCardInstance *, bool>::iterator it = checkCards.begin(); it != checkCards.end(); ++it)
        refs.add(it->first);
}

void GenericTriggeredAbility::reach(CardRefs & refs)
{
    TriggeredAbility::reach(refs);
    refs.add(t);
    refs.add(destroyCondition);
    for (queue<Targetable *> waiting = targets; !waiting.empty(); waiting.pop())
        refs.add(waiting.front());
}

int MTGAbility::stillInUse(MTGCardInstance * card)
{
    if (card == source || card == target)
        return 1;
    return 0;
}

MTGAbility::~MTGAbility()
{
    SAFE_DELETE(mCost);
}

int MTGAbility::addToGame()
{
    game->addObserver(this);
    return 1;
}

int MTGAbility::removeFromGame()
{
    game->removeObserver(this);
    return 1;
}

//returns 1 if this ability needs to be removed from the list of active abilities
int MTGAbility::testDestroy()
{
    if(waitingForAnswer)
        return 0;
    if(forceDestroy == 1)
        return 1;
    if(forceDestroy == -1)
        return 0;
    if(source->handEffects && game->isInHand(source))
        return 0;
    if(source->graveEffects && game->isInGrave(source))
        return 0;
    if(source->exileEffects && game->isInExile(source))
        return 0;
    if(source->commandZoneEffects && game->isInCommandZone(source))
        return 0;
    if(forcedAlive == 1)
        return 0;
    if(game->mLayers->stackLayer()->has(this)) //Moved here to avoid a random crash (e.g. blasphemous act)
        return 0;
    if(!game->isInPlay(source))
        return 1;
    if(target && !dynamic_cast<Player*>(target) && !game->isInPlay((MTGCardInstance *) target))
    {
        //a card with bestow is a creature again when the enchanted creature is gone, and keeps what it can do
        if ((!dynamic_cast<TriggeredAbility *>(this) && !dynamic_cast<ActivatedAbility *>(this))
            || !source->getManaCost()->getBestow() || (source->hasSubtype(Subtypes::TYPE_AURA) && !source->isBestowed))
            return 1;
        target = source;
    }
    return 0;
}

int MTGAbility::fireAbility()
{
    if (canBeInterrupted)
        game->mLayers->stackLayer()->addAbility(this);
    else
        resolve();
    return 1;
}

ostream& MTGAbility::toString(ostream& out) const
{
    return out << "MTGAbility ::: menuText : " << menuText << " ; game : " << game << " ; forceDestroy : " << forceDestroy
                    << " ; mCost : " << mCost << " ; target : " << target << " ; aType : " << aType << " ; source : " << source;
}

Player * MTGAbility::getPlayerFromTarget(Targetable * target)
{
    if (!target)
        return NULL;

    if (MTGCardInstance * cTarget = dynamic_cast<MTGCardInstance *>(target))
        return cTarget->controller();

    if (Player * cPlayer = dynamic_cast<Player *>(target))
        return cPlayer;

    return ((Interruptible *) target)->source->controller();
}

Player * MTGAbility::getPlayerFromDamageable(Damageable * target)
{
    if (!target)
        return NULL;

    if (target->type_as_damageable == Damageable::DAMAGEABLE_MTGCARDINSTANCE)
        return ((MTGCardInstance *) target)->controller();

    return (Player *) target;
}

//

NestedAbility::NestedAbility(MTGAbility * _ability)
{
    ability = _ability;
}

void MTGAbility::propagateSource(MTGAbility * a, MTGCardInstance * newSource)
{
    if (!a || !newSource)
        return;
    a->source = newSource;
    //The cost's extra costs ({T}, sacrifice this...) carry their own source, set when the
    //ability was parsed - the lord's card. Left alone, a lord-granted "{T}: Add {G}{G}"
    //(Rok-Tahk, Citanul Hierophants) checked the LORD for tapped/summoning sickness, so it
    //could not be used the turn the lord arrived, and paying it tapped the lord.
    ManaCost * cost = a->getCost();
    if (cost && cost->extraCosts)
    {
        cost->extraCosts->source = newSource;
        for (size_t i = 0; i < cost->extraCosts->costs.size(); ++i)
            if (cost->extraCosts->costs[i])
                cost->extraCosts->costs[i]->setSource(newSource);
    }
    //Wrappers (GenericActivatedAbility & co) hold the real effect nested
    //inside; resolve() forwards target but reads source from the child.
    if (NestedAbility * na = dynamic_cast<NestedAbility *>(a))
    {
        if (na->ability != a) //defensive: avoid pathological self-nesting
            propagateSource(na->ability, newSource);
    }
    if (MultiAbility * ma = dynamic_cast<MultiAbility *>(a))
    {
        for (size_t i = 0; i < ma->abilities.size(); ++i)
            propagateSource(ma->abilities[i], newSource);
    }
}

//

ActivatedAbility::ActivatedAbility(GameObserver* observer, int id, MTGCardInstance * card, ManaCost * _cost, int restrictions,string limit,MTGAbility * sideEffect,string usesBeforeSideEffects,string castRestriction) :
    MTGAbility(observer, id, card), restrictions(restrictions), needsTapping(0),limit(limit),sideEffect(sideEffect),usesBeforeSideEffects(usesBeforeSideEffects),castRestriction(castRestriction)
{
    counters = limitPerTurn = uses = 0;
    costChange = 0;
    setCost(_cost);
    abilityCost = 0;
    sa = NULL;
    powerUp = false;
    resolvingPrompt = false;
    anyPlayer = false;
    costZonesFlipped = false;
    powerUpUses = 0;
}

void ActivatedAbility::setPowerUp(ManaCost * base)
{
    powerUp = true;
    powerUpBase.copyManaOnly(base);
}

//Re-derive the cost each time it is offered: full, or reduced while the card is fresh.
void ActivatedAbility::refreshPowerUpCost()
{
    ManaCost * cost = getCost();
    if (!powerUp || !cost)
        return;
    cost->copyManaOnly(&powerUpBase);
    if (source && source->fresh && source->isInPlay(game))
        cost->reduceByManaCost(source->getManaCost());
}

void ActivatedAbility::changeCost(int wanted)
{
    ManaCost * cost = getCost();
    if (!cost)
        return;
    const int own = cost->getCost(Constants::MTG_COLOR_ARTIFACT) - costChange;
    if (own + wanted < 0)
        wanted = -own; //never less than nothing
    if (wanted == costChange)
        return;
    if (cost->hasX() && game->mLayers->stackLayer()->count(0, NOT_RESOLVED))
        return; //X is worked out from the cost when the ability resolves
    if (game->mExtraPayment && game->mExtraPayment == cost->extraCosts)
        return; //being paid now
    if (wanted > costChange)
        cost->add(Constants::MTG_COLOR_ARTIFACT, wanted - costChange);
    else
        cost->remove(Constants::MTG_COLOR_ARTIFACT, costChange - wanted);
    costChange = wanted;
}

int ActivatedAbility::isReactingToClick(MTGCardInstance * card, ManaCost * mana)
{        
    if(card->isPhased)
        return 0;
    if (powerUp)
    {
        if (powerUpUses >= 1)
            return 0;
        refreshPowerUpCost();
    }
    Player * player = game->currentlyActing();
    int cPhase = game->getCurrentGamePhase();
    switch (restrictions)
    {
    case PLAYER_TURN_ONLY:
        if (player != game->currentPlayer)
            return 0;
        break;
    case OPPONENT_TURN_ONLY:
        if (player == game->currentPlayer)
            return 0;
        break;
    case AS_SORCERY:
        if (card->hasType(Subtypes::TYPE_EQUIPMENT) && card->has(Constants::EQPASINST))
            break; //Leonin Shikari: "any time you could cast an instant"
        if (player != game->currentPlayer)
            return 0;
        if (!card->hasType(Subtypes::TYPE_EQUIPMENT) && cPhase != MTG_PHASE_FIRSTMAIN && cPhase != MTG_PHASE_SECONDMAIN)
            return 0;
        if (card->hasType(Subtypes::TYPE_EQUIPMENT) && !card->has(Constants::EQPASINST) && cPhase != MTG_PHASE_FIRSTMAIN && cPhase != MTG_PHASE_SECONDMAIN)
            return 0;
        if (player->opponent()->getObserver()->mLayers->stackLayer()->count(0, NOT_RESOLVED) != 0||game->mLayers->stackLayer()->count(0, NOT_RESOLVED) != 0||player->getObserver()->mLayers->stackLayer()->count(0, NOT_RESOLVED) != 0)
            return 0;
        break;
    }
    if (restrictions >= MY_BEFORE_BEGIN && restrictions <= MY_AFTER_EOT)
    {
        if (player != game->currentPlayer)
            return 0;
        if (cPhase != restrictions - MY_BEFORE_BEGIN + MTG_PHASE_BEFORE_BEGIN)
            return 0;
    }

    if (restrictions >= OPPONENT_BEFORE_BEGIN && restrictions <= OPPONENT_AFTER_EOT)
    {
        if (player == game->currentPlayer)
            return 0;
        if (cPhase != restrictions - OPPONENT_BEFORE_BEGIN + MTG_PHASE_BEFORE_BEGIN)
            return 0;
    }

    if (restrictions >= BEFORE_BEGIN && restrictions <= AFTER_EOT)
    {
        if (cPhase != restrictions - BEFORE_BEGIN + MTG_PHASE_BEFORE_BEGIN)
            return 0;
    }
    limitPerTurn = 0;
    if(limit.size())
    {
        WParsedInt * value = NEW WParsedInt(limit.c_str(),NULL,source);
        limitPerTurn = value->getValue();
        delete value;
        //only run this check if we have a valid limit string.
        //limits on uses are based on when the ability is used, not when it is resolved
        //incrementing of counters directly after the fireability()
        //as ability limits are supposed to count the use regaurdless of the ability actually
        //resolving. this check was previously located in genericactivated, and incrementing was handled in the resolve.
        if (limitPerTurn && counters >= limitPerTurn)
            return 0;
    }
    if(castRestriction.size())
    {
        AbilityFactory af(game);
        int checkCond = af.parseCastRestrictions(card,card->controller(),castRestriction);
        if(!checkCond)
            return 0;
    }
    //A prompt opened while an effect resolves (an attack trigger's target, picked as it resolves
    //in the declare-blockers step) belongs to the effect's controller whoever is acting: the
    //defending player acts first there, so the check below refused it and the click on the
    //target fell through to the block rule (Vengeful Villagers, 2026-12-09).
    if (resolvingPrompt && card == source)
        player = source->controller();
    //Any player may activate it: whoever is acting may, and pays from their own pool (reactToClick
    //pays from currentlyActing). Pretend they control it for the check below only.
    Player * actingPlayer = player;
    if (anyPlayer && card == source && player)
        player = source->controller();
    if (card == source && source->controller() == player && (!needsTapping || (!source->isTapped()
                    && !source->tooSickToActivate())))
    {
        player = actingPlayer; //the one who pays (anyPlayer: not always the controller)
        if (anyPlayer)
            alignCostToActivator(player);
        ManaCost * cost = getCost();
        if (!cost)
            return 1;
        if(card->hasType(Subtypes::TYPE_PLANESWALKER))
        {
            // Improved the check to avoid the multiple triggers in case of abilities gained from other cards (e.g. Kasmina, Enigma Sage)
            bool turnSide = false;
            int howMany = 0;
            for(unsigned int k = 0; k < card->getObserver()->mLayers->actionLayer()->mObjects.size(); ++k)
            {
                ActivatedAbility * check = dynamic_cast<ActivatedAbility*>(card->getObserver()->mLayers->actionLayer()->mObjects[k]);
                turnSide = card->isFlipped > 0 && !card->isInPlay(card->getObserver());
                if(!turnSide && check && check->source == card){
                    if(check->counters && !card->has(Constants::CANLOYALTYTWICE))
                        return 0;
                    howMany += check->counters;
                }
            }
            if(howMany > 1)
                return 0;
            if (player != game->currentPlayer && !card->has(Constants::CANLOYALTYASINST))
                return 0;
            if (!turnSide && !card->has(Constants::CANLOYALTYASINST) && game->mLayers->stackLayer()->count(0, NOT_RESOLVED))
                return 0; //only when a sorcery could be cast
            if (!turnSide && !card->has(Constants::CANLOYALTYASINST) && (cPhase != MTG_PHASE_FIRSTMAIN && cPhase != MTG_PHASE_SECONDMAIN))
                return 0;
        }
        if (source->has(Constants::NOACTIVATED) || (source->mutation && source->parentCards.size() > 0)) // Mutated Over/Under card doesn't have to react to click anymore
            return 0;
        AbilityFactory af(game);
        MTGAbility * fmp = NULL;
        fmp = af.getCoreAbility(this);
        AManaProducer * amp = dynamic_cast<AManaProducer *> (this);
        AManaProducer * femp = dynamic_cast<AManaProducer *> (fmp);
        if (source->has(Constants::NOMANA) && (amp||femp))
            return 0;
        if(source->has(Constants::ONLYMANA) && !(amp||femp))
            return 0;
        cost->setExtraCostsAction(this, card);
        if (source->has(Constants::NOACTIVATEDTAP) && cost->extraCosts)
        {
            for(unsigned int i = 0;i < cost->extraCosts->costs.size();++i)
            {
                ExtraCost * eCost = cost->getExtraCost(i);
                if(dynamic_cast<TapCost *>(eCost))
                {
                    return 0;
                }
            }
        }
        const int anyType = card->has(Constants::ANYTYPEOFMANAABILITY);
        const bool isFromPool = !mana;
        if (!mana)
            mana = player->getManaPool();
        ManaCost * lessCost = reducedActivationCost(cost);
        ManaCost * manaCost = lessCost ? lessCost : cost;
        bool affordable;
        //Tagged mana the sources ability may not spend doesnt count (Lilypad Villages creature-only {U}).
        if (mana == player->getManaPool() && player->getManaPool()->tags.size())
        {
            ManaCost * spendable = player->getManaPool()->spendableFor(mana, source, false);
            affordable = spendable->canAfford(manaCost, anyType);
            delete spendable;
        }
        else
            affordable = mana->canAfford(manaCost, anyType);
        if (!affordable && (!isFromPool || player->getManaPool()->tags.size() || !AutoMana::isEnabled(player) || AutoMana::isBusyFighting(card) || !AutoMana::canPay(player, manaCost, card, anyType)))
        {
            SAFE_DELETE(lessCost);
            return 0;
        }
        SAFE_DELETE(lessCost);
        if (!cost->canPayExtra())
            return 0;
        return 1;
    }
    return 0;
}

//Treasure mana spent on an activation (Jetmir's Fixer): what left the pool, capped by the
//Treasure mana in it, as for a spell's cave/treasure mana in MTGRules.
static void noteTreasureManaActivating(Player * player, MTGCardInstance * source, int spent)
{
    if (!player || !source)
        return;
    if (spent < 0)
        spent = 0;
    int t = (spent < player->treasureMana) ? spent : player->treasureMana;
    source->treasureManaActivating = t;
    player->treasureMana -= t;
    player->artifactMana -= (spent < player->artifactMana) ? spent : player->artifactMana;
}

//"myhand" in an anyplayer ability's cost is the hand of whoever activates it (Oona's Prowler:
//"Discard a card" is the activator's discard). The zones are written from the controller's side,
//so while the opponent activates each my/opponent zone pair is swapped, and swapped back when the
//controller does.
void ActivatedAbility::alignCostToActivator(Player * activator)
{
    static const int mine[] = { MTGGameZone::MY_GRAVEYARD, MTGGameZone::MY_BATTLEFIELD, MTGGameZone::MY_HAND,
            MTGGameZone::MY_EXILE, MTGGameZone::MY_LIBRARY, MTGGameZone::MY_STACK, MTGGameZone::MY_REVEAL,
            MTGGameZone::MY_SIDEBOARD, MTGGameZone::MY_COMMANDZONE, MTGGameZone::MY_TEMP };
    static const int theirs[] = { MTGGameZone::OPPONENT_GRAVEYARD, MTGGameZone::OPPONENT_BATTLEFIELD,
            MTGGameZone::OPPONENT_HAND, MTGGameZone::OPPONENT_EXILE, MTGGameZone::OPPONENT_LIBRARY,
            MTGGameZone::OPPONENT_STACK, MTGGameZone::OPPONENT_REVEAL, MTGGameZone::OPPONENT_SIDEBOARD,
            MTGGameZone::OPPONENT_COMMANDZONE, MTGGameZone::OPPONENT_TEMP };
    bool wantFlip = activator && activator != source->controller();
    if (wantFlip == costZonesFlipped)
        return;
    costZonesFlipped = wantFlip;
    ManaCost * cost = getCost();
    if (!cost || !cost->extraCosts)
        return;
    for (size_t i = 0; i < cost->extraCosts->costs.size(); ++i)
    {
        TargetZoneChooser * tzc = dynamic_cast<TargetZoneChooser *>(cost->extraCosts->costs[i]->tc);
        if (!tzc)
            continue;
        for (int z = 0; z < tzc->nbzones; ++z)
            for (size_t k = 0; k < sizeof(mine) / sizeof(mine[0]); ++k)
            {
                if (tzc->zones[z] == mine[k]) { tzc->zones[z] = theirs[k]; break; }
                if (tzc->zones[z] == theirs[k]) { tzc->zones[z] = mine[k]; break; }
            }
    }
}

int ActivatedAbility::reactToClick(MTGCardInstance * card)
{
    if (!isReactingToClick(card))
        return 0;
    Player * player = game->currentlyActing();
    ManaCost * cost = getCost();
    if (cost)
    {
        if (!cost->isExtraPaymentSet())
        {
            game->mExtraPayment = cost->extraCosts;
            return 0;
        }
        if(cost->extraCosts){ // Added to check if the snow mana amount is enough to pay all the snow cost.
            int countSnow = 0;
            for(unsigned int i = 0; i < cost->extraCosts->costs.size(); i++){
                if(dynamic_cast<SnowCost*> (cost->extraCosts->costs[i]))
                    countSnow++;
            }
            if((source->controller()->snowManaG + source->controller()->snowManaU + source->controller()->snowManaR + 
                source->controller()->snowManaB + source->controller()->snowManaW + source->controller()->snowManaC) < countSnow){
                game->mExtraPayment = cost->extraCosts;
                return 0;
            }
        }
        game->receiveEvent(NEW WEventCardActivating(source)); //for @activated triggers, before a cost can move the card
        {
            ManaCost * lessForLands = reducedActivationCost(cost);
            AutoMana::prepare(player, lessForLands ? lessForLands : cost, source, source->has(Constants::ANYTYPEOFMANAABILITY));
            SAFE_DELETE(lessForLands);
        }
        cost->doPayExtra(); // Bring here brefore the normal payment to solve Snow Mana payment bug.
        ManaCost * previousManaPool = NEW ManaCost(player->getManaPool()); //what the other costs took is no part of X (Hex Parasite)
        game->currentlyActing()->getManaPool()->setSpender(source, false);
        ManaCost * lessCost = reducedActivationCost(cost);
        game->currentlyActing()->getManaPool()->pay(lessCost ? lessCost : cost);
        SAFE_DELETE(lessCost);
        SAFE_DELETE(abilityCost);
        abilityCost = previousManaPool->Diff(player->getManaPool());
        noteTreasureManaActivating(player, source, previousManaPool->getConvertedCost() - player->getManaPool()->getConvertedCost());
        delete previousManaPool;
    }
    return ActivatedAbility::activateAbility();
}

int ActivatedAbility::reactToTargetClick(Targetable * object)
{
    if (!isReactingToTargetClick(object))
        return 0;
    Player * player = game->currentlyActing();
    ManaCost * cost = getCost();
    if (cost)
    {
        if (MTGCardInstance * cObject = dynamic_cast<MTGCardInstance *>(object))
            cost->setExtraCostsAction(this, cObject);
        if (!cost->isExtraPaymentSet())
        {
            game->mExtraPayment = cost->extraCosts;
            return 0;
        }
        if(cost->extraCosts){ // Added to check if the snow mana amount is enough to pay all the snow cost.
            int countSnow = 0;
            for(unsigned int i = 0; i < cost->extraCosts->costs.size(); i++){
                if(dynamic_cast<SnowCost*> (cost->extraCosts->costs[i]))
                    countSnow++;
            }
            if((source->controller()->snowManaG + source->controller()->snowManaU + source->controller()->snowManaR + 
                source->controller()->snowManaB + source->controller()->snowManaW + source->controller()->snowManaC) < countSnow){
                game->mExtraPayment = cost->extraCosts;
                return 0;
            }
        }
        game->receiveEvent(NEW WEventCardActivating(source)); //for @activated triggers, before a cost can move the card
        {
            ManaCost * lessForLands = reducedActivationCost(cost);
            AutoMana::prepare(player, lessForLands ? lessForLands : cost, source, source->has(Constants::ANYTYPEOFMANAABILITY));
            SAFE_DELETE(lessForLands);
        }
        cost->doPayExtra(); // Bring here brefore the normal payment to solve Snow Mana payment bug.
        ManaCost * previousManaPool = NEW ManaCost(player->getManaPool()); //what the other costs took is no part of X (Hex Parasite)
        game->currentlyActing()->getManaPool()->setSpender(source, false);
        ManaCost * lessCost = reducedActivationCost(cost);
        game->currentlyActing()->getManaPool()->pay(lessCost ? lessCost : cost);
        SAFE_DELETE(lessCost);
        SAFE_DELETE(abilityCost);
        abilityCost = previousManaPool->Diff(player->getManaPool());
        noteTreasureManaActivating(player, source, previousManaPool->getConvertedCost() - player->getManaPool()->getConvertedCost());
        delete previousManaPool;
    }
    return ActivatedAbility::activateAbility();
}

ManaCost * ActivatedAbility::reducedActivationCost(ManaCost * cost)
{
    if (!cost || !source)
        return NULL;
    int generic = cost->getCost(Constants::MTG_COLOR_ARTIFACT);
    int take = 0;
    if (source->abilityCostReducers.size())
    {
        AbilityFactory af(game);
        MTGAbility * core = af.getCoreAbility(this);
        bool manaAbility = dynamic_cast<AManaProducer *>(this) || dynamic_cast<AManaProducer *>(core);
        int less = source->abilityCostReduction(manaAbility);
        take = less < generic ? less : generic;
        if (cost->getConvertedCost() - take < 1) //can't reduce the mana in that cost to less than one mana
            take = cost->getConvertedCost() - 1;
        if (take < 0)
            take = 0;
    }
    //"Equip abilities you activate that target this cost N less" has no one-mana floor.
    int equipLess = equipTargetReduction();
    if (equipLess > generic - take)
        equipLess = generic - take;
    if (equipLess > 0)
        take += equipLess;
    if (take <= 0)
        return NULL;
    ManaCost * reduced = NEW ManaCost();
    reduced->copyManaOnly(cost);
    reduced->remove(Constants::MTG_COLOR_ARTIFACT, take);
    return reduced;
}

//The discount an equip ability gets from its target (abilitycostless(N,eqptarget), Fervent
//Champion). Before a target is chosen (the click that starts the ability) it is the best discount
//among the cards it could target, so the ability can start; the chosen target's discount is what
//is paid.
int ActivatedAbility::equipTargetReduction()
{
    AEquip * eq = dynamic_cast<AEquip *>(this);
    if (!eq || eq->isReconfiguration || !eq->getActionTc())
        return 0;
    TargetChooser * etc = eq->getActionTc();
    Player * activator = game->currentlyActing();
    MTGCardInstance * chosen = etc->getNextCardTarget();
    if (chosen)
        return chosen->equipTargetCostReduction(activator);
    if (!activator)
        return 0;
    int best = 0;
    MTGGameZone * bf = activator->game->inPlay;
    for (size_t i = 0; i < bf->cards.size(); i++)
    {
        MTGCardInstance * c = bf->cards[i];
        if (!c->abilityCostReducers.size() || !etc->canTarget(c))
            continue;
        int d = c->equipTargetCostReduction(activator);
        if (d > best)
            best = d;
    }
    return best;
}

int ActivatedAbility::activateAbility()
{
    MTGAbility * fmp = NULL;
    bool wasTappedForMana = false;
    //taking foreach manaproducers off the stack and sending tapped for mana events.
    AbilityFactory af(game);
    fmp = af.getCoreAbility(this);
    AManaProducer * amp = dynamic_cast<AManaProducer *> (this);
    AManaProducer * femp = dynamic_cast<AManaProducer *> (fmp);
    ManaCost * cost = getCost();
    if((amp||femp) && cost && cost->extraCosts)
    {
        for(unsigned int i = 0; i < cost->extraCosts->costs.size();i++)
        {
            ExtraCost * tapper = dynamic_cast<TapCost*>(cost->extraCosts->costs[i]);
            if(tapper)
                needsTapping = 1;
            wasTappedForMana = true;
        }
    }
    else if(amp||femp)
    {
        if(amp)
            needsTapping = amp->tap;
        else
            needsTapping = femp->tap;
    }
    if (needsTapping && (source->isInPlay(game)|| wasTappedForMana))
    {
        if (amp||femp)
        {
            WEvent * e = NEW WEventCardTappedForMana(source, 0, 1);
            game->receiveEvent(e);
        }
    }
    //what kind of ability this is, for @activated triggers (TrCardActivated)
    bool hasTap = needsTapping || (amp && amp->tap) || (femp && femp->tap);
    bool isLoyalty = false;
    if (cost && cost->extraCosts)
    {
        for (unsigned int i = 0; i < cost->extraCosts->costs.size(); i++)
        {
            if (dynamic_cast<TapCost*>(cost->extraCosts->costs[i]))
                hasTap = true;
            CounterCost * cc = dynamic_cast<CounterCost*>(cost->extraCosts->costs[i]);
            if (cc && cc->counter && source->hasType(Subtypes::TYPE_PLANESWALKER))
            {
                string cname = cc->counter->name;
                std::transform(cname.begin(), cname.end(), cname.begin(), ::tolower);
                if (cname == "loyalty")
                    isLoyalty = true;
            }
        }
    }
    MTGCardInstance * activatedFrom = source;
    if (amp||femp)
    {
        counters++;
        if(sideEffect && usesBeforeSideEffects.size())
        {
            activateSideEffect();
        }
        this->resolve();
        game->receiveEvent(NEW WEventCardActivated(activatedFrom, true, false, hasTap));
        return 1;
    }
    counters++;
    if (powerUp)
        powerUpUses++;
    if(sideEffect && usesBeforeSideEffects.size())
    {
        activateSideEffect();
    }
    fireAbility();
    //after fireAbility, so the trigger goes on the stack above the ability it reacts to
    WEventCardActivated * activatedEvent = NEW WEventCardActivated(activatedFrom, false, isLoyalty, hasTap);
    activatedEvent->isPowerUp = powerUp;
    game->receiveEvent(activatedEvent);
    return 1;
}

void ActivatedAbility::activateSideEffect()
{
    WParsedInt * use = NEW WParsedInt(usesBeforeSideEffects.c_str(),NULL,source);
    uses = use->getValue();
    delete use;
    if(counters == uses)
    {
        sa = sideEffect->clone();
        sa->target = this->target;
        sa->source = this->source;
        if(sa->oneShot)
        {
            sa->fireAbility();
        }
        else
        {
            GenericInstantAbility * wrapper = NEW GenericInstantAbility(game, 1, source, (Damageable *) (this->target), sa);
            sa = NULL; //the wrapper deletes it
            wrapper->addToGame();
        }
    }
    return;
}

//Each copy has its own of what the destructor deletes: they were shared, and deleted once for each copy
ActivatedAbility::ActivatedAbility(const ActivatedAbility& a) :
    MTGAbility(a), abilityCost(a.abilityCost ? NEW ManaCost(a.abilityCost) : NULL), restrictions(a.restrictions), limitPerTurn(a.limitPerTurn),
    counters(a.counters), needsTapping(a.needsTapping), limit(a.limit), sideEffect(a.sideEffect ? a.sideEffect->clone() : NULL), sa(NULL),
    usesBeforeSideEffects(a.usesBeforeSideEffects), uses(a.uses), castRestriction(a.castRestriction),
    //the fork's own members: left out, a copy got whatever was in its memory, and tests failed only when others ran beside them
    powerUp(a.powerUp), resolvingPrompt(a.resolvingPrompt), anyPlayer(a.anyPlayer), costZonesFlipped(a.costZonesFlipped),
    powerUpUses(a.powerUpUses), powerUpBase(a.powerUpBase), costChange(a.costChange)
{
}

ActivatedAbility::~ActivatedAbility()
{
    SAFE_DELETE(abilityCost);
    SAFE_DELETE(sideEffect);
    SAFE_DELETE(sa);
}

ostream& ActivatedAbility::toString(ostream& out) const
{
    out << "ActivatedAbility ::: restrictions : " << restrictions << " ; needsTapping : " << needsTapping << " (";
    return MTGAbility::toString(out) << ")";
}

TargetAbility::TargetAbility(GameObserver* observer, int id, MTGCardInstance * card, TargetChooser * _tc, ManaCost * _cost, int _playerturnonly, string castRestriction) :
    ActivatedAbility(observer, id, card, _cost, _playerturnonly, "", NULL, "", castRestriction), NestedAbility(NULL) //Todo fix this mess, why do we have to pass "", NULL, "" here before cast restrictions?
{
    tc = _tc;
}

TargetAbility::TargetAbility(GameObserver* observer, int id, MTGCardInstance * card, ManaCost * _cost, int _playerturnonly, string castRestriction) :
    ActivatedAbility(observer, id, card, _cost, _playerturnonly,  "", NULL, "", castRestriction), NestedAbility(NULL) //Todo fix this mess, why do we have to pass "", NULL, "" here before cast restrictions?
{
    tc = NULL;
}

int TargetAbility::reactToTargetClick(Targetable * object)
{
    if (MTGCardInstance * cObject = dynamic_cast<MTGCardInstance *>(object))
        return reactToClick(cObject);

    if (waitingForAnswer)
    {
        if (tc->toggleTarget(object) == TARGET_OK_FULL)
        {
            waitingForAnswer = 0;
            game->mLayers->actionLayer()->setCurrentWaitingAction(NULL);
            int result = ActivatedAbility::reactToClick(source);
            //A player chosen as an ability's target is "targeted" too (Loki, God of Mischief).
            //Card targets already send WEventTarget from reactToClick; players sent nothing.
            Player * targetedPlayer = dynamic_cast<Player *>(object);
            if (result && targetedPlayer && tc->targetter)
                game->receiveEvent(NEW WEventPlayerTargeted(targetedPlayer, source));
            return result;
        }
        return 1;
    }
    return 0;
}

int TargetAbility::reactToClick(MTGCardInstance * card)
{
    if (!waitingForAnswer)
    {
        if (isReactingToClick(card))
        {
            ManaCost * cost = getCost();
            if (cost && !cost->isExtraPaymentSet())
            {
                game->mExtraPayment = cost->extraCosts;
                return 0;
            }
            if (!tc) return 0; // Fix crash on mutating cards
            if (game->mLayers->actionLayer()->isWaitingForAnswer())
                return 0; //another ability is still waiting for its target
            if (tc->canBeNone() && !tc->validTargetsExist()) //"up to one target creature", and there is none: no question
            {
                tc->initTargets();
                return ActivatedAbility::reactToClick(source);
            }
            waitingForAnswer = 1;
            game->mLayers->actionLayer()->setCurrentWaitingAction(this);
            tc->initTargets();
            tc->done = false; //it was still "no more targets" from the last time
            return 1;
        }
    }
    else
    {
        const bool none = !tc->getNbTargets() && tc->canBeNone() && (tc->done || !tc->canTarget(source)); //a click on the card itself: no target
        if (card == source && (none || (tc->targetsReadyCheck() == TARGET_OK && !tc->targetMin) || tc->targetsReadyCheck() == TARGET_OK_FULL))
        {
            waitingForAnswer = 0;
            game->mLayers->actionLayer()->setCurrentWaitingAction(NULL);
            return ActivatedAbility::reactToClick(source);
        }
        else
        {
            if (tc->toggleTarget(card) == TARGET_OK_FULL && tc->targetsReadyCheck() == TARGET_OK_FULL)
            {
                int result = ActivatedAbility::reactToClick(source);
                if (result)
                {
                    waitingForAnswer = 0;
                    game->mLayers->actionLayer()->setCurrentWaitingAction(NULL);
                    if(tc->targetter)
                    {
                    WEvent * e = NEW WEventTarget(card,source);
                    game->receiveEvent(e);
                    }
                }
                return result;
            }
            return 1;
        }
    }
    return 0;
}

void TargetAbility::Render()
{
    //TODO ?
}

bool TargetAbility::sNextTarget = false;

int TargetAbility::resolve()
{
    Targetable * t = tc->getNextTarget();
    if (t && ability)
    {
        if (abilityCost)
        {
            source->X = 0;
            ManaCost * diff = abilityCost->Diff(getCost());
            source->X = diff->hasX();
            delete (diff);
        }

        ability->target = t;
        //do nothing if the target controller responded by phasing out the target.
        if (dynamic_cast<MTGCardInstance *>(t) && ((MTGCardInstance*)t)->isPhased)
            return 0;
        Player * targetedPlyr = dynamic_cast<Player *>(t);
        if (targetedPlyr)
        {
            source->playerTarget = targetedPlyr;
        }
        if (ability->oneShot)
        {
            const bool outside = sNextTarget;
            sNextTarget = false;
            while(t)
            {
                ability->resolve();
                t = tc->getNextTarget(t);
                ability->target = t;
                sNextTarget = true;
            }
            sNextTarget = outside;
            tc->initTargets();
            return 1;
        }
        else
        {
            while(t)
            {
                MTGAbility * a = ability->clone();
                a->addToGame();
                t = tc->getNextTarget(t);
                ability->target = t;
            }
            tc->initTargets();
            return 1;
        }
    }
    return 0;
}

const string TargetAbility::getMenuText()
{
    if (ability)
        return ability->getMenuText();
    return ActivatedAbility::getMenuText();
}

TargetAbility::~TargetAbility()
{
    SAFE_DELETE(ability);
}

ostream& TargetAbility::toString(ostream& out) const
{
    out << "TargetAbility ::: (";
    return ActivatedAbility::toString(out) << ")";
}

//


TriggeredAbility::TriggeredAbility(GameObserver* observer, int id, MTGCardInstance * card, Targetable * _target) :
    MTGAbility(observer, id, card, _target)
{
}

TriggeredAbility::TriggeredAbility(GameObserver* observer, int id, MTGCardInstance * card) :
    MTGAbility(observer, id, card)
{
}

int TriggeredAbility::receiveEvent(WEvent * e)
{
    if (game->mLayers->stackLayer()->abilitiesInPhase >= ActionStack::MOST_IN_PHASE)
        return 0;
    if (triggerOnEvent(e))
    {
    if(dynamic_cast<WEventTarget*>(e) || dynamic_cast<WEventPlayerTargeted*>(e) || dynamic_cast<WEventSpellCopied*>(e))
    {
        //@targetted trigger as per mtg rules is a state based trigger
        //that resolves instantly before the event that targetted it.
        //(A player target too: left on the stack, Danitha, Spear of Agony's trigger sat there before the
        //spell was cast, so a sorcery aimed at the opponent could never be cast - Solve for Disappointment.)
        resolve();
        //Instant-resolving triggers are doubled too (prowess and cast triggers under Harmonic Prodigy,
        //Wizard's Staff) - this branch returned before the fireAbility doubling below.
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            resolve();
        return 1;
    }
    if(dynamic_cast<WEventCardSacrifice*>(e))
    {
        //sacrificed event
        //thraximundar vs bloodfore collosus, thraximundar 
        //must be able to survive a sacrificed bloodfire collosus,
        //same with mortician beetle vs phyrexian denouncer test
        resolve();
        //Instant-resolving triggers are doubled too (prowess and cast triggers under Harmonic Prodigy,
        //Wizard's Staff) - this branch returned before the fireAbility doubling below.
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            resolve();
        return 1;
    }
    if(dynamic_cast<WEventCardExploited*>(e))
    {
        //exploited event must resolve instantly or by the time they do the cards that triggered them 
        //have already been put in graveyard.
        resolve();
        //Instant-resolving triggers are doubled too (prowess and cast triggers under Harmonic Prodigy,
        //Wizard's Staff) - this branch returned before the fireAbility doubling below.
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            resolve();
        return 1;
    }
    if(dynamic_cast<WEventCardDiscard*>(e))
    {
        //discard event must resolve instantly or by the time they do the cards that triggered them 
        //have already been put in graveyard.
        resolve();
        //Instant-resolving triggers are doubled too (prowess and cast triggers under Harmonic Prodigy,
        //Wizard's Staff) - this branch returned before the fireAbility doubling below.
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            resolve();
        return 1;
    }
    WEventCardCycle * cycleCheck = dynamic_cast<WEventCardCycle*>(e);
    if(cycleCheck && cycleCheck->card == source)
    {
        resolve();
        //Instant-resolving triggers are doubled too (prowess and cast triggers under Harmonic Prodigy,
        //Wizard's Staff) - this branch returned before the fireAbility doubling below.
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            resolve();
        return 1;
        //When you cycle this card, first the cycling ability goes on the stack, 
        //then the triggered ability goes on the stack on top of it. 
        //The triggered ability will resolve before you draw a card from the cycling ability.
        //
        //The cycling ability and the triggered ability are separate. 
        //If the triggered ability is countered (with Stifle, for example, or if all its targets have become illegal), 
        //the cycling ability will still resolve and you'll draw a card.
    }
    WEventZoneChange * stackCheck = dynamic_cast<WEventZoneChange*>(e);
    if(stackCheck && (stackCheck->to == game->currentPlayer->game->stack||stackCheck->to == game->currentPlayer->opponent()->game->stack))
    {
        resolve();
        //Instant-resolving triggers are doubled too (prowess and cast triggers under Harmonic Prodigy,
        //Wizard's Staff) - this branch returned before the fireAbility doubling below.
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            resolve();
        return 1;
        //triggers that resolve from stack events must resolve instantly or by the time they do the cards that triggered them
        //have already been put in play or graveyard.
    }
        fireAbility();
        for (int extra = extraTriggerCount(e); extra > 0; extra--)
            fireAbility();
        return 1;
    }
    return 0;
}

//Trigger doubling (Harmonic Prodigy, Sanctum of All, Panharmonicon...): count the
//permanents in play whose doubleScope matches triggerSource. Each one makes the
//trigger fire one ADDITIONAL time. Firing twice is safe: ActionStack::addAbility
//wraps the ability in a fresh StackAbility per call, and StackAbility neither owns
//nor deletes the ability (its resolve() is just ability->resolve()).
int countTriggerDoublers(GameObserver * observer, MTGCardInstance * triggerSource, WEvent * e, MTGCardInstance * etbCard)
{
    if (!triggerSource || !observer || !observer->mLayers || !observer->mLayers->actionLayer())
        return 0;
    int extra = 0;
    vector<MTGCardInstance *> seenSources;
    ActionLayer * al = observer->mLayers->actionLayer();
    for (size_t i = 1; i < al->mObjects.size(); i++)
    {
        ATriggerDoubler * doubler = dynamic_cast<ATriggerDoubler *>((MTGAbility *) al->mObjects[i]);
        if (doubler && doubler->doubles(triggerSource, e, etbCard))
        {
            //One per card: equipping re-adds an Equipment's abilities, so Wizard's Staff could
            //otherwise count twice after a re-equip.
            if (std::find(seenSources.begin(), seenSources.end(), doubler->source) != seenSources.end())
                continue;
            seenSources.push_back(doubler->source);
            extra++;
        }
    }
    return extra;
}

int TriggeredAbility::extraTriggerCount(WEvent * e)
{
    return countTriggerDoublers(game, source, e);
}

void TriggeredAbility::Update(float)
{
    if (trigger())
    {
        fireAbility();
        for (int extra = extraTriggerCount(); extra > 0; extra--)
            fireAbility();
    }
}

ostream& TriggeredAbility::toString(ostream& out) const
{
    out << "TriggeredAbility ::: (";
    return MTGAbility::toString(out) << ")";
}

// Trigger
Trigger::Trigger(GameObserver* observer, int id, MTGCardInstance * source, bool once, TargetChooser * _tc)
    : TriggeredAbility(observer, id, source), mOnce(once), mActiveTrigger(true), batchOnce(false), batchSeen(-1), triggeredTurn(-1), multiplies(1), oneOrMore(false)
{
    tc = _tc;
}

int  Trigger::triggerOnEvent(WEvent * event) {
    if(!mActiveTrigger || multiplies > 1)
        return 0;

    //Abilities don't work if the card is phased
    if(source->isPhased) return 0;

    const int before = triggeredTurn;
    if (!triggerOnEventImpl(event))
        return 0;

    if (!mayTrigger()) //the event does not count, the right one may still come this turn
    {
        triggeredTurn = before;
        return 0;
    }

    if (batchOnce)
    {
        if (batchSeen == game->resolveCount)
            return 0;
        batchSeen = game->resolveCount;
    }

    if(mOnce && mActiveTrigger)
        mActiveTrigger = false;

    return 1;
}

bool Trigger::mayTrigger()
{
    if(castRestriction.size())
    {
        if(!source)
            return true;//can't check these restrictions without a source aka:in a rule.txt
        AbilityFactory af(game);
        return af.parseCastRestrictions(source,source->controller(),castRestriction) != 0;
    }
    return true;
}

//
InstantAbility::InstantAbility(GameObserver* observer, int _id, MTGCardInstance * source) :
    MTGAbility(observer, _id, source)
{
    init = 0;
    tried = false;
}

void InstantAbility::Update(float)
{
    if (!init)
    {
        init = resolve();
        tried = true;
    }
}

InstantAbility::InstantAbility(GameObserver* observer, int _id, MTGCardInstance * source, Targetable * _target) :
    MTGAbility(observer, _id, source, _target)
    {
        init = 0;
        tried = false;
    }

//Instant abilities last generally until the end of the turn
    int InstantAbility::testDestroy()
    {
        GamePhase newPhase = game->getCurrentGamePhase();
        if (newPhase != currentPhase && newPhase == MTG_PHASE_AFTER_EOT)
            return 1;
        currentPhase = newPhase;
        return 0;
    }

ostream& InstantAbility::toString(ostream& out) const
{
    out << "InstantAbility ::: init : " << init << " (";
    return MTGAbility::toString(out) << ")";
}

bool ListMaintainerAbility::canTarget(MTGGameZone * zone)
{
    if (tc)
        return tc->targetsZone(zone);
    for (int i = 0; i < 2; i++)
    {
        Player * p = game->players[i];
        if (zone == p->game->inPlay)
            return true;
    }
    return false;
}

//What an ability remembers about "once each turn"
static void usesOf(MTGAbility * a, MTGCardInstance * card, vector<int *> & uses)
{
    if (!a)
        return;
    if (ATransformer * change = dynamic_cast<ATransformer *>(a))
    {
        map<Damageable *, vector<MTGAbility *> >::iterator mine = change->newAbilities.find(card);
        for (size_t i = 0; mine != change->newAbilities.end() && i < mine->second.size(); ++i)
            usesOf(mine->second[i], card, uses);
    }
    else if (GenericTriggeredAbility * triggered = dynamic_cast<GenericTriggeredAbility *>(a))
    {
        if (Trigger * t = dynamic_cast<Trigger *>(triggered->t))
            uses.push_back(&t->triggeredTurn);
    }
    else if (ActivatedAbility * activated = dynamic_cast<ActivatedAbility *>(a))
        uses.push_back(&activated->counters);
}

static void usesOfGiven(ListMaintainerAbility * giver, MTGCardInstance * card, vector<int *> & uses)
{
    ALord * lord = dynamic_cast<ALord *>(giver);
    ATeach * teach = lord ? NULL : dynamic_cast<ATeach *>(giver);
    if (!lord && !teach)
        return;
    const map<Damageable *, MTGAbility *> & given = lord ? lord->abilities : teach->skills;
    map<Damageable *, MTGAbility *>::const_iterator mine = given.find(card);
    if (mine != given.end())
        usesOf(mine->second, card, uses);
}

void ListMaintainerAbility::updateTargets()
{
    //remove invalid ones
    vector<MTGCardInstance *> temp; //not in the order of their addresses, which is different on each machine
    for (map<MTGCardInstance *, bool>::iterator it = cards.begin(); it != cards.end(); ++it)
    {
        MTGCardInstance * card = (*it).first;
        if (!canBeInList(card) || (card->mPropertiesChangedSinceLastUpdate && isRenewed()))
        {
            temp.push_back(card);
        }
    }

    std::sort(temp.begin(), temp.end(), MTGCardInstance::isOlder);
    std::set<MTGCardInstance *> stays;
    map<MTGCardInstance *, vector<int> > usedBefore; //a card that only changed gets its abilities again: "once each turn" stays used (Stalwart Successor)
    for (size_t t = 0; t < temp.size(); ++t)
    {
        MTGCardInstance * card = temp[t];
        if (canBeInList(card))
        {
            stays.insert(card);
            vector<int *> uses;
            usesOfGiven(this, card, uses);
            for (size_t u = 0; u < uses.size(); ++u)
                usedBefore[card].push_back(*uses[u]);
        }
        cards.erase(card);
        if(!card->mutation) // Fix crash on mutating card...
            removed(card);
    }
    temp.clear();
    //add New valid ones, in zone order: battlefield first, each zone as it is laid out. They were
    //collected in a map keyed by the card's address, so an all() effect reached the cards in heap
    //order - which changed with whatever ran before. Season's Beatings gives each creature a
    //targeted damage ability, and the order of those prompts flipped between a test run alone and
    //the same test in the full suite; the script's clicks then answered the wrong prompt, a menu was
    //left open and the suite hung (2026-11-26).
    vector<MTGCardInstance *> toAdd;
    map<MTGCardInstance *, bool> found;
    for (int i = 0; i < 2; i++)
    {
        Player * p = game->players[i];
        MTGGameZone * zones[] = { p->game->inPlay, p->game->graveyard, p->game->hand, p->game->library, p->game->stack, p->game->exile, p->game->commandzone, p->game->sideboard, p->game->reveal };
        for (int k = 0; k < 9; k++)
        {
            MTGGameZone * zone = zones[k];
            if (canTarget(zone))
            {
                for (int j = 0; j < zone->nb_cards; j++)
                {
                     MTGCardInstance * card = zone->cards[j];
                    if (canBeInList(card))
                    {
                        if (cards.find(card) == cards.end() && !found[card])
                        {
                            found[card] = true;
                            toAdd.push_back(card);
                        }
                    }
                }
            }
        }
    }

    for (size_t c = 0; c < toAdd.size(); c++)
    {
        MTGCardInstance * card = toAdd[c];
        if (cards.find(card) != cards.end())
            continue; //an earlier added() brought it in already
        cards[card] = true;
        renewing = stays.count(card) != 0;
        added(card);
        renewing = false;
        map<MTGCardInstance *, vector<int> >::const_iterator before = usedBefore.find(card);
        if (before != usedBefore.end())
        {
            vector<int *> uses;
            usesOfGiven(this, card, uses);
            for (size_t u = 0; uses.size() == before->second.size() && u < uses.size(); ++u)
                *uses[u] = before->second[u];
        }
    }

    for (int i = 0; i < 2; ++i)
    {
        Player * p = game->players[i];
        if (!players[p] && canBeInList(p))
        {
            players[p] = true;
            added(p);
        }
        else if (players[p] && !canBeInList(p))
        {
            players[p] = false;
            removed(p);
        }
    }

}

void ListMaintainerAbility::checkTargets()
{
    //remove invalid ones
    map<MTGCardInstance *, bool> tempCheck;
    for (map<MTGCardInstance *, bool>::iterator it = checkCards.begin(); it != checkCards.end(); ++it)
    {
        MTGCardInstance * card = (*it).first;
        if (!canBeInList(card) || card->mPropertiesChangedSinceLastUpdate)
        {
            tempCheck[card] = true;
        }
    }

    for (map<MTGCardInstance *, bool>::iterator it = tempCheck.begin(); it != tempCheck.end(); ++it)
    {
        MTGCardInstance * card = (*it).first;
        checkCards.erase(card);
    }

    tempCheck.clear();

    //add New valid ones
    for (int i = 0; i < 2; i++)
    {
        Player * p = game->players[i];
        MTGGameZone * zones[] = { p->game->inPlay, p->game->graveyard, p->game->hand, p->game->library, p->game->stack, p->game->exile, p->game->commandzone, p->game->sideboard, p->game->reveal };
        for (int k = 0; k < 9; k++)
        {
            MTGGameZone * zone = zones[k];
            if (canTarget(zone))
            {
                for (int j = 0; j < zone->nb_cards; j++)
                {
                     MTGCardInstance * card = zone->cards[j];
                    if (canBeInList(card))
                    {
                        if (checkCards.find(card) == checkCards.end())
                        {
                            tempCheck[card] = true;
                        }
                    }
                }
            }
        }
    }
    for (map<MTGCardInstance *, bool>::iterator it = tempCheck.begin(); it != tempCheck.end(); ++it)
    {
        MTGCardInstance * card = (*it).first;
        checkCards[card] = true;
    }
}

void ListMaintainerAbility::Update(float)
{
    updateTargets();
}

//Destroy the spell -> remove all targets
int ListMaintainerAbility::destroy()
{
    while (cards.size())
    {
        MTGCardInstance * card = cards.begin()->first;
        for (map<MTGCardInstance *, bool>::iterator it = cards.begin(); it != cards.end(); ++it)
            if (MTGCardInstance::isOlder(it->first, card))
                card = it->first;
        cards.erase(card);
        if(!card->mutation) // Fix crash on mutating card...
            removed(card);
    }
    return 1;
}

ostream& ListMaintainerAbility::toString(ostream& out) const
{
    out << "ListMaintainerAbility ::: (";
    return MTGAbility::toString(out) << ")";
}

TriggerAtPhase::TriggerAtPhase(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, int _phaseId, int who, bool sourceUntapped, bool sourceTap, bool lifelost, int lifeamount, bool once) :
    TriggeredAbility(observer, id, source, target), phaseId(_phaseId), who(who), sourceUntapped(sourceUntapped), sourceTap(sourceTap),lifelost(lifelost),lifeamount(lifeamount),once(once)
{
    activeTrigger = true;
    if (game)
    {
        newPhase = game->getCurrentGamePhase();
        currentPhase = newPhase;
    }
}

    int TriggerAtPhase::trigger()
    {
        if(!activeTrigger) return 0;
        if(source->isPhased) return 0;
        if(lifelost)
        {
            int lifeloss = source->controller()->opponent()->lifeLostThisTurn;
            if(lifeloss < lifeamount)
                return 0;
        }
        if (sourceUntapped  && source->isTapped() == 1)
            return 0;
        if (sourceTap  && !source->isTapped())
            return 0;
        if (testDestroy())
            return 0; // http://code.google.com/p/wagic/issues/detail?id=426
        int result = 0;
        if (currentPhase != newPhase && newPhase == phaseId)
        {
        result = 0;
        switch (who)
        {
        case 1:
            if (game->currentPlayer == source->controller())
                result = 1;
            break;
        case -1:
            if (game->currentPlayer != source->controller())
                result = 1;
            break;
        case -2:
            if (source->target)
            {
                if (game->currentPlayer == source->target->controller())
                    result = 1;
            }
            else
            {
                if (game->currentPlayer == source->controller())
                    result = 1;
            }
            break;
        case -3:
            if (source->playerTarget)
            {
                if (game->currentPlayer == source->playerTarget)
                    result = 1;
            }
            break;
        default:
            result = 1;
            break;
        }
        if(castRestriction.size())
        {
            if(!source)
                result = 1;//can't check these restrictions without a source aka:in a rule.txt
            AbilityFactory af(game);
            int checkCond = af.parseCastRestrictions(source,source->controller(),castRestriction);
            if(!checkCond)
                result = 0;
        }

    }
        //"once": off after it has FIRED. It used to switch off on the first check, which for a phase
        //trigger is the frame after it is created, so "@each upkeep once" never fired (Chancellor of
        //the Dross's opening reveal, wagic#25).
        if(once && activeTrigger && result)
            activeTrigger = false;

    return result;
}

TriggerAtPhase* TriggerAtPhase::clone() const
{
    return NEW TriggerAtPhase(*this);
}

TriggerNextPhase::TriggerNextPhase(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, int _phaseId, int who, bool sourceUntapped, bool sourceTap, bool once) :
    TriggerAtPhase(observer, id, source, target, _phaseId, who, sourceUntapped, sourceTap, once)
{
    destroyActivated = 0;
    activeTrigger = true;
    madeOnTurn = -1;
    madeInPhase = returns = false;
}

void TriggerNextPhase::begin()
{
    if (madeOnTurn >= 0)
        return;
    madeOnTurn = game->turn;
    madeInPhase = game->getCurrentGamePhase() == phaseId;
}

int TriggerNextPhase::trigger()
{
    begin();
    if (madeInPhase && madeOnTurn == game->turn)
    {
        if (!returns || newPhase != MTG_PHASE_CLEANUP || currentPhase == newPhase)
            return 0;
        madeInPhase = false;
        destroyActivated = 2;
        return 1;
    }
    return TriggerAtPhase::trigger();
}

int TriggerNextPhase::testDestroy()
{
    begin();
    if (madeInPhase && madeOnTurn == game->turn)
        return 0;
    //dirty hack because of http://code.google.com/p/wagic/issues/detail?id=426
    if (newPhase <= phaseId && !destroyActivated)
        destroyActivated = 1;
    if (destroyActivated > 1 || (newPhase > phaseId && destroyActivated))
    {
        destroyActivated++;
        return 1;
    }
    return 0;
}

TriggerNextPhase* TriggerNextPhase::clone() const
{
    return NEW TriggerNextPhase(*this);
}

TriggerRebound::TriggerRebound(GameObserver* observer, int id, MTGCardInstance * source, Targetable * target, int _phaseId, int who, bool sourceUntapped, bool sourceTap, bool once) :
    TriggerAtPhase(observer, id, source, target, _phaseId, who, sourceUntapped, sourceTap, once)
{
    destroyActivated = 0;
    activeTrigger = true;
}

int TriggerRebound::testDestroy()
{
    if(newPhase <= phaseId && !destroyActivated && game->currentPlayer == source->controller())
        destroyActivated=1;
    if(destroyActivated > 1||(newPhase > phaseId && destroyActivated))
    {
        destroyActivated++;
        return 1;
    }
    return 0;
}

TriggerRebound* TriggerRebound::clone() const
{
    return NEW TriggerRebound(*this);
}

GenericTriggeredAbility::GenericTriggeredAbility(GameObserver* observer, int id, MTGCardInstance * _source, TriggeredAbility * _t, MTGAbility * a,
                MTGAbility * dc, Targetable * _target) :
    TriggeredAbility(observer, id, _source, _target), NestedAbility(a)
{
    if (!target)
        target = source;
    t = _t;
    ofEquipped = false;
    destroyCondition = dc;

    t->source = source;
    t->target = target;
    ability->source = source;
    ability->target = target;
    if (destroyCondition)
    {
        destroyCondition->source = source;
        destroyCondition->target = target;
    }
}

int GenericTriggeredAbility::trigger()
{
    return t->trigger();
}

int GenericTriggeredAbility::triggerOnEvent(WEvent * e)
{
    Trigger * one = dynamic_cast<Trigger *>(t);
    if (one && one->oneOrMore)
    {
        ActionStack * stack = game->mLayers->stackLayer();
        for (size_t i = 0; i < stack->mObjects.size(); ++i)
        {
            StackAbility * waits = dynamic_cast<StackAbility *>(stack->mObjects[i]);
            if (waits && waits->ability == this && waits->state == NOT_RESOLVED)
                return 0; //the cards of one mill, one discard, one Wrath go one by one, before the first of these resolves
        }
    }
    if (t->triggerOnEvent(e))
    {
        targets.push(getTriggerTarget(e, ability));
        return 1;
    }
    return 0;
}

Targetable * GenericTriggeredAbility::getTriggerTarget(WEvent * e, MTGAbility * a)
{
    TriggerTargetChooser * ttc = dynamic_cast<TriggerTargetChooser *> (a->getActionTc());
    if (ttc)
        return e->getTarget(ttc->triggerTarget);

    NestedAbility * na = dynamic_cast<NestedAbility *> (a);
    if (na)
        return getTriggerTarget(e, na->ability);

    MultiAbility * ma = dynamic_cast<MultiAbility *> (a);
    if (ma)
    {
        for (size_t i = 0; i < ma->abilities.size(); i++)
        {
            return getTriggerTarget(e, ma->abilities[i]);
        }
    }

    return NULL;
}

void GenericTriggeredAbility::setTriggerTargets(Targetable * ta, MTGAbility * a)
{
    TriggerTargetChooser * ttc = dynamic_cast<TriggerTargetChooser *> (a->getActionTc());
    if (ttc)
    {
        a->target = ta;
        ttc->target = ta;
    }

    NestedAbility * na = dynamic_cast<NestedAbility *> (a);
    if (na)
        setTriggerTargets(ta, na->ability);

    MultiAbility * ma = dynamic_cast<MultiAbility *> (a);
    if (ma)
    {
        for (size_t i = 0; i < ma->abilities.size(); i++)
        {
            setTriggerTargets(ta, ma->abilities[i]);
        }
    }
}

void GenericTriggeredAbility::Update(float dt)
{
    GamePhase newPhase = game->getCurrentGamePhase();
    t->newPhase = newPhase;
    TriggeredAbility::Update(dt);
    t->currentPhase = newPhase;
}

int GenericTriggeredAbility::resolve()
{
    if(source->isPhased) return 0;
    if (targets.size())
    {
        setTriggerTargets(targets.front(), ability);
        targets.pop();
    }
    //"At the beginning of your upkeep, if you control ...": the if has to be true now too
    TriggerAtPhase * phaseTrigger = dynamic_cast<TriggerAtPhase *>(t);
    if (phaseTrigger && phaseTrigger->castRestriction.find("type(") != string::npos)
    {
        AbilityFactory af(game);
        if (!af.parseCastRestrictions(source, source->controller(), phaseTrigger->castRestriction))
            return 0;
    }
    if (ability->oneShot)
        return ability->resolve();
    //A trigger whose effect is "this(condition) effect" checks the condition once, now. It used to
    //add a copy of the this() check to the game for good: a Saga's chapter III line that triggered
    //at lore 2 (condition false) kept watching, and at lore 3 asked for chapter III a second time,
    //beside the real lore-3 trigger. The chapter II copy kept a pointer to the MayAbility it had
    //started, which deletes itself, and at lore 3 removed whatever object now sat at that address.
    //When malloc happened to put the stray chapter III prompt there, it vanished and the Saga
    //worked; any change in object sizes made Summon: Primal Garuda stall with a prompt left over.
    AThis * condition = dynamic_cast<AThis *>(ability);
    if (condition && !condition->keepWatching)
        return condition->resolveOnce();
    MTGAbility * clone = ability->clone();
    if (MayAbility * may = dynamic_cast<MayAbility *>(clone))
        may->fromTrigger = this;
    clone->addToGame();
    return 1;
}

int GenericTriggeredAbility::testDestroy()
{
    //the creature was returned to the hand or exiled, the Aura goes in a moment and still has to hear that it leaves the battlefield (Gift of Wrath)
    MTGCardInstance * enchanted = dynamic_cast<MTGCardInstance *>(target);
    if (enchanted && !forceDestroy && dynamic_cast<TrCardAddedToZone *>(t) && !game->isInPlay(enchanted) && game->isInPlay(source)
        && source->target == enchanted && source->hasSubtype(Subtypes::TYPE_AURA) && !source->isBestowed)
        return 0;
    if (!TriggeredAbility::testDestroy())
        return 0;
    if (destroyCondition)
        return (destroyCondition->testDestroy());
    return t->testDestroy();
}

GenericTriggeredAbility::~GenericTriggeredAbility()
{
    delete t;
    delete ability;
    SAFE_DELETE(destroyCondition);
}

const string GenericTriggeredAbility::getMenuText()
{
    return ability->getMenuText();
}

GenericTriggeredAbility* GenericTriggeredAbility::clone() const
{
    GenericTriggeredAbility * a =  NEW GenericTriggeredAbility(*this);
    a->t = t->clone();
    a->ability = ability->clone();
    a->destroyCondition = destroyCondition ? destroyCondition->clone() : NULL;
    return a;
}

/*Mana Producers (lands)
 //These have a reactToClick function, and therefore two manaProducers on the same card conflict with each other
 //That means the player has to choose one. although that is perfect for cards such as birds of paradise or badlands,
 other solutions need to be provided for abilities that add mana (ex: mana flare)
 */

AManaProducer::AManaProducer(GameObserver* observer, int id, MTGCardInstance * card, Targetable * t, ManaCost * _output, ManaCost * _cost,
                int who,string producing, bool doesntEmpty) :
    ActivatedAbilityTP(observer, id, card, t, _cost, who)
{

    aType = MTGAbility::MANA_PRODUCER;
    setCost(_cost);
    output = _output;
    tap = 0;
    tagged = false;
    spendNotHand = false;
    untilEndOfCombat = false;
    Producing = producing;
    menutext = "";
    DoesntEmpty = doesntEmpty;
    andAbility = NULL;
}

int AManaProducer::isReactingToClick(MTGCardInstance * _card, ManaCost * mana)
{
    int result = 0;
    //This override bypasses ActivatedAbility::isReactingToClick entirely,
    //so restriction{...} on mana abilities was silently ignored (e.g.
    //Adarkar Unicorn's upkeep-only mana, #1085 list). Enforce it here the
    //same way the base class does.
    if (castRestriction.size())
    {
        AbilityFactory af(game);
        if (!af.parseCastRestrictions(_card, _card->controller(), castRestriction))
            return 0;
    }
    if (!mana)
        mana = game->currentlyActing()->getManaPool();
    //please do not condense the following, I broke it apart for readability, it was far to difficult to tell what exactly happened before with it all in a single line.
    //and far to prone to bugs.
    if (_card == source && !source->has(Constants::NOACTIVATED) && !source->has(Constants::NOMANA))
    {
        if (!tap || (tap && (!source->isTapped() && !source->tooSickToActivate())))
        {
            if (game->currentlyActing()->game->inPlay->hasCard(source) && (source->hasType(Subtypes::TYPE_LAND) || !tap || !source->tooSickToActivate()))
            {
                if (!source->isPhased)
                {
                    ManaCost * cost = getCost();
                    if (cost)
                        cost->setExtraCostsAction(this, _card); //a lord gave it: this card is tapped, not the lord
                    if (!cost || (mana->canAfford(cost,_card->has(Constants::ANYTYPEOFMANAABILITY)) && (!cost->extraCosts || cost->extraCosts->canPay())))/*counter cost bypass react to click*/
                    {
                        result = 1;
                    }
                }
            }
        }
    }
    return result;
}

int AManaProducer::resolve()
{
    Targetable * _target = getTarget();
    Player * player = getPlayerFromTarget(_target);
    if (!player)
        return 0;
    
    vector<int> made(Constants::NB_Colors);
    for (int i = 0; i < Constants::NB_Colors; i++)
        made[i] = output->getCost(i);
    player->getManaPool()->add(output, source);
    if (tagged)
    {
        //"chosentype" in the filter means the type chosen for this source (Cavern of Souls), not for the spell
        //that later tries to spend the mana, so it is fixed now.
        MTGCardInstance * chooser = (source->name.empty() && source->storedSourceCard) ? source->storedSourceCard : source;
        string spells = spendSpells;
        string abilities = spendAbilities;
        if (chooser->chooseasubtype.size())
        {
            spells = cReplaceString(spells, "chosentype", chooser->chooseasubtype);
            abilities = cReplaceString(abilities, "chosentype", chooser->chooseasubtype);
        }
        for (int i = 0; i < Constants::NB_Colors; i++)
            player->getManaPool()->addTagged(i, made[i], spells, abilities, spendNotHand);
    }
    if(DoesntEmpty)
        player->doesntEmpty->add(output);
    if (untilEndOfCombat)
        player->combatMana->add(output);

    if(source->name.empty() && source->storedSourceCard){ // Fix for mana produced inside ability$!!$ keyword.
        source->storedSourceCard->getProducedMana()->copy(output);
        WEventCardManaProduced * ev = NEW WEventCardManaProduced(source->storedSourceCard);
        if(ev)
            source->storedSourceCard->getObserver()->receiveEvent(ev);
    } else {
        source->getProducedMana()->copy(output);
        WEventCardManaProduced * ev = NEW WEventCardManaProduced(source);
        if(ev)
            (source->getObserver() ? source->getObserver() : game)->receiveEvent(ev); //a card that knows no game: the ability does
    }

    if(andAbility)
    {
        MTGAbility * andAbilityClone = andAbility->clone();
        andAbilityClone->target = source;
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
    return 1;
}

int AManaProducer::reactToClick(MTGCardInstance * _card)
{
    if (!isReactingToClick(_card))
        return 0;
    if(!ActivatedAbility::isReactingToClick(_card))
        return 0;

    ManaCost * cost = getCost();
    if (cost)
    {
        cost->setExtraCostsAction(this, _card);
        if (!cost->isExtraPaymentSet())
        {
            game->mExtraPayment = cost->extraCosts;
            return 0;
        }
        if(cost->extraCosts){ // Added to check if the snow mana amount is enough to pay all the snow cost.
            int countSnow = 0;
            for(unsigned int i = 0; i < cost->extraCosts->costs.size(); i++){
                if(dynamic_cast<SnowCost*> (cost->extraCosts->costs[i]))
                    countSnow++;
            }
            if((source->controller()->snowManaG + source->controller()->snowManaU + source->controller()->snowManaR + 
                source->controller()->snowManaB + source->controller()->snowManaW + source->controller()->snowManaC) < countSnow){
                game->mExtraPayment = cost->extraCosts;
                return 0;
            }
        }
        game->receiveEvent(NEW WEventCardActivating(source)); //for @activated triggers, before a cost can move the card
        cost->doPayExtra(); // Bring here brefore the normal payment to solve Snow Mana payment bug.
        game->currentlyActing()->getManaPool()->setSpender(source, false);
        ManaCost * lessCost = reducedActivationCost(cost);
        game->currentlyActing()->getManaPool()->pay(lessCost ? lessCost : cost);
        SAFE_DELETE(lessCost);
    }

    if (options[Options::SFXVOLUME].number > 0)
    {
        WResourceManager::Instance()->PlaySample("mana.wav");
    }
    if(Producing.size())
        if(Producing.find("manapool") != string::npos)//unique card doubling cube.
            output->copy(source->controller()->getManaPool());
    return ActivatedAbility::activateAbility();
}

const string AManaProducer::getMenuText()
{
    if (menutext.size())
        return menutext.c_str();
    menutext = _("Add ");
    char buffer[128];
    int alreadyHasOne = 0;
    for (int i = 0; i < 8; i++)
    {
        int value = output->getCost(i);
        if (value)
        {
            if (alreadyHasOne)
                menutext.append(",");
            sprintf(buffer, "%i ", value);
            menutext.append(buffer);
            if (i == Constants::MTG_COLOR_WASTE)
                menutext.append(_(" colorless"));
            else if (i >= Constants::MTG_COLOR_GREEN && i <= Constants::MTG_COLOR_WASTE)
                menutext.append(_(Constants::MTGColorStrings[i]));
            
            alreadyHasOne = 1;
        }
    }
    menutext.append(_(" mana"));
    return menutext.c_str();
}

AManaProducer::~AManaProducer()
{
    SAFE_DELETE(output);
}

AManaProducer * AManaProducer::clone() const
{
    AManaProducer * a = NEW AManaProducer(*this);
    a->output = NEW ManaCost();
    a->output->copy(output);
    return a;
}


AbilityTP::AbilityTP(GameObserver* observer, int id, MTGCardInstance * card, Targetable * _target, int who) :
    MTGAbility(observer, id, card), who(who)
{
    if (_target)
        target = _target;
}

Targetable * AbilityTP::getTarget()
{
    switch (who)
    {
    case TargetChooser::TARGET_CONTROLLER:
        return getPlayerFromTarget(target);
    case TargetChooser::CONTROLLER:
        return source->controller();
    case TargetChooser::OPPONENT:
        return source->controller()->opponent();
    case TargetChooser::TARGET_OWNER:
        if (MTGCardInstance * card = dynamic_cast<MTGCardInstance *>(target))
            return card->owner;
        return getPlayerFromTarget(target);
    case TargetChooser::OWNER:
        return source->owner;
    case TargetChooser::TARGETED_PLAYER:
        return source->playerTarget;
    default:
        return target;
    }
    return NULL;
}

ActivatedAbilityTP::ActivatedAbilityTP(GameObserver* observer, int id, MTGCardInstance * card, Targetable * _target, ManaCost * cost, int who) :
    ActivatedAbility(observer, id, card, cost, 0), who(who)
{
    if (_target)
        target = _target;
}

Targetable * ActivatedAbilityTP::getTarget()
{
    switch (who)
    {
    case TargetChooser::TARGET_CONTROLLER:
        return getPlayerFromTarget(target);
    case TargetChooser::CONTROLLER:
        return source->controller();
    case TargetChooser::OPPONENT:
        return source->controller()->opponent();
    case TargetChooser::TARGET_OWNER:
        if (MTGCardInstance * card = dynamic_cast<MTGCardInstance *>(target))
            return card->owner;
        return getPlayerFromTarget(target);
    case TargetChooser::OWNER:
        return source->owner;
    case TargetChooser::TARGETED_PLAYER:
        return source->playerTarget;
    default:
        return target;
    }
    return NULL;
}

InstantAbilityTP::InstantAbilityTP(GameObserver* observer, int id, MTGCardInstance * card, Targetable * _target,int who) :
    InstantAbility(observer, id, card), who(who)
{
    if (_target)
        target = _target;    
}

//This is the same as Targetable * ActivatedAbilityTP::getTarget(), anyway to move them together?
Targetable * InstantAbilityTP::getTarget()
{
    switch (who)
    {
    case TargetChooser::TARGET_CONTROLLER:
        return getPlayerFromTarget(target);
    case TargetChooser::CONTROLLER:
        return source->controller();
    case TargetChooser::OPPONENT:
        return source->controller()->opponent();
    case TargetChooser::TARGET_OWNER:
        if (MTGCardInstance * card = dynamic_cast<MTGCardInstance *>(target))
            return card->owner;
        return getPlayerFromTarget(target);
    case TargetChooser::OWNER:
        return source->owner;
    default:
        return target;
    }
    return NULL;
}
