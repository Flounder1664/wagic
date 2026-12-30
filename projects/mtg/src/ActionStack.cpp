/*
The Action Stack contains all information for Game Events that can be interrupted (Interruptible)
*/
#include "PrecompiledHeader.h"

#include "ActionStack.h"
#include "CardGui.h"
#include "Damage.h"
#include "GameObserver.h"
#include "ManaCost.h"
#include "MTGAbility.h"
#include "Subtypes.h"
#include "TargetChooser.h"
#include "Translate.h"
#include "WResourceManager.h"
#include "ModRules.h"
#include "PanelLook.h"
#include "AllAbilities.h"
#include "CardSelector.h"
#include "CrashLog.h"
#include "MTGCardInstance.h"
#include "ActionLayer.h"
#include "SimpleMenu.h"
#include <typeinfo>
#include <sstream>

namespace
{
    float kGamepadIconSize = 0.5f;

    std::string kInterruptMessageString("Interrupt?");
    std::string kInterruptString(": Interrupt");
    std::string kNoString(": No");
    std::string kNoToAllString(": No To All");
    static const float kIconVerticalOffset = 24;

    //the panel with the question: beside the large card, and left of the open hand
    const float kPanelX = 176, kLeftPanelX = 24;
    const float kRowHeight = 40;
    const float kUnaskedTime = 3;

    //A text on one line, or on two if it is too long
    void writeAction(const string& text, float x, float middle, float width)
    {
        WFont * font = WResourceManager::Instance()->GetWFont(Fonts::MAIN_FONT);
        font->SetScale(DEFAULT_MAIN_FONT_SCALE);
        if (font->GetStringWidth(text.c_str()) <= width * 1.15f)
        {
            PanelLook::write(text, x, middle - 7, DEFAULT_MAIN_FONT_SCALE, PanelLook::white(), JGETEXT_LEFT, width);
            return;
        }
        size_t cut = string::npos;
        for (size_t at = text.find(' '); at != string::npos && (cut == string::npos || font->GetStringWidth(text.substr(0, at).c_str()) <= width); at = text.find(' ', at + 1))
            cut = at;
        PanelLook::write(text.substr(0, cut), x, middle - 14, DEFAULT_MAIN_FONT_SCALE, PanelLook::white(), JGETEXT_LEFT, width);
        if (cut != string::npos)
            PanelLook::write(text.substr(cut + 1), x, middle, DEFAULT_MAIN_FONT_SCALE, PanelLook::white(), JGETEXT_LEFT, width);
    }
}

const float ActionStack::kPanelWidth = 217;

/*
NextGamePhase requested by user
*/
int NextGamePhase::resolve()
{
    //Someone did something before the phase could end: the player may still answer with a creature or a sorcery, and ends it again.
    //Not the computer, it would go on asking for ever
    const GamePhase phase = observer->getCurrentGamePhase();
    if ((!observer->currentPlayer->isAI() || observer->currentPlayer->playMode == Player::MODE_TEST_SUITE) && (phase == MTG_PHASE_FIRSTMAIN || phase == MTG_PHASE_SECONDMAIN) && answered)
        return 1;
    observer->userRequestNextGamePhase(false, false);
    return 1;
}

const string NextGamePhase::getDisplayName() const
{
    std::ostringstream stream;
    stream << "NextGamePhase.  (Current phase is: " << observer->getCurrentGamePhaseName() << ")";

    return stream.str();
}

void NextGamePhase::Render()
{
    WFont * mFont = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    mFont->SetBase(0);
    mFont->SetScale(1.3f);
    char buffer[200];
    int playerId = 1;
    if (observer->currentActionPlayer == observer->players[1])
        playerId = 2;

    sprintf(buffer, "%s %i :  %s", _("Player").c_str(), playerId, observer->getNextGamePhaseName().c_str());

    mFont->DrawString(buffer, x + 15, y+10, JGETEXT_LEFT);
    mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
}

NextGamePhase::NextGamePhase(GameObserver* observer, int id) :
Interruptible(observer, id), answered(false)
{
    mHeight = 40;
    type = ACTION_NEXTGAMEPHASE;
}

ostream& NextGamePhase::toString(ostream& out) const
{
    out << "NextGamePhase ::: ";
    return out;
}

const string Interruptible::getDisplayName() const
{
    return typeid(*this).name();
}

float Interruptible::GetVerticalTextOffset() const
{
    static const float kTextVerticalOffset = (mHeight - observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT)->GetHeight()) / 2;
    return kTextVerticalOffset;
}

void Interruptible::Render(MTGCardInstance * source, JQuad * targetQuad, string alt1, string alt2, string action,
    int aType, vector<JQuadPtr> mytargetsQuad)
{
    WFont * mFont = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    mFont->SetColor(ARGB(255,255,255,255));
    mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
    JRenderer * renderer = JRenderer::GetInstance();
    bool hiddenview = aType == MTGAbility::HIDDENVIEW?true:false;

    if (!targetQuad && !mytargetsQuad.size())
    {
        /*if(source->controller()->isHuman() && source->controller()->opponent()->isAI() && !alt2.size() && _(action).c_str() == source->name)
            mFont->DrawString("You play ", x + 35, y-15 + GetVerticalTextOffset(), JGETEXT_LEFT);
        else if(source->controller()->isAI() && source->controller()->opponent()->isHuman() && !alt2.size() && _(action).c_str() == source->name)
            mFont->DrawString("Opponent plays ", x + 35, y-15 + GetVerticalTextOffset(), JGETEXT_LEFT);*/
        writeAction(_(action), x + 35, y + mHeight / 2, ActionStack::kPanelWidth - 52);
    }
    else
    {
        /*if(source->controller()->isHuman() && source->controller()->opponent()->isAI())
            renderer->DrawRect(x-2,y-16 + GetVerticalTextOffset(), 73, 43, ARGB(245,0,255,0));
        else
            renderer->DrawRect(x-2,y-16 + GetVerticalTextOffset(), 73, 43, ARGB(245,255,0,0));*/
        float xnadj = 0;
        int count = 1;
        if(mytargetsQuad.size())
        {
            count = mytargetsQuad.size();
            for(unsigned int k = 0; k < mytargetsQuad.size(); k++)
            {
                if(k > 10)
                    break;
                xnadj+=4;
            }
        }

        ostringstream aa;
        aa << action << " " << "(" << count << ")";

        if(count > 1)
            xnadj -= 4;

        if(!hiddenview)
        {
            mFont->DrawString(">", x + 32, y + GetVerticalTextOffset(), JGETEXT_LEFT);
            if(count > 1)
            {
                writeAction(_(aa.str()), x + 75 + xnadj, y + mHeight / 2, ActionStack::kPanelWidth - 92 - xnadj);
            }
            else
                writeAction(_(action), x + 75 + xnadj, y + mHeight / 2, ActionStack::kPanelWidth - 92 - xnadj);
        }
        else
            writeAction(_(action), x + 35, y + mHeight / 2, ActionStack::kPanelWidth - 52);

    }

    JQuadPtr quad = observer->getResourceManager()->RetrieveCard(source, CACHE_THUMB);
    JQuadPtr fakeborder = observer->getResourceManager()->GetQuad("white");
    if (!quad.get())
        quad = CardGui::AlternateThumbQuad(source);
    if (quad.get())
    {
        quad->SetColor(ARGB(255,255,255,255));
        float scale = mHeight / quad->mHeight;
        if (fakeborder.get())
        {
            fakeborder->SetColor(ARGB(255,15,15,15));
            renderer->RenderQuad(fakeborder.get(), x + (quad->mWidth * scale / 2), y + (quad->mHeight * scale / 2), 0, (quad->mWidth * scale + 2) / fakeborder->mWidth, (mHeight + 2) / fakeborder->mHeight);
        }
        
        renderer->RenderQuad(quad.get(), x + (quad->mWidth * scale / 2), y + (quad->mHeight * scale / 2), 0, scale, scale);
    }
    else if (alt1.size())
    {
        mFont->DrawString(_(alt1).c_str(), x, y + GetVerticalTextOffset());
    }

    if(mytargetsQuad.size() && !hiddenview)
    {
        float xadj = 0;
        for(unsigned int k = 0; k < mytargetsQuad.size(); k++)
        {
            if(k > 10)
                break;

            JQuadPtr multiQ = mytargetsQuad[k];
            if(multiQ.get())
            {
                float backupX = multiQ->mHotSpotX;
                float backupY = multiQ->mHotSpotY;
                multiQ->SetColor(ARGB(255,255,255,255));
                multiQ->SetHotSpot(multiQ->mWidth / 2, multiQ->mHeight / 2);
                float scale = mHeight / multiQ->mHeight;
                if (fakeborder.get())
                {
                    fakeborder->SetColor(ARGB(255,15,15,15));
                    renderer->RenderQuad(fakeborder.get(), x + 55 + xadj, y + ((mHeight - multiQ->mHeight) / 2) + multiQ->mHotSpotY, 0, (multiQ->mWidth * scale + 2) / fakeborder->mWidth, (mHeight + 2) / fakeborder->mHeight);
                }
                renderer->RenderQuad(multiQ.get(), x + 55 + xadj, y + ((mHeight - multiQ->mHeight) / 2) + multiQ->mHotSpotY, 0, scale, scale);
                multiQ->SetHotSpot(backupX, backupY);
                xadj+=4;
            }
        }
    }
    else if(!hiddenview)
    {
        if (targetQuad)
        {
            float backupX = targetQuad->mHotSpotX;
            float backupY = targetQuad->mHotSpotY;
            targetQuad->SetColor(ARGB(255,255,255,255));
            targetQuad->SetHotSpot(targetQuad->mWidth / 2, targetQuad->mHeight / 2);
            float scale = mHeight / targetQuad->mHeight;
            renderer->RenderQuad(targetQuad, x + 55, y + ((mHeight - targetQuad->mHeight) / 2) + targetQuad->mHotSpotY, 0, scale, scale);
            targetQuad->SetHotSpot(backupX, backupY);
        }
        else if (alt2.size())
        {
            mFont->DrawString(_(alt2).c_str(), x + 35, y+15 + GetVerticalTextOffset());
        }
    }
}

/* Ability */
MTGCardInstance * StackAbility::card() const
{
    return ability->source && ability->source->model ? ability->source : NULL; //an effect of the rules has no card
}

int StackAbility::resolve()
{
    if (amount && ability->source && dynamic_cast<TriggeredAbility *>(ability))
    {
        ability->source->thatmuch = amount;
        if (ability->source->target && (ability->source->hasSubtype(Subtypes::TYPE_AURA) || ability->source->hasSubtype(Subtypes::TYPE_EQUIPMENT)))
            ability->source->target->thatmuch = amount;
    }
    TargetChooser * chooser = targets.size() ? ability->getActionTc() : NULL;
    if (chooser)
    {
        if (chooser->targetter) //a target that is none any more (it got hexproof) is left alone
            for (size_t i = targets.size(); i-- > 0;)
            {
                MTGCardInstance * card = dynamic_cast<MTGCardInstance *>(targets[i]);
                if (card && (card->isPhased || !chooser->canTarget(card)))
                    targets.erase(targets.begin() + i);
            }
        chooser->setTargetsTo(targets);
        if (targets.empty())
            return 0;
    }
    return (ability->resolve());
}
void StackAbility::Render()
{
    string action = ability->getMenuText();
    MTGCardInstance * source = ability->source;
    string alt1 = source->getName();
    vector<JQuadPtr> mytargetQuads;
    vector<MTGCardInstance*> myClones;

    int fmLibrary = 0;
    int force = 0;

    Targetable * _target = ability->target;
    if (ability->getActionTc())
    {
        const vector<Targetable *> & aims = targets.size() ? targets : ability->getActionTc()->getTargetsFrom();
        if (aims.size() && aims[0])
            _target = aims[0];

    //test vector quads
        if(aims.size())
        {
            for(size_t i = 0; i < aims.size(); i++)
            {
                Targetable * tt = aims[i];
                if(tt)
                {
                    MTGCardInstance* card = dynamic_cast<MTGCardInstance *>(tt);
                    if(!card && dynamic_cast<Spell *>(tt)) card = dynamic_cast<Spell *>(tt)->source; //Fixed crash on targeting a spell on stack by correctly casting variable tt.
                    if(dynamic_cast<MTGCardInstance *>(tt)) //not a cast to Damageable: a spell is none, and what was read there was something else
                    {
                        if(card)
                            myClones.push_back(card); //fill vector
                        if(source->has(Constants::HIDDENFACE) && card && !observer->isInLibrary(card))
                            mytargetQuads.push_back(card->getIcon()); //Fixed crash on targeting a spell on stack by correctly casting variable tt.
                        else if (!source->has(Constants::HIDDENFACE) && card)
                            mytargetQuads.push_back(card->getIcon()); //Fixed crash on targeting a spell on stack by correctly casting variable tt.
                        else
                            fmLibrary++;
                    }
                    else if(card)
                        mytargetQuads.push_back(card->getIcon()); //Fixed crash on targeting a spell on stack by correctly casting variable tt.
                }
            }
        }
    //end
    }
    Damageable * target = NULL;
    if (_target != ability->source && (dynamic_cast<MTGCardInstance *>(_target) || dynamic_cast<Player *>(_target)))
    {
        target = (Damageable *) _target;
    }

    JQuadPtr quad;
    string alt2 = "";
    if (target)
    {
        quad = target->getIcon();
        if (target->type_as_damageable == Damageable::DAMAGEABLE_MTGCARDINSTANCE)
        {
            alt2 = ((MTGCardInstance *) target)->name;
        }
    }

    //setborder test
    if(myClones.size())
    {
        source->forcedBorderB = 1;
        for(unsigned int kk = 0; kk < myClones.size(); kk++)
        {
            if(myClones[kk])
            {
                myClones[kk]->forcedBorderA = 1;
                //JRenderer::GetInstance()->DrawLine(myClones[kk]->view->actX,myClones[kk]->view->actY,source->view->actX,source->view->actY,0.5f,ARGB(120, 255, 0, 0));
            }
        }
    }

    if(source->has(Constants::HIDDENFACE) && fmLibrary)
        force = MTGAbility::HIDDENVIEW;

    if(observer->gameType() == GAME_TYPE_MOMIR)
        Interruptible::Render(source, quad.get(), alt1, alt2, action, ability->aType, mytargetQuads);
    else
        Interruptible::Render(source, quad.get(), alt1, alt2, action, force, mytargetQuads);
}
StackAbility::StackAbility(GameObserver* observer, int id, MTGAbility * _ability) :
Interruptible(observer, id), ability(_ability)
{
    type = ACTION_ABILITY;
    amount = _ability->source ? _ability->source->thatmuch : 0;
    dealing = abs(observer->dealing); //the events of the damage may come when all of it is dealt
    TargetAbility * aimed = dynamic_cast<TargetAbility *>(_ability);
    if (aimed && aimed->getActionTc())
        targets = aimed->getActionTc()->getTargetsFrom();
}

ostream& StackAbility::toString(ostream& out) const
{
    out << "StackAbility ::: ability : " << ability;
    return out;
}

const string StackAbility::getDisplayName() const
{
    std::ostringstream stream;
    if(ability->source)
    stream << "StackAbility.  (Source: " << ability->source->getDisplayName() << ")";
    else
    stream << "StackAbility.  (Source: " << ability->getMenuText() << ")";

    return stream.str();
}

/* Spell Cast */

Spell::Spell(GameObserver* observer, MTGCardInstance * _source) :
Interruptible(observer, 0)
{
    source = _source;
    mHeight = 40;
    type = ACTION_SPELL;
    cost = NEW ManaCost();
    cost->extraCosts = NULL;
    tc = NULL;
    from = _source->getCurrentZone();
    payResult = ManaCost::MANA_UNPAID;
    source->castMethod = Constants::NOT_CAST;
}

Spell::Spell(GameObserver* observer, int id, MTGCardInstance * _source, TargetChooser * tc, ManaCost * _cost, int payResult) :
Interruptible(observer, id), tc(tc), cost(_cost), payResult(payResult)
{
    if (!cost)
    {
        cost = NEW ManaCost();
        cost->extraCosts = NULL;
    }
    source = _source;
    mHeight = 40;
    type = ACTION_SPELL;
    from = _source->getCurrentZone();

    _source->backupTargets.clear();
    if (tc)
    {
        Targetable* t = NULL;
        for(size_t i = 0;i < tc->getNbTargets();i++)
        {
            t = tc->getNextTarget(t);
            _source->backupTargets.push_back(t);
        }
    }

    // fill information on how the card came into this zone. Right now the quickest way is to do it here, based on how the mana was paid...
    switch(payResult) {
        case ManaCost::MANA_UNPAID:
            source->castMethod = Constants::NOT_CAST;
            break;
        case ManaCost::MANA_PAID:
        case ManaCost::MANA_PAID_WITH_KICKER:
            source->castMethod = Constants::CAST_NORMALLY;
            break;
        default:
            source->castMethod = Constants::CAST_ALTERNATE;
            break;
    }
}

int Spell::computeX(MTGCardInstance * card)
{
    ManaCost * c = cost->Diff(card->getManaCost());
    int x = c->getCost(Constants::NB_Colors);
    delete c;
    return x;
}

bool Spell::FullfilledAlternateCost(const int &costType)
{
    bool hasFullfilledAlternateCost = false;

    switch (costType)
    {
    case ManaCost::MANA_UNPAID:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_UNPAID);
        break;
    case ManaCost::MANA_PAID:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID);
        break;
    case ManaCost::MANA_PAID_WITH_KICKER:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_KICKER);
        break;
    case ManaCost::MANA_PAID_WITH_ALTERNATIVE:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_ALTERNATIVE);
        break;
    case ManaCost::MANA_PAID_WITH_BUYBACK:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_BUYBACK);
        break;
    case ManaCost::MANA_PAID_WITH_FLASHBACK:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_FLASHBACK);
        break;
    case ManaCost::MANA_PAID_WITH_RETRACE:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_RETRACE);
        break;
    case ManaCost::MANA_PAID_WITH_SUSPEND:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_SUSPEND);
        break;
    case ManaCost::MANA_PAID_WITH_OVERLOAD:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_OVERLOAD);
        break;
    case ManaCost::MANA_PAID_WITH_BESTOW:
        hasFullfilledAlternateCost = (payResult == ManaCost::MANA_PAID_WITH_BESTOW);
        break;
    }

    return hasFullfilledAlternateCost;
}

const string Spell::getDisplayName() const
{
    return source->getName();
}
Spell::~Spell()
{
    SAFE_DELETE(cost);
    SAFE_DELETE(tc);
}

int Spell::resolve()
{
    MTGCardInstance * oldStored = source->storedCard;
    Player * playerT = source->playerTarget;
    //An Aura token made "attached to" a creature (token(...) attachtoit) has its host set before
    //it resolves; putInZone below makes a new instance, which would forget it.
    MTGCardInstance * auraTokenHost = (source->isToken && source->hasSubtype(Subtypes::TYPE_AURA)) ? source->target : NULL;
    if (!source->hasType(Subtypes::TYPE_INSTANT) && !source->hasType(Subtypes::TYPE_SORCERY) && source->name.size())
    {
        Player * p = source->controller();
        int castMethod = source->castMethod;
        vector<Targetable*>backupTgt = source->backupTargets;
        if(from != source->currentZone)
        {
            from = source->currentZone;//this happens when casting spells that belong to another player or casting a copy of someone elses spell.
        }
        MTGCardInstance * enchanted = tc && getNbTargets() == 1 ? getNextCardTarget() : NULL;
        if (enchanted && (!tc->canTarget(enchanted) || enchanted->isPhased))
        {
            if (payResult == ManaCost::MANA_PAID_WITH_BESTOW)
                SAFE_DELETE(tc); //it comes as a creature
            else if (source->hasSubtype(Subtypes::TYPE_AURA))
            {
                source = p->game->putInZone(source, from, source->owner->game->graveyard); //it never was on the battlefield
                return 0;
            }
        }
        source = p->game->putInZone(source, from, p->game->battlefield);
        
        // We need to get the information about the cast method on both the card in the stack AND the card in play,
        //so we copy it from the previous card (in the stack) to the new one (in play).
        source->castMethod = castMethod; 
        source->backupTargets = backupTgt;
        from = p->game->battlefield;
    }
    source->playerTarget = playerT;
    if (auraTokenHost && !source->target)
        source->target = auraTokenHost;
    source->storedCard = oldStored;
    //Play SFX
    if (options[Options::SFXVOLUME].number > 0)
    {

        if(observer->getResourceManager())
            observer->getResourceManager()->PlaySample(source->getSample());
    }
    if(this->cost && !source->getManaCost()->getManaUsedToCast())
    {
        source->getManaCost()->setManaUsedToCast(NEW ManaCost(this->cost));
    }
    AbilityFactory af(observer);
    af.addAbilities(observer->mLayers->actionLayer()->getMaxId(), this);
    return 1;
}

MTGCardInstance * Spell::getNextCardTarget(MTGCardInstance * previous)
{
    if (!tc)
        return NULL;
    return tc->getNextCardTarget(previous);
}
Player * Spell::getNextPlayerTarget(Player * previous)
{
    if (!tc)
        return NULL;
    return tc->getNextPlayerTarget(previous);
}
Damageable * Spell::getNextDamageableTarget(Damageable * previous)
{
    if (!tc)
        return NULL;
    return tc->getNextDamageableTarget(previous);
}
Interruptible * Spell::getNextInterruptible(Interruptible * previous, int type)
{
    if (!tc)
        return NULL;
    return tc->getNextInterruptible(previous, type);
}
Spell * Spell::getNextSpellTarget(Spell * previous)
{
    if (!tc)
        return NULL;
    return tc->getNextSpellTarget(previous);
}
Damage * Spell::getNextDamageTarget(Damage * previous)
{
    if (!tc)
        return NULL;
    return tc->getNextDamageTarget(previous);
}
Targetable * Spell::getNextTarget(Targetable * previous)
{
    if (!tc)
        return NULL;
    return tc->getNextTarget(previous);
}

int Spell::getNbTargets()
{
    if (!tc)
        return 0;
    return (int) (tc->getNbTargets());
}

void Spell::Render()
{
    string action = source->getName();
    string alt1 = "";

    string alt2 = "";
    Damageable * target = getNextDamageableTarget();
    JQuadPtr quad;
    if (target)
    {
        quad = target->getIcon();
        if (target->type_as_damageable == Damageable::DAMAGEABLE_MTGCARDINSTANCE)
        {
            alt2 = ((MTGCardInstance *) target)->name;
        }
    }
    Interruptible::Render(source, quad.get(), alt1, alt2, action);
}

ostream& Spell::toString(ostream& out) const
{
    out << "Spell ::: cost : " << cost;
    return out;
}

/* Put a card in graveyard */

PutInGraveyard::PutInGraveyard(GameObserver* observer, int id, MTGCardInstance * _card) :
Interruptible(observer, id)
{
    card = _card;
    removeFromGame = 0;
    type = ACTION_PUTINGRAVEYARD;
}

int PutInGraveyard::resolve()
{
    MTGGameZone * zone = card->getCurrentZone();
    if (card->basicAbilities[(int)Constants::EXILEDEATH] || card->basicAbilities[(int)Constants::GAINEDEXILEDEATH] || (card->basicAbilities[(int)Constants::HASDISTURB] && card->alternateCostPaid[ManaCost::MANA_PAID_WITH_RETRACE] == 1))
    {
        card->basicAbilities[(int)Constants::GAINEDEXILEDEATH] = 0;
        card->controller()->game->putInZone(card, zone, card->owner->game->exile);
        return 1;
    }
    if (card->basicAbilities[(int)Constants::DOUBLEFACEDEATH] || card->basicAbilities[(int)Constants::GAINEDDOUBLEFACEDEATH])
    {
        card->basicAbilities[(int)Constants::GAINEDDOUBLEFACEDEATH] = 0;
        card->controller()->game->putInZone(card, zone, card->owner->game->temp);
        return 1;
    }
    if (card->basicAbilities[(int)Constants::HANDDEATH] || card->basicAbilities[(int)Constants::GAINEDHANDDEATH])
    {
        card->basicAbilities[(int)Constants::GAINEDHANDDEATH] = 0;
        card->controller()->game->putInZone(card, zone, card->owner->game->hand);
        return 1;
    }
    if (card->basicAbilities[(int)Constants::INPLAYDEATH] || card->basicAbilities[(int)Constants::INPLAYTAPDEATH])
    {
        bool toTap = card->basicAbilities[(int)Constants::INPLAYTAPDEATH];
        bool addCounter = card->basicAbilities[(int)Constants::COUNTERDEATH];
        card = card->controller()->game->putInZone(card, zone, card->owner->game->graveyard);
        card = card->controller()->game->putInZone(card, card->owner->game->graveyard, card->owner->game->battlefield);
        if(toTap)
            card->tap(true);
        if(addCounter)
            card->counters->addCounter(1, 1, false);
        return 1;
    }
    if (zone == observer->players[0]->game->inPlay || zone == observer->players[1]->game->inPlay)
    {
        card->controller()->game->putInZone(card, zone, card->owner->game->graveyard);
        return 1;
    }
    return 0;
}

void PutInGraveyard::Render()
{
    WFont * mFont = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    mFont->SetBase(0);
    mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
    if (!removeFromGame)
    {
        mFont->DrawString(_("goes to graveyard").c_str(), x + 30, y, JGETEXT_LEFT);
    }
    else
    {
        mFont->DrawString(_("is exiled").c_str(), x + 30, y, JGETEXT_LEFT);
    }
    JRenderer * renderer = JRenderer::GetInstance();
    JQuadPtr quad = observer->getResourceManager()->RetrieveCard(card, CACHE_THUMB);
    if (quad.get())
    {
        quad->SetColor(ARGB(255,255,255,255));
        float scale = 30 / quad->mHeight;
        renderer->RenderQuad(quad.get(), x, y, 0, scale, scale);
    }
    else
    {
        mFont->DrawString(_(card->name).c_str(), x, y - 15);
    }
}

ostream& PutInGraveyard::toString(ostream& out) const
{
    out << "PutInGraveyard ::: removeFromGame : " << removeFromGame;
    return out;
}

/* Draw a Card */
DrawAction::DrawAction(GameObserver* observer, int id, Player * _player, int _nbcards) :
Interruptible(observer, id), nbcards(_nbcards), player(_player)
{
}

int DrawAction::resolve()
{
    for (int i = 0; i < nbcards; i++)
    {
            player->game->drawFromLibrary();
    }
    return 1;
}

void DrawAction::Render()
{
    WFont * mFont = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    mFont->SetBase(0);
    mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
    char buffer[200];
    int playerId = 1;
    if (player == observer->players[1])
        playerId = 2;
    sprintf(buffer, _("Player %i draws %i card").c_str(), playerId, nbcards);
    mFont->DrawString(buffer, x + 35, y + GetVerticalTextOffset(), JGETEXT_LEFT);
}

ostream& DrawAction::toString(ostream& out) const
{
    out << "DrawAction ::: nbcards : " << nbcards << " ; player : " << player;
    return out;
}
//////
LifeAction::LifeAction(GameObserver* observer, int id, Damageable * _target, int amount) :
Interruptible(observer, id), amount(amount),target(_target)
{
}

int LifeAction::resolve()
{
target->life += amount;
    return 1;
}

void LifeAction::Render()
{
    WFont * mFont = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    mFont->SetBase(0);
    mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
    char buffer[200];
    if(amount > 0)
        sprintf(buffer, _("Player gains %i life").c_str(), amount);
    else if(amount < 0)
        sprintf(buffer, _("Player loses %i life").c_str(), amount);
    else
        sprintf(buffer, _("Nothing happened").c_str(), amount);
    mFont->DrawString(buffer, x + 20, y, JGETEXT_LEFT);
}

ostream& LifeAction::toString(ostream& out) const
{
    out << "LifeAction ::: amount : " << amount << " ; target : " << target;
    return out;
}
/* The Action Stack itself */

int ActionStack::addPutInGraveyard(MTGCardInstance * card)
{
    PutInGraveyard * death = NEW PutInGraveyard(observer, mObjects.size(), card);
    addAction(death);
    return 1;
}

int ActionStack::addAbility(MTGAbility * ability)
{
    ++abilitiesInPhase;
    StackAbility * stackAbility = NEW StackAbility(observer, mObjects.size(), ability);
    int result = addAction(stackAbility);
    //A trigger joins the batch that is ordered before anyone gets priority (a copy is not a trigger)
    if (!copyingAbility && (dynamic_cast<TriggeredAbility *>(ability) || ability->etbTrigger))
        triggerBatch.push_back(stackAbility);
    if (!observer->players[0]->isAI() && ability->source->controller() == observer->players[0] && 0
        == options[Options::INTERRUPTMYABILITIES].number)
    {
        if((observer->gameType() == GAME_TYPE_MOMIR && ability->aType == MTGAbility::FORCED_TOKEN_CREATOR)||
            (dynamic_cast<GenericTargetAbility *>(ability) && ability->canBeInterrupted && !observer->OpenedDisplay && !observer->players[0]->game->reveal->cards.size())//test interrupt...
            //Your own trigger stops for a response while you could copy it (Strionic Resonator, scenario 175):
            //"Interrupt my abilities" is not in the options menu, so without this it never could be copied.
            || ((dynamic_cast<TriggeredAbility *>(ability) || ability->etbTrigger) && !observer->OpenedDisplay
                && !observer->players[0]->game->reveal->cards.size() && hasReadyTriggerCopier(observer->players[0])))
            interruptDecision[0] = NOT_DECIDED;
        else
            interruptDecision[0] = DONT_INTERRUPT;
    }
    if (observer->OpenedDisplay && observer->players[0]->game->reveal->cards.size())
    {
        interruptDecision[0] = DONT_INTERRUPT;
    }
    return result;
}

int ActionStack::addDraw(Player * player, int nb_cards)
{
    DrawAction * draw = NEW DrawAction(observer, mObjects.size(), player, nb_cards);
    addAction(draw);
    return 1;
}

int ActionStack::addLife(Damageable * _target, int amount)
{
    LifeAction * life = NEW LifeAction(observer, mObjects.size(), _target, amount);
    addAction(life);
    return 1;
}

int ActionStack::addDamage(MTGCardInstance * _source, Damageable * _target, int _damage)
{
    Damage * damage = NEW Damage(observer, _source, _target, _damage);
    addAction(damage);
    _source->thatmuch = _damage;
    _target->thatmuch = _damage;
    return 1;
}

int ActionStack::AddNextGamePhase()
{
    if (getNext(NULL, NOT_RESOLVED))
        return 0;

    NextGamePhase * next = NEW NextGamePhase(observer, mObjects.size());
    addAction(next);
    int playerId = (observer->currentActionPlayer == observer->players[1]) ? 1 : 0;
    interruptDecision[playerId] = DONT_INTERRUPT;
    return 1;
}

int ActionStack::AddNextCombatStep()
{
    if (getNext(NULL, NOT_RESOLVED))
        return 0;

    NextGamePhase * next = NEW NextGamePhase(observer, mObjects.size());
    addAction(next);
    return 1;
}

int ActionStack::setIsInterrupting(Player * player, bool log)
{
    askIfWishesToInterrupt = NULL;

    if (!gModRules.game.canInterrupt())
    {
        cancelInterruptOffer(DONT_INTERRUPT, log);
        return 0;
    }

     //Is it a valid interruption request, or is uninterruptible stuff going on in the game?
    if (observer->getCurrentTargetChooser())
    {
        DebugTrace("ActionStack: WARNING - We were asked to interrupt, During Targetchoosing" << endl
            << "source: " << (observer->getCurrentTargetChooser()->source ? observer->getCurrentTargetChooser()->source->name : "None" ) << endl );
        return 0;
    }

    int playerId = (player == observer->players[1]) ? 1 : 0;
    interruptDecision[playerId] = INTERRUPT;
    observer->isInterrupting = player;
    if(log)
        observer->logAction(player, "yes");
    return 1;
}

int ActionStack::addAction(Interruptible * action)
{
    for (int i = 0; i < 2; i++)
    {
        interruptDecision[i] = NOT_DECIDED;
    }
    if (action->type == ACTION_SPELL || action->type == ACTION_ABILITY)
        for (size_t i = 0; i < mObjects.size(); ++i)
            if (NextGamePhase * end = dynamic_cast<NextGamePhase *>(mObjects[i]))
                end->answered = true;
    Add(action);
    lastActionController = observer->currentlyActing();
    DebugTrace("Action added to stack: " << action->getDisplayName());
    checkCrime(action);

    return 1;
}

//Who a target belongs to, for crime: a player, a card in a graveyard (its owner), a spell or
//ability on the stack (its controller), or a permanent (its controller).
static Player * crimeVictimOf(Targetable * t)
{
    if (Player * p = dynamic_cast<Player *>(t))
        return p;
    if (MTGCardInstance * c = dynamic_cast<MTGCardInstance *>(t))
    {
        if (c->owner && c->currentZone == c->owner->game->graveyard)
            return c->owner;
        return c->controller();
    }
    if (Spell * sp = dynamic_cast<Spell *>(t))
        return sp->source ? sp->source->controller() : NULL;
    if (StackAbility * sa = dynamic_cast<StackAbility *>(t))
        return (sa->ability && sa->ability->source) ? sa->ability->source->controller() : NULL;
    return NULL;
}

void ActionStack::checkCrime(Interruptible * action)
{
    MTGCardInstance * src = NULL;
    TargetChooser * tc = NULL;
    if (Spell * sp = dynamic_cast<Spell *>(action))
    {
        src = sp->source;
        tc = sp->tc;
    }
    else if (StackAbility * sa = dynamic_cast<StackAbility *>(action))
    {
        if (sa->ability)
        {
            src = sa->ability->source;
            tc = sa->ability->getActionTc();
        }
    }
    if (!src || !tc || copyingAbility)
        return;
    Player * criminal = src->controller();
    if (!criminal)
        return;
    vector<Targetable *> targets = tc->getTargetsFrom();
    for (size_t i = 0; i < targets.size(); i++)
    {
        if (crimeVictimOf(targets[i]) == criminal->opponent())
        {
            criminal->crimesThisTurn++;
            observer->receiveEvent(NEW WEventCrime(criminal, src));
            return;
        }
    }
}

Spell * ActionStack::addSpell(MTGCardInstance * _source, TargetChooser * tc, ManaCost * mana, int payResult,
    int storm, bool forcedinterrupt)
{
    DebugTrace("ACTIONSTACK Add spell");
    if (storm > 0)
    {
        mana = NULL;
    }
    Spell * spell = NEW Spell(observer, mObjects.size(), _source, tc, mana, payResult);
    addAction(spell);
    if (storm > 0 && _source->isSorceryorInstant())
        observer->receiveEvent(NEW WEventSpellCopied(_source));
    //Countered as it was cast: see MTGCardInstance::counterWhenCast.
    if (_source && _source->counterWhenCast)
    {
        MTGCardInstance * by = _source->counterWhenCast;
        _source->counterWhenCast = NULL;
        AAFizzler counter(observer, -1, by, spell);
        counter.resolve();
    }
    if (spell->tc && spell->tc->targetter) //"when this becomes the target": now that the spell is cast
    {
        const vector<Targetable *> aims = spell->tc->getTargetsFrom();
        for (size_t i = 0; i < aims.size(); ++i)
        {
            if (MTGCardInstance * aim = dynamic_cast<MTGCardInstance *>(aims[i]))
                observer->receiveEvent(NEW WEventTarget(aim, _source, WEventTarget::CAST));
            else if (Spell * aim = dynamic_cast<Spell *>(aims[i]))
                if (aim->source)
                    observer->receiveEvent(NEW WEventTarget(aim->source, _source, WEventTarget::CAST));
        }
    }
    if (!observer->players[0]->isAI() && _source->controller() == observer->players[0] && 0 == options[Options::INTERRUPTMYSPELLS].number)
    {
        if(forcedinterrupt)
            interruptDecision[0] = INTERRUPT;
        else
            interruptDecision[0] = DONT_INTERRUPT;
    }
    return spell;
}

Interruptible * ActionStack::getAt(int id)
{
    if (id < 0)
        id = mObjects.size() + id;
    if (id > (int)(mObjects.size()) - 1 || id < 0)
        return NULL;
    return (Interruptible *) mObjects[id];
}

ActionStack::ActionStack(GameObserver* game)
    : GuiLayer(game), currentTutorial(0), resolveDepth(0), mUnasked(0), mUnaskedTime(0), mPanelX(kPanelX), mPanelY(2), mFirstRow(0), mIsOpen(false)
{
    resolvingAction = NULL;
    copyingAbility = false;
    for (int i = 0; i < 2; i++)
        interruptDecision[i] = NOT_DECIDED;
    askIfWishesToInterrupt = NULL;
    timer = -1;
    currentState = -1;
    mode = ACTIONSTACK_STANDARD;
    checked = 0;
    lastActionController = NULL;
    triggerOrderMode = TRIGGER_ORDER_OPTION;
    orderingTriggers = false;
    orderBrowsing = false;
    orderReopen = false;
    orderPicks = 0;
    orderMenu = NULL;
    orderingPlayer = NULL;
    orderPreviousInterrupter = NULL;
    abilitiesInPhase = 0;

}

namespace
{
    struct OfPlayer
    {
        Player * player;
        OfPlayer(Player * _player) : player(_player) {}
        bool operator()(JGuiObject * action) const { return static_cast<StackAbility *>(action)->ability->source->controller() == player; }
    };
}

void ActionStack::addToAmount(MTGCardInstance * source, int more)
{
    for (size_t i = mObjects.size(); i-- > 0;)
    {
        Interruptible * action = static_cast<Interruptible *>(mObjects[i]);
        if (!action || action->type != ACTION_ABILITY || action->state != NOT_RESOLVED)
            continue;
        StackAbility * waiting = static_cast<StackAbility *>(action);
        if (waiting->ability->source == source && waiting->dealing == abs(observer->dealing))
            waiting->amount += more;
    }
}

void ActionStack::activePlayerFirst(size_t from)
{
    if (mObjects.size() < from + 2)
        return;
    for (size_t i = from; i < mObjects.size(); ++i)
    {
        Interruptible * action = static_cast<Interruptible *>(mObjects[i]);
        if (!action || action->type != ACTION_ABILITY || action->state != NOT_RESOLVED || !static_cast<StackAbility *>(action)->ability->source)
            return;
    }
    std::stable_partition(mObjects.begin() + from, mObjects.end(), OfPlayer(observer->currentPlayer));
}

bool ActionStack::onlyPlayersActions()
{
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        Interruptible * action = (Interruptible *) mObjects[i];
        if (action && action->state == NOT_RESOLVED && action->type != ACTION_SPELL && action->type != ACTION_ABILITY && action->type != ACTION_NEXTGAMEPHASE)
            return false;
    }
    return true;
}

int ActionStack::has(MTGAbility * ability)
{
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        if (mObjects[i] && (((Interruptible *) mObjects[i])->type == ACTION_ABILITY)) // Fixed a random crash occurring when mObjects[i] is null...
        {
            StackAbility * action = ((StackAbility *) mObjects[i]);
            if (action->state == NOT_RESOLVED && action->ability == ability)
                return 1;
        }
    }
    return 0;
}

int ActionStack::has(Interruptible * action)
{
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        if (mObjects[i] == action)
            return 1;
    }
    return 0;
}

//Wrapper: a top-level resolution starts a new discard batch for "@discarded ... oneormore"; anything that
//resolves inside it (Tinybones' damage trigger, mid-way through a discard loop) stays in the same batch.
int ActionStack::resolve()
{
    if (resolveDepth == 0 && observer)
        observer->resolveCount++;
    resolveDepth++;
    int result = resolveInner();
    resolveDepth--;
    return result;
}

int ActionStack::resolveInner()
{
    Interruptible * action = getLatest(NOT_RESOLVED);

    if (!action)
        return 0;

    DebugTrace("Resolving Action on stack: " << action->getDisplayName());

    // Crash breadcrumb (see CrashLog.h): action->resolve() runs card-defined
    // effect code and is the most crash-prone spot in the engine. Record what
    // is about to resolve, and the source card, so an unhandled exception can
    // name the card to fix rather than closing silently.
    {
        std::ostringstream crumb;
        crumb << "turn " << (observer ? observer->turn : -1);
        if (observer)
            crumb << " " << observer->getCurrentGamePhaseName();
        crumb << ": resolving '" << action->getDisplayName() << "'";
        if (action->source)
            crumb << " [source card: " << action->source->name << "]";
        CrashLog::setBreadcrumb(crumb.str());
    }

    Interruptible * outerResolving = resolvingAction;
    resolvingAction = action;
    int resolved = action->resolve();
    resolvingAction = outerResolving;
    if (resolved)
    {
        action->state = RESOLVED_OK;
    }
    else
    {
        action->state = RESOLVED_NOK;
    }
    if (action->type == ACTION_DAMAGE)
        ((Damage *) action)->target->afterDamage();
    if (!getNext(NULL, NOT_RESOLVED))
    {
        for (int i = 0; i < 2; i++)
        {
                    if (interruptDecision[i] != 2)
            interruptDecision[i] = NOT_DECIDED;
        }
    }
    else
    {
        for (int i = 0; i < 2; i++)
        {
            if (interruptDecision[i] != DONT_INTERRUPT_ALL)
                interruptDecision[i] = NOT_DECIDED;
        }
    }
    lastActionController = NULL;
    return 1;

}

Interruptible * ActionStack::getPrevious(Interruptible * next, int type, int state, int display)
{
    int n = getPreviousIndex(next, type, state, display);
    if (n == -1)
        return NULL;
    return ((Interruptible *) mObjects[n]);
}

int ActionStack::getPreviousIndex(Interruptible * next, int type, int state, int display)
{
    int found = 0;
    if (!next)
        found = 1;
    for (int i = (int)(mObjects.size()) - 1; i >= 0; i--)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if (found && (type == 0 || current->type == type) && (state == 0 || current->state == state) && (display
            == -1 || current->display == display))
        {
            return i;
        }
        if (current == next)
            found = 1;
    }
    if (!found)
        return getPreviousIndex(NULL, type, state, display);
    return -1;
}

int ActionStack::count(int type, int state, int display)
{
    int result = 0;
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if ((type == 0 || current->type == type) && (state == 0 || current->state == state) && (display == -1
            || current->display == display))
        {
            result++;
        }
    }
    return result;
}

Interruptible * ActionStack::getWaitingAbilityOf(MTGCardInstance * card)
{
    for (size_t i = mObjects.size(); i-- > 0;)
    {
        Interruptible * action = static_cast<Interruptible *>(mObjects[i]);
        if (action && action->type == ACTION_ABILITY && action->state == NOT_RESOLVED && static_cast<StackAbility *>(action)->ability->source == card)
            return action;
    }
    return NULL;
}

Interruptible * ActionStack::getActionElementFromCard(MTGCardInstance * card)
{

    if(!card)
    return 0;
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if (current->source == card)
        {
            return current;
        }
    }  
    return NULL;
}

Interruptible * ActionStack::getNext(Interruptible * previous, int type, int state, int display)
{
    int n = getNextIndex(previous, type, state, display);
    if (n == -1)
        return NULL;
    return ((Interruptible *) mObjects[n]);
}

int ActionStack::getNextIndex(Interruptible * previous, int type, int state, int display)
{
    int found = 0;
    if (!previous)
        found = 1;
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if (found && (type == 0 || current->type == type) && (state == 0 || current->state == state) && (display
            == -1 || current->display == display))
        {
            return i;
        }
        if (current == previous)
            found = 1;
    }
    if (!found)
        return getNextIndex(NULL, type, state, display);
    return -1;
}

Interruptible * ActionStack::getLatest(int state)
{
    for (int i = (int)(mObjects.size()) - 1; i >= 0; i--)
    {
        Interruptible * action = ((Interruptible *) mObjects[i]);
        if (action->state == state)
            return action;
    }
    return NULL;
}

int ActionStack::receiveEventPlus(WEvent * event)
{
    int result = 0;
    for (size_t i = 0; i < mObjects.size(); ++i)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        result += current->receiveEvent(event);
    }
    return result;
}

void ActionStack::Update(float dt)
{
    mUnaskedTime -= dt;
    //This is a hack to avoid updating the stack while tuto messages are being shown
    //Ideally, the tuto messages should be moved to a layer above this one
    //No need for Tuto when no human in game
    if (getCurrentTutorial() && (observer->players[0]->isHuman() || observer->players[1]->isHuman() ) )
        return;

    //Nothing resolves while a player orders their simultaneous triggers (in the test suite too,
    //where the players are scripted AIs and an open menu does not otherwise hold the stack)
    if (orderingTriggers)
    {
        if (observer->mLayers->actionLayer()->getIndexOf(orderMenu) != -1 || orderBrowsing)
            return;
        //Next after "Look at the board": the same menu again
        if (orderReopen)
        {
            orderReopen = false;
            openTriggerOrderMenu();
            return;
        }
        //a menu that went away unanswered must not hold the game forever
        finishTriggerOrder();
    }

    if (observer->mLayers->actionLayer()->menuObject)// || observer->LPWeffect) //test fix for hang for both legendary with action/reveal
        if(observer->players[0]->isHuman() || observer->players[1]->isHuman())
            return;//dont do any of this if a menuobject exist.

    //Triggers put on the stack since a player last got priority: order them now, before anyone does
    //(once no target is being chosen and no menu is open, so every trigger of the batch is here).
    if (triggerBatch.size() && !observer->getCurrentTargetChooser() && !observer->mLayers->actionLayer()->menuObject)
    {
        finalizeTriggerBatch();
        if (orderingTriggers)
            return;
    }

    askIfWishesToInterrupt = NULL;
    //modal = 0;

    TargetChooser * tc = observer->getCurrentTargetChooser();
    int newState = observer->getCurrentGamePhase();
    currentState = newState;
    if (!tc)
        checked = 0;

    //Select Stack's display mode
    if (mode == ACTIONSTACK_STANDARD && tc && !checked)
    {
        checked = 1;

        for (size_t i = 0; i < mObjects.size(); i++)
        {
            Interruptible * current = (Interruptible *) mObjects[i];
            if (tc->canTarget(current))
            {
                if (mCurr < (int) mObjects.size() && mObjects[mCurr])
                    mObjects[mCurr]->Leaving(JGE_BTN_UP);
                current->display = 1;
                mCurr = i;
                mObjects[mCurr]->Entering();
                mode = ACTIONSTACK_TARGET;
                modal = 1;
            }
            else
            {
                current->display = 0;
            }
        }
        if (mode != ACTIONSTACK_TARGET)
        {
        }
    }
    else if (mode == ACTIONSTACK_TARGET && !tc)
    {
        mode = ACTIONSTACK_STANDARD;
        checked = 0;
    }

    if (mode == ACTIONSTACK_STANDARD)
    {
        modal = 0;
        if (getLatest(NOT_RESOLVED) && !tc)
        {
            Interruptible * currentSpell = (Interruptible *)getLatest(NOT_RESOLVED);
            MTGCardInstance * card = currentSpell->source;
            if(card && card->has(Constants::SPLITSECOND))
            {
                showUnasked(card);
                resolve();
            }
            else
            {
                int currentPlayerId = 0;
                int otherPlayerId = 1;
                if (observer->currentlyActing() != observer->players[0])
                {
                    currentPlayerId = 1;
                    otherPlayerId = 0;
                }
                if (interruptDecision[currentPlayerId] == NOT_DECIDED)
                {
                    askIfWishesToInterrupt = observer->players[currentPlayerId];
                    observer->isInterrupting = observer->players[currentPlayerId];
                    modal = 1;
                }
                else if (interruptDecision[currentPlayerId] == INTERRUPT)
                {
                    observer->isInterrupting = observer->players[currentPlayerId];

                }
                else
                {
                    if (interruptDecision[otherPlayerId] == NOT_DECIDED)
                    {
                        askIfWishesToInterrupt = observer->players[otherPlayerId];
                        observer->isInterrupting = observer->players[otherPlayerId];
                        modal = 1;
                    }
                    else if (interruptDecision[otherPlayerId] == INTERRUPT)
                    {
                        observer->isInterrupting = observer->players[otherPlayerId];
                    }
                    else
                    {
                        resolve();
                    }
                }
            }
        }
    }
    else if (mode == ACTIONSTACK_TARGET)
    {
        GuiLayer::Update(dt);
    }
    if (askIfWishesToInterrupt)
    {
        // WALDORF - added code to use a game option setting to determine how
        // long the Interrupt timer should be. If it is set to zero (0), the
        // game will wait for ever for the user to make a selection.
        if (options[Options::INTERRUPT_SECONDS].number > 0)
        {
            int extraTime = 0;
            //extraTime is a multiplier, it counts the number of unresolved stack actions
            //then is used to extend the time you have to interupt.
            //this prevents you from "running out of time" while deciding.
            //before this int was added, it was possible to run out of time if you had 10 stack actions
            //and set the timer to 4 secs. BUG FIX //http://code.google.com/p/wagic/issues/detail?id=464
            extraTime = count(0, NOT_RESOLVED, 0);
            if (extraTime == 0)
                extraTime = 1;//we never want this int to be 0.

            if (timer < 0)
                timer = static_cast<float>(options[Options::INTERRUPT_SECONDS].number * extraTime);
            timer -= dt;
            if (timer < 0)
                cancelInterruptOffer();
        }
    }
}

void ActionStack::cancelInterruptOffer(InterruptDecision cancelMode, bool log)
{
    int playerId = (observer->isInterrupting == observer->players[1]) ? 1 : 0;
    interruptDecision[playerId] = cancelMode;
    askIfWishesToInterrupt = NULL;
    observer->isInterrupting = NULL;
    timer = -1;
    if(log) {
        stringstream stream;
        stream << "no " << cancelMode;
        observer->logAction(playerId, stream.str());
    }
}

void ActionStack::endOfInterruption(bool log)
{
    int playerId = (observer->isInterrupting == observer->players[1]) ? 1 : 0;
    interruptDecision[playerId] = NOT_DECIDED;
    observer->isInterrupting = NULL;
    if(log)
        observer->logAction(playerId, "endinterruption");
}

//The player answered a question of a card (pay {1}? choose one). That is no answer to the spell or ability of the opponent that waits
//under it: they are asked about that one now. Their own spells go on, as always.
void ActionStack::endOfQuestion(Player * player)
{
    Interruptible * next = getLatest(NOT_RESOLVED);
    MTGCardInstance * source = !next ? NULL : next->type == ACTION_ABILITY ? static_cast<StackAbility *>(next)->ability->source : next->source;
    const bool othersPhaseEnds = next && next->type == ACTION_NEXTGAMEPHASE && observer->currentPlayer != player;
    if (othersPhaseEnds || (source && source->controller() != player))
        endOfInterruption(false);
    else
        cancelInterruptOffer(DONT_INTERRUPT, false);
}

JButton ActionStack::handleInterruptRequest( JButton inputKey, int& x, int& y )
{
    if ( gModRules.game.canInterrupt() && y >= 10 && y < (kIconVerticalOffset + 16))
    {
        if (x >= interruptBtnXOffset && x < noBtnXOffset )
            return JGE_BTN_SEC;
        
        if (x >= noBtnXOffset && x < noToAllBtnXOffset)
            return JGE_BTN_OK;
        
        if (x >= noToAllBtnXOffset && x < interruptDialogWidth)
            return JGE_BTN_PRI;
    }
    
    return inputKey;
}


bool ActionStack::isOnOwnHand()
{
    CardView * chosen = dynamic_cast<CardView *>(selector()->chosen());
    return gModRules.game.canInterrupt() && chosen && askIfWishesToInterrupt && chosen->getCard()->currentZone == askIfWishesToInterrupt->game->hand;
}

bool ActionStack::CheckUserInput(JButton inputKey)
{
    JButton key = inputKey;
    JButton trigger = (options[Options::REVERSETRIGGERS].number ? JGE_BTN_NEXT : JGE_BTN_PREV);
    //"Look at the board": Next (the next-phase button) brings the order menu back; every other key
    //goes on to the board (moving, zooming - a card click plays nothing, GameObserver::cardClick)
    if (isBrowsingTriggerOrder())
    {
        if (inputKey == trigger)
        {
            stopBrowsingTriggerOrder();
            return true;
        }
        return false;
    }
    if (mode == ACTIONSTACK_STANDARD)
    {        
        if (askIfWishesToInterrupt)
        {
            int x,y;
            if(observer->getInput()->GetLeftClickCoordinates(x, y))
            {
                key = handleInterruptRequest(inputKey, x, y);
            }
            
            if ((JGE_BTN_SEC == key && gModRules.game.canInterrupt()) || (JGE_BTN_OK == inputKey && isOnOwnHand()))
            {
                setIsInterrupting(askIfWishesToInterrupt);
                return true;
            }
            else if ((JGE_BTN_OK == key) || (trigger == key))
            {
                cancelInterruptOffer();
                return true;
            }
            else if ((JGE_BTN_PRI == key))
            {
                cancelInterruptOffer(DONT_INTERRUPT_ALL);
                return true;
            }
            observer->mLayers->look(key); //everything else is for reading
            return true;
        }
        else if (observer->isInterrupting)
        {
            if (JGE_BTN_SEC == key)
            {
                if (!observer->mExtraPayment && observer->getCurrentTargetChooser())
                {
                    observer->cancelCurrentAction(); //one step back: the card is not chosen any more, the answer goes on
                    return true;
                }
                if(observer->mExtraPayment)
                {
                    observer->mExtraPayment->action->CheckUserInput(JGE_BTN_SEC);
                    observer->mExtraPayment->forget();
                    observer->mExtraPayment = NULL;
                }
                endOfInterruption();
                return true;
            }
        }
    }
    else if (mode == ACTIONSTACK_TARGET)
    {
        if (modal)
        {
            if (JGE_BTN_UP == key)
            {
                if (mObjects[mCurr])
                {
                    int n = getNextIndex(((Interruptible *) mObjects[mCurr]), 0, 0, 1); //the newest is at the top
                    if (n != -1 && n != mCurr && mObjects[mCurr]->Leaving(JGE_BTN_UP))
                    {
                        mCurr = n;
                        mObjects[mCurr]->Entering();
                        DebugTrace("ACTIONSTACK UP TO mCurr = " << mCurr);
                    }
                }
                return true;
            }
            else if (JGE_BTN_DOWN == key)
            {
                if( mObjects[mCurr])
                {
                    int n = getPreviousIndex(((Interruptible *) mObjects[mCurr]), 0, 0, 1);
                    if (n!= -1 && n != mCurr && mObjects[mCurr]->Leaving(JGE_BTN_DOWN))
                    {
                        mCurr = n;
                        mObjects[mCurr]->Entering();
                        DebugTrace("ACTIONSTACK DOWN TO mCurr " << mCurr);
                    }
                }
                return true;
            }
            else if (JGE_BTN_OK == key)
            {
                DebugTrace("ACTIONSTACK CLICKED mCurr = " << mCurr);

                observer->stackObjectClicked(((Interruptible *) mObjects[mCurr]));
                return true;
            }
            return true; //Steal the input to other layers if we're visible
        }
        if (JGE_BTN_CANCEL == key)
        {
            if (modal) modal = 0;
            else modal = 1;
            return true;
        }
    }
    return false;
}

//Cleans history of last turn
int ActionStack::garbageCollect()
{
    std::vector<JGuiObject *>::iterator iter = mObjects.begin();

    while (iter != mObjects.end())
    {
        Interruptible * current = ((Interruptible *) *iter);
        if (current->state != NOT_RESOLVED)
        {
            //never leave a dangling pointer in the trigger batch or the order menu's lists
            triggerBatch.erase(std::remove(triggerBatch.begin(), triggerBatch.end(), current), triggerBatch.end());
            orderPending.erase(std::remove(orderPending.begin(), orderPending.end(), current), orderPending.end());
            orderFixed.erase(std::remove(orderFixed.begin(), orderFixed.end(), current), orderFixed.end());
            for (size_t g = 0; g < orderGroups.size(); g++)
                orderGroups[g].erase(std::remove(orderGroups[g].begin(), orderGroups[g].end(), current), orderGroups[g].end());
            AManaProducer * amp = dynamic_cast<AManaProducer*>(current);
            if(amp)
            {
                manaObjects.erase(iter);
            }
            iter = mObjects.erase(iter);
            observer->getCardSelector()->Remove(current);
            SAFE_DELETE(current);
        }
        else
            ++iter;
    }
    return 1;
}

// Fizzle action and put it in targetZone
void ActionStack::Fizzle(Interruptible * action, MTGCardInstance * fizzler, FizzleMode fizzleMode)
{
    if (!action)
    {
        DebugTrace("ACTIONSTACK ==ERROR==: action is NULL in ActionStack::Fizzle");
        return;
    }
    if (action->type == ACTION_SPELL)
    {
        Spell * spell = (Spell *) action;
        MTGCardInstance * _target = NULL;
        unsigned int position = 0;
        if (spell->source->alternateCostPaid[ManaCost::MANA_PAID_WITH_FLASHBACK] > 0 && fizzleMode != PUT_IN_EXILE_IMPRINT)
            fizzleMode = PUT_IN_EXILE; //wherever it would go when it leaves the stack
        switch (fizzleMode) {
        case PUT_IN_GRAVEARD:
            //Flashback-cast spells are exiled wherever they would leave
            //the stack - including when countered (CR 702.34a). The
            //resolved path already does this; the countered path sent
            //them back to the graveyard (Dread Return report in #1085).
            if (spell->source->alternateCostPaid[ManaCost::MANA_PAID_WITH_FLASHBACK] > 0
                || spell->source->basicAbilities[(int)Constants::TEMPFLASHBACK])
                spell->source->controller()->game->putInExile(spell->source);
            else
                spell->source->controller()->game->putInGraveyard(spell->source);
            break;
        case PUT_IN_HAND:
            spell->source->controller()->game->putInHand(spell->source);
            break;
        case PUT_IN_EXILE:
        case PUT_IN_EXILE_IMPRINT:
            _target = spell->source->controller()->game->putInExile(spell->source);
            if (_target && fizzler && fizzleMode == PUT_IN_EXILE_IMPRINT){
                fizzler->imprintedCards.push_back(_target);
                if (fizzler->imprintedCards.size()){
                    if (fizzler->imprintedCards.back()->getName().size()){
                        fizzler->currentimprintName = fizzler->imprintedCards.back()->getName();
                        fizzler->imprintedNames.push_back(fizzler->imprintedCards.back()->getName());
                    }
                }
            }
            break;
        case PUT_IN_LIBRARY_TOP:
        case PUT_IN_LIBRARY_SECOND:
        case PUT_IN_LIBRARY_BOTTOM:
            _target = spell->source->controller()->game->putInLibrary(spell->source);
            if (_target && fizzleMode == PUT_IN_LIBRARY_BOTTOM){
                MTGLibrary * library = _target->owner->game->library;
                vector<MTGCardInstance *>oldOrder = library->cards;
                vector<MTGCardInstance *>newOrder;
                newOrder.push_back(_target);
                for(unsigned int k = 0 ;k < oldOrder.size(); ++k)
                {
                    MTGCardInstance * rearranged = oldOrder[k];
                    if(rearranged != _target)
                        newOrder.push_back(rearranged);
                }
                library->cards = newOrder;
            } else if (_target && fizzleMode == PUT_IN_LIBRARY_SECOND){
                position = 2;
                MTGLibrary * library = _target->owner->game->library;
                vector<MTGCardInstance *>oldOrder = library->cards;
                vector<MTGCardInstance *>newOrder;
                if(position > oldOrder.size())
                    position = oldOrder.size(); //Avoid to exceed the library dimension.
                for(unsigned int k = 0; k < oldOrder.size() - position; ++k)
                {
                    MTGCardInstance * rearranged = oldOrder[k];
                    if(rearranged != _target)
                        newOrder.push_back(rearranged);
                }
                newOrder.push_back(_target);
                for(unsigned int k = oldOrder.size() - position ; k < oldOrder.size(); ++k)
                {
                    MTGCardInstance * rearranged = oldOrder[k];
                    if(rearranged != _target)
                        newOrder.push_back(rearranged);
                }
                library->cards = newOrder;
            }
            break;
        }
    }
    action->state = RESOLVED_NOK;
}

CardSelector * ActionStack::selector()
{
    return static_cast<CardSelector *>(observer->getCardSelector());
}

//Is the question for the player at this screen?
bool ActionStack::isAskedHere()
{
    return askIfWishesToInterrupt && askIfWishesToInterrupt->displayStack();
}

//What can be read while somebody is asked about it, the newest last
void ActionStack::listWaiting(vector<PlayGuiObject*>& waiting)
{
    waiting.clear();
    if (getCurrentTutorial() || mode != ACTIONSTACK_STANDARD || !askIfWishesToInterrupt || !askIfWishesToInterrupt->displayStack())
        return;
    for (size_t i = 0; i < mObjects.size(); ++i)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if (current && current->state == NOT_RESOLVED && current->card())
            waiting.push_back(current);
    }
}

//The list is only open while the cursor is on it: the cards under it have to be seen too
void ActionStack::arrange()
{
    if (mode != ACTIONSTACK_STANDARD || !askIfWishesToInterrupt)
        return;
    mPanelX = selector()->showsAtRight() ? kLeftPanelX : kPanelX;
    mPanelY = 2;
    mRows.clear();
    mIsOpen = selector()->isOnStack();
    int chosen = 0;
    bool readable = false;
    for (size_t i = mObjects.size(); i-- > 0;)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if (!current || current->state != NOT_RESOLVED)
            continue;
        if (current == selector()->chosen())
            chosen = mRows.size();
        readable = readable || current->card();
        mRows.push_back(current);
    }
    if (!readable)
        mIsOpen = true; //nothing to go to
    mFirstRow = (std::max)(0, (std::min)(chosen - kMostRows / 2, (int) mRows.size() - kMostRows));
    for (size_t i = 0; i < mRows.size(); ++i)
    {
        mRows[i]->x = mPanelX + kPanelWidth / 2;
        mRows[i]->y = mIsOpen ? rowY(i) + kRowHeight / 2 : mPanelY + 12;
        mRows[i]->alpha = mIsOpen || !i ? 255.0f : 0.0f;
        mRows[i]->UpdateNow();
    }
}

float ActionStack::rowY(int row) const
{
    return mPanelY + (mPanelY > 20 ? 21 : 38) + (row - mFirstRow) * kRowHeight;
}

float ActionStack::panelRight()
{
    return isAskedHere() && mode == ACTIONSTACK_STANDARD && !getCurrentTutorial() ? mPanelX + kPanelWidth : 0;
}

void ActionStack::readOn()
{
    timer = -1;
}

void ActionStack::showUnasked(MTGCardInstance * card)
{
    if (!card || card->controller() == observer->mLayers->getRenderedPlayer())
        return;
    mUnasked = card->getMTGId();
    mUnaskedTime = kUnaskedTime;
}

void ActionStack::renderUnasked()
{
    MTGCard * card = mUnaskedTime > 0 ? MTGCollection()->getCardById(mUnasked) : NULL;
    if (!card)
        return;
    const bool atRight = selector()->showsCard() && !selector()->showsAtRight();
    const Pos pos(atRight ? observer->mLayers->RightBoundary() - CardGui::BigWidth / 2 : CardGui::BigWidth / 2, 141, 0.8f, 0, 220 * (std::min)(1.0f, mUnaskedTime / 0.3f));
    CardGui::DrawCard(card, pos, selector()->GetDrawMode());
}

//What the buttons do. On a card of the player's hand Cross means that card, and not "no"
void ActionStack::renderChoices(float y, bool withCard)
{
    const string respond = _(kInterruptString), pass = _(kNoString), passAll = _(kNoToAllString);
    const bool all = mRows.size() > 1;
    WFont * font = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    font->SetScale(DEFAULT_MAIN_FONT_SCALE);
    font->SetColor(PanelLook::white());
    const float iconWidth = 10, gap = 10;
    float wide = 3 * (iconWidth + gap) + font->GetStringWidth(respond.c_str()) + font->GetStringWidth(pass.c_str())
        + (all ? font->GetStringWidth(passAll.c_str()) : 0) + (withCard ? 16 : 0);
    if (wide > kPanelWidth - 10)
        font->SetScale(DEFAULT_MAIN_FONT_SCALE * (kPanelWidth - 10 - 3 * iconWidth - 16) / (wide - 3 * iconWidth));

    float x = mPanelX + 13;
    interruptBtnXOffset = static_cast<int>(x - 10);
    if (gModRules.game.canInterrupt())
    {
        ButtonHints::draw(JGE_BTN_SEC, x, y + 6, kGamepadIconSize);
        if (withCard)
            ButtonHints::draw(JGE_BTN_OK, x += 16, y + 6, kGamepadIconSize);
        x += iconWidth;
        font->DrawString(respond, x, y);
        x += font->GetStringWidth(respond.c_str()) + gap;
    }
    noBtnXOffset = static_cast<int>(x - 8);
    ButtonHints::draw(withCard ? (options[Options::REVERSETRIGGERS].number ? JGE_BTN_NEXT : JGE_BTN_PREV) : JGE_BTN_OK, x + (withCard ? 3 : 0), y + 6, kGamepadIconSize);
    x += iconWidth + (withCard ? 5 : 0);
    font->DrawString(pass, x, y);
    x += font->GetStringWidth(pass.c_str()) + gap;
    noToAllBtnXOffset = static_cast<int>(x - 8);
    if (all)
    {
        ButtonHints::draw(JGE_BTN_PRI, x, y + 6, kGamepadIconSize);
        x += iconWidth;
        font->DrawString(passAll, x, y);
        x += font->GetStringWidth(passAll.c_str()) + gap;
    }
    interruptDialogWidth = static_cast<int>(x);
    font->SetScale(DEFAULT_MAIN_FONT_SCALE);
}

//The panel with the first line: what it is about, and at the right a button
void ActionStack::renderPanel(const string& title, JButton button, const string& hint, float height)
{
    SimpleMenu::RenderPanel(mPanelX, mPanelY, kPanelWidth, height);
    WFont * font = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
    font->SetScale(0.9f);
    const float hintWidth = font->GetStringWidth(hint.c_str());
    PanelLook::write(title, mPanelX + 8, mPanelY + 4, DEFAULT_MAIN_FONT_SCALE, PanelLook::gold(), JGETEXT_LEFT, kPanelWidth - hintWidth - 34);
    ButtonHints::draw(button, mPanelX + kPanelWidth - 15 - hintWidth, mPanelY + 10, 0.4f);
    PanelLook::write(hint, mPanelX + kPanelWidth - 6, mPanelY + 5, 0.9f, PanelLook::grey(), JGETEXT_RIGHT);
}

void ActionStack::renderRows(Interruptible * chosen)
{
    const int last = (std::min)((int) mRows.size(), mFirstRow + kMostRows);
    for (int i = mFirstRow; i < last; ++i)
    {
        Interruptible * current = mRows[i];
        const float y = rowY(i);
        if (current == chosen && mRows.size() > 1)
            SimpleMenu::RenderHighlight(mPanelX + 2, y, kPanelWidth - 4, kRowHeight - 1);
        const float x = current->x, middle = current->y;
        current->x = mPanelX + 8;
        current->y = y + 1;
        current->mHeight = kRowHeight - 3;
        current->Render();
        current->x = x;
        current->y = middle;
    }
    if ((int) mRows.size() > kMostRows)
    {
        const float height = kMostRows * kRowHeight - 2, part = height * kMostRows / mRows.size();
        JRenderer * renderer = JRenderer::GetInstance();
        renderer->FillRect(mPanelX + kPanelWidth - 5, rowY(mFirstRow), 2, height, SCREEN_COLOR(255, 70, 64, 50));
        renderer->FillRect(mPanelX + kPanelWidth - 5, rowY(mFirstRow) + height * mFirstRow / mRows.size(), 2, part, SCREEN_COLOR(255, 214, 178, 96));
    }
}

void ActionStack::Render()
{
    //This is a hack to avoid rendering the stack above the tuto messages
    //Ideally, the tuto messages should be moved to a layer above this one
    if (getCurrentTutorial())
        return;

    static const float x0 = 250, y0 = 0, width = 200; //the fork's trigger-order view below
    //"Look at the board" while ordering triggers: the stack as it stands, top (resolves first) at the
    //top, with no interrupt buttons - nothing can be done to it until the triggers are ordered
    if (mode == ACTIONSTACK_STANDARD && isBrowsingTriggerOrder())
    {
        float total = 0.f;
        for (size_t i = 0; i < mObjects.size(); i++)
        {
            Interruptible * current = (Interruptible *) mObjects[i];
            if (current && current->state == NOT_RESOLVED)
                total += current->mHeight;
        }
        const float panel = y0 + 16; //below the phase bar, which says "press Next to order them"
        const float top = panel + 18;
        JRenderer * renderer = JRenderer::GetInstance();
        renderer->FillRect(x0 - 7, panel, width + 17, total + 22, ARGB(225,5,5,5));
        renderer->DrawRect(x0 - 7, panel, width + 17, total + 22, ARGB(255,240,240,240));
        WFont * mFont = observer->getResourceManager()->GetWFont(Fonts::MAIN_FONT);
        mFont->SetBase(0);
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
        mFont->SetColor(ARGB(255,255,255,255));
        mFont->DrawString(_("Stack (top resolves first)"), x0 + 5, panel + 3);
        float below = 0.f;
        for (size_t i = 0; i < mObjects.size(); i++)
        {
            Interruptible * current = (Interruptible *) mObjects[i];
            if (current && current->state == NOT_RESOLVED)
            {
                below += current->mHeight;
                current->x = x0;
                current->y = top + (total - below);
                current->Render();
            }
        }
        return;
    }


    const string view = selector()->GetDrawMode() == DrawMode::kText ? _("Picture") : _("Text");
    if (mode == ACTIONSTACK_STANDARD)
    {
        renderUnasked();
        if (!askIfWishesToInterrupt || !askIfWishesToInterrupt->displayStack())
            return;
        if (observer->mExtraPayment)
        {
            observer->mExtraPayment->action->CheckUserInput(JGE_BTN_SEC);
            observer->mExtraPayment->forget();
            observer->mExtraPayment = NULL;
        }
        for (size_t i = 0; i < mRows.size(); ++i)
            if (!has(mRows[i]) || mRows[i]->state != NOT_RESOLVED)
                return; //arranged again in the next update
        Interruptible * newest = NULL;
        for (size_t i = mRows.size(); i-- > 0;)
            if (mRows[i]->card())
                newest = mRows[i];

        const float rows = mIsOpen ? (std::min)((int) mRows.size(), (int) kMostRows) * kRowHeight + 2 : 0;
        std::ostringstream title;
        title << _(kInterruptMessageString);
        if (options[Options::INTERRUPT_SECONDS].number != 0 && timer >= 0)
            title << " " << static_cast<int>(timer);
        if (!mIsOpen && newest)
            title << "  " << _(newest->card()->getName());
        renderPanel(title.str(), JGE_BTN_CANCEL, view, 37 + rows);
        renderChoices(mPanelY + 20, isOnOwnHand());
        if (mIsOpen)
            renderRows(static_cast<Interruptible *>(dynamic_cast<Interruptible *>(selector()->chosen())));
    }
    else if (mode == ACTIONSTACK_TARGET && modal)
    {
        mPanelX = kPanelX;
        mPanelY = 22; //one line for the title
        mRows.clear();
        int chosen = 0;
        for (size_t i = mObjects.size(); i-- > 0;)
        {
            Interruptible * current = (Interruptible *) mObjects[i];
            if (!current || !current->display)
                continue;
            if ((int) i == mCurr)
                chosen = mRows.size();
            mRows.push_back(current);
        }
        if (mRows.empty())
            return;
        mFirstRow = (std::max)(0, (std::min)(chosen - kMostRows / 2, (int) mRows.size() - kMostRows));
        renderPanel(_("Choose the target"), JGE_BTN_CANCEL, _("Hide"), 23 + (std::min)((int) mRows.size(), (int) kMostRows) * kRowHeight);
        renderRows(mRows[chosen]);
        if (MTGCardInstance * card = mRows[chosen]->state == NOT_RESOLVED ? mRows[chosen]->card() : NULL)
            CardGui::DrawCard(card, Pos(CardGui::BigWidth / 2, 141, 0.8f, 0, 220), selector()->GetDrawMode());
    }
}

#if defined (WIN32) || defined (LINUX)  || defined (IOS)

void Interruptible::Dump()
{
    string stype, sstate, sdisplay = "";
    switch (type)
    {
    case ACTION_SPELL:
        stype = "spell";
        break;
    case ACTION_DAMAGE:
        stype = "damage";
        break;
    case ACTION_DAMAGES:
        stype = "damages";
        break;
    case ACTION_NEXTGAMEPHASE:
        stype = "next phase";
        break;
    case ACTION_DRAW:
        stype = "draw";
        break;
    case ACTION_PUTINGRAVEYARD:
        stype = "put in graveyard";
        break;
    case ACTION_ABILITY:
        stype = "ability";
        break;
    default:
        stype = "unknown";
        break;
    }

    switch(state)
    {
    case NOT_RESOLVED:
        sstate = "not resolved";
        break;
    case RESOLVED_OK:
        sstate = "resolved";
        break;
    case RESOLVED_NOK:
        sstate = "fizzled";
        break;
    default:
        sstate = "unknown";
        break;
    }
    DebugTrace("type: " << stype << " " << type << " - state: " << sstate << " " << state << " - display: " << display);
}

void ActionStack::Dump()
{
    DebugTrace("=====\nDumping Action Stack=====");
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        Interruptible * current = (Interruptible *)mObjects[i];
        current->Dump();
    }
}

#endif

StackAbility * ActionStack::findStackAbility(Player * who, int kind, TargetChooser * sourceTc)
{
    for (int i = (int)(mObjects.size()) - 1; i >= 0; i--)
    {
        Interruptible * it = (Interruptible *) mObjects[i];
        if (!it || it == resolvingAction || it->state != NOT_RESOLVED)
            continue;
        StackAbility * sa = dynamic_cast<StackAbility *>(it);
        if (!sa || !sa->ability || !sa->ability->source)
            continue;
        if (who && sa->ability->source->controller() != who)
            continue;
        //A bare auto= ETB put on the stack (etbTrigger) is an ActivatedAbility subclass, but a trigger.
        bool triggered = dynamic_cast<TriggeredAbility *>(sa->ability) != NULL || sa->ability->etbTrigger;
        if ((kind == 1 && triggered) || (kind == 2 && !triggered))
            continue;
        if (sourceTc && !sourceTc->canTarget(sa->ability->source))
            continue;
        return sa;
    }
    return NULL;
}

bool ActionStack::hasReadyTriggerCopier(Player * who)
{
    if (!who || !observer->mLayers || !observer->mLayers->actionLayer())
        return false;
    ActionLayer * al = observer->mLayers->actionLayer();
    for (size_t i = 0; i < al->mObjects.size(); i++)
    {
        GenericActivatedAbility * gaa = dynamic_cast<GenericActivatedAbility *>(al->mObjects[i]);
        if (!gaa || !gaa->source || gaa->source->controller() != who)
            continue;
        AADuplicateAbility * dup = dynamic_cast<AADuplicateAbility *>(gaa->ability);
        if (!dup || dup->kind == 1)
            continue;
        if (!gaa->source->isInPlay(observer) || gaa->source->isTapped())
            continue;
        return true;
    }
    return false;
}

MTGCardInstance * ActionStack::counterStackAbility(int kind, TargetChooser * sourceTc, bool destroySource)
{
    StackAbility * found = findStackAbility(NULL, kind, sourceTc);
    if (!found)
        return NULL;
    //Countered: it leaves the stack without resolving, as Fizzle does for a spell.
    found->state = RESOLVED_NOK;
    MTGCardInstance * src = found->ability->source;
    if (destroySource && src && src->isInPlay(observer))
        src->destroy();
    return src;
}

int ActionStack::copyStackAbility(Player * you, int kind, TargetChooser * sourceTc, int times)
{
    StackAbility * found = findStackAbility(you, kind, sourceTc);
    if (!found)
        return 0;
    int made = 0;
    copyingAbility = true;
    for (int n = 0; n < times; n++)
    {
        //A clone carries its own TargetChooser (ActionElement's copy constructor clones it, targets
        //included), so the copy resolving first does not clear the original's targets. StackAbility does
        //not own its ability, and the clone is never added to the game, so it is left allocated.
        MTGAbility * copy = found->ability->clone();
        if (!copy)
            break;
        addAbility(copy);
        made++;
    }
    copyingAbility = false;
    return made;
}

TargetChooser * ActionStack::targetsOf(Interruptible * item)
{
    if (Spell * spell = dynamic_cast<Spell *>(item))
        return spell->tc;
    if (StackAbility * sa = dynamic_cast<StackAbility *>(item))
    {
        //the ability knows only the targets of its last use; this use's are in the stack item
        TargetChooser * tc = sa->ability ? sa->ability->getActionTc() : NULL;
        if (tc && sa->targets.size())
            tc->setTargetsTo(sa->targets);
        return tc;
    }
    return NULL;
}

void ActionStack::keepTargets(Interruptible * item)
{
    StackAbility * sa = dynamic_cast<StackAbility *>(item);
    TargetChooser * tc = sa && sa->ability ? sa->ability->getActionTc() : NULL;
    if (tc && sa->targets.size()) //StackAbility::resolve puts these back on the chooser
        sa->targets = tc->getTargetsFrom();
}

bool ActionStack::isUnresolved(Interruptible * item)
{
    for (size_t i = 0; i < mObjects.size(); i++)
        if (mObjects[i] == item)
            return item->state == NOT_RESOLVED;
    return false;
}

Interruptible * ActionStack::findRetargetable(int kind, Targetable * newTarget, bool singleTarget)
{
    for (int i = (int)(mObjects.size()) - 1; i >= 0; i--)
    {
        Interruptible * it = (Interruptible *) mObjects[i];
        if (!it || it == resolvingAction || it->state != NOT_RESOLVED)
            continue;
        StackAbility * sa = dynamic_cast<StackAbility *>(it);
        if (kind == 1 || kind == 2)
        {
            if (!sa || !sa->ability)
                continue;
            if (kind == 1 && (dynamic_cast<TriggeredAbility *>(sa->ability) || sa->ability->etbTrigger))
                continue;
        }
        else if (!sa && !dynamic_cast<Spell *>(it))
            continue;
        TargetChooser * tc = targetsOf(it);
        if (!tc || !tc->getNbTargets())
            continue;
        if (singleTarget && tc->getNbTargets() != 1)
            continue;
        if (newTarget && (tc->alreadyHasTarget(newTarget) || !tc->canTarget(newTarget)))
            continue;
        return it;
    }
    return NULL;
}

//
// Simultaneous triggered abilities: APNAP order and the order menu (CR 603.3b, CR 101.4)
//

int ActionStack::effectiveTriggerOrderMode()
{
    if (triggerOrderMode != TRIGGER_ORDER_OPTION)
        return triggerOrderMode;
    return options[Options::ORDER_TRIGGERS].number == OptionOrderTriggers::AUTOMATIC ? TRIGGER_ORDER_AUTO : TRIGGER_ORDER_ASK;
}

static string orderLower(string s)
{
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s;
}

static string orderTrim(const string& s)
{
    size_t b = s.find_first_not_of(" \t");
    if (b == string::npos)
        return "";
    size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

//Reminder text "(...)" adds nothing to a menu label.
static string orderStripReminder(const string& s)
{
    string out;
    int depth = 0;
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '(')
            depth++;
        else if (s[i] == ')' && depth > 0)
            depth--;
        else if (!depth)
            out += s[i];
    }
    //"draw a card. (reminder)" leaves a stray space before the end
    string tidy;
    for (size_t i = 0; i < out.size(); i++)
        if (!(out[i] == ' ' && (tidy.empty() || tidy[tidy.size() - 1] == ' ')))
            tidy += out[i];
    return orderTrim(tidy);
}

static void orderReplaceAll(string& s, const string& from, const string& to)
{
    if (from.empty())
        return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != string::npos)
    {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

static int orderRoman(const string& r)
{
    static const char * numerals[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    for (int i = 0; i < 7; i++)
        if (r == numerals[i])
            return i + 1;
    return 0;
}

//The paragraphs of a card's text= (" -- " separates them), reminder text removed.
static vector<string> orderParagraphs(const string& text)
{
    vector<string> out;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t sep = text.find(" -- ", start);
        string para = text.substr(start, sep == string::npos ? string::npos : sep - start);
        para = orderStripReminder(para);
        if (para.size())
            out.push_back(para);
        if (sep == string::npos)
            break;
        start = sep + 4;
    }
    return out;
}

//"When/Whenever/At ..." clauses of the card's text, each from its first word to the next such clause.
//The parenthesized reminder texts of a card: Afterlife, Exploit, Dethrone... say their trigger there.
static vector<string> orderReminders(const string& text)
{
    vector<string> out;
    int depth = 0;
    string cur;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == '(')
        {
            if (depth++ == 0)
                cur.clear();
            continue;
        }
        if (text[i] == ')' && depth > 0)
        {
            if (--depth == 0 && orderTrim(cur).size())
                out.push_back(orderTrim(cur));
            continue;
        }
        if (depth)
            cur += text[i];
    }
    return out;
}

static vector<string> orderClausesOf(const vector<string>& paras);

static vector<string> orderTriggerClauses(const string& text, bool reminders = false)
{
    return orderClausesOf(reminders ? orderReminders(text) : orderParagraphs(text));
}

static vector<string> orderClausesOf(const vector<string>& paras)
{
    vector<string> clauses;
    static const char * starts[] = { "When ", "Whenever ", "At the beginning", "At end of", "At the end" };
    for (size_t p = 0; p < paras.size(); p++)
    {
        const string& para = paras[p];
        vector<size_t> found;
        for (size_t i = 0; i < para.size(); i++)
        {
            //a clause starts the paragraph, or follows a sentence end or an ability word's dash
            bool boundary = i == 0 || (i >= 2 && (para.compare(i - 2, 2, ". ") == 0 || para.compare(i - 2, 2, "- ") == 0));
            if (!boundary)
                continue;
            for (int k = 0; k < 5; k++)
                if (para.compare(i, strlen(starts[k]), starts[k]) == 0)
                {
                    found.push_back(i);
                    break;
                }
        }
        for (size_t f = 0; f < found.size(); f++)
        {
            size_t end = f + 1 < found.size() ? found[f + 1] : string::npos;
            clauses.push_back(orderTrim(para.substr(found[f], end == string::npos ? string::npos : end - found[f])));
        }
    }
    return clauses;
}

//The text of Saga chapter n ("I, II - Draw a card." serves chapters 1 and 2).
static string orderChapterText(const string& text, int n)
{
    vector<string> paras = orderParagraphs(text);
    for (size_t p = 0; p < paras.size(); p++)
    {
        const string& para = paras[p];
        size_t dash = para.find(" - ");
        if (dash == string::npos || dash > 20)
            continue;
        string nums = para.substr(0, dash);
        bool match = false, allRoman = true;
        size_t start = 0;
        while (start <= nums.size())
        {
            size_t comma = nums.find(',', start);
            string r = orderTrim(nums.substr(start, comma == string::npos ? string::npos : comma - start));
            int v = orderRoman(r);
            if (!v)
                allRoman = false;
            if (v == n)
                match = true;
            if (comma == string::npos)
                break;
            start = comma + 1;
        }
        if (allRoman && match)
            return orderTrim(para.substr(dash + 3));
    }
    return "";
}

//Words in a card's trigger condition that go with a trigger spec ("movedTo(this|graveyard) from(battlefield)").
static vector<string> orderKeywords(const string& specIn, bool etb)
{
    vector<string> k;
    if (etb)
    {
        k.push_back("enters");
        return k;
    }
    string spec = orderLower(specIn);
    size_t mv = spec.find("movedto(");
    if (mv != string::npos)
    {
        size_t bar = spec.find('|', mv);
        size_t close = spec.find(')', mv);
        string subject = spec.substr(mv + 8, (bar == string::npos ? close : bar) - (mv + 8));
        string dest = (bar != string::npos && bar < close) ? spec.substr(bar + 1, close - bar - 1) : "";
        bool fromPlay = spec.find("battlefield", close) != string::npos;
        if (dest.find("graveyard") != string::npos && fromPlay)
        {
            k.push_back("dies");
            k.push_back("die");
            k.push_back("put into a graveyard");
        }
        else if (dest.find("graveyard") != string::npos)
            k.push_back("graveyard");
        else if (dest.find("battlefield") != string::npos)
        {
            k.push_back("enters");
            k.push_back("enter");
        }
        else if (dest.find("nonbattlezone") != string::npos)
            k.push_back("leaves");
        else if (dest.find("exile") != string::npos)
            k.push_back("exile");
        else if (dest.find("hand") != string::npos)
            k.push_back("hand");
        else if (dest.find("library") != string::npos)
            k.push_back("library");
        if (subject.find("land") != string::npos)
            k.push_back("land");
        if (subject.find("other") != string::npos)
            k.push_back("another");
        if (subject.find("creature") != string::npos)
            k.push_back("creature");
        if (subject.find("artifact") != string::npos)
            k.push_back("artifact");
        if (subject.find("token") != string::npos)
            k.push_back("token");
        return k;
    }
    struct Pair { const char * spec; const char * word; };
    static const Pair pairs[] = {
        { "upkeep", "upkeep" }, { "drawn", "draw" }, { "draw", "draw step" }, { "endofturn", "end step" },
        { " end", "end step" }, { "combatbegins", "beginning of combat" }, { "firstmain", "main phase" },
        { "secondmain", "main phase" }, { "attacking", "attacks" }, { "attacked", "attacks" },
        { "blocking", "blocks" }, { "blocked", "blocked" }, { "combatdamage", "combat damage" },
        { "damaged", "damage" }, { "casted", "cast" }, { "lifed", "gain life" }, { "lifeof", "gain life" },
        { "lifelost", "lose life" }, { "lifeloss", "lose life" }, { "tapped", "tapped" }, { "untapped", "untap" },
        { "sacrificed", "sacrifice" }, { "discarded", "discard" }, { "cycled", "cycle" },
        { "counteradded", "counter" }, { "counterremoved", "counter" }, { "targeted", "target" },
        { "explored", "explore" }, { "mutated", "mutate" }, { "vehicled", "crew" }, { "transformed", "transform" },
        { "foretold", "foretell" }, { "dungeoncompleted", "dungeon" }, { "surveiled", "surveil" },
        { "scryed", "scry" }, { "tokencreated", "create" }, { "bending", "bend" }, { "trained", "train" },
        { "becomesmonarch", "monarch" }, { "proliferated", "proliferate" }, { "shuffled", "shuffle" }
    };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
        if (spec.find(pairs[i].spec) != string::npos)
            k.push_back(pairs[i].word);
    return k;
}

//An author's name(...) at the head of the effect line ("may name(Draw a card) draw:1").
static string orderNameFromLine(const string& line)
{
    string s = orderTrim(line);
    const char * lead[] = { "may ", "choice " };
    for (int i = 0; i < 2; i++)
        if (orderLower(s).compare(0, strlen(lead[i]), lead[i]) == 0)
            s = orderTrim(s.substr(strlen(lead[i])));
    if (orderLower(s).compare(0, 5, "name(") != 0)
        return "";
    size_t close = s.find(')');
    if (close == string::npos)
        return "";
    return orderTrim(s.substr(5, close - 5));
}

//Menu text that is a real description, not a default ("Ability") or syntax.
static bool orderReadable(const string& s)
{
    if (s.size() < 3 || s.find_first_of("()|$!{}[]:@~") != string::npos)
        return false;
    string l = orderLower(s);
    return l != "ability" && l != "action" && l != "triggered ability";
}

//"put a 1/1 red Elemental creature token onto the battlefield" (older wording, anywhere in the
//effect: Bitterblossom's "you lose 1 life and put ...") -> "create a 1/1 red Elemental token"
static string orderPutToCreate(string s)
{
    size_t from = 0;
    while (from < s.size())
    {
        string low = orderLower(s);
        size_t put = low.find("put ", from);
        if (put == string::npos)
            break;
        if (put > 0 && low[put - 1] != ' ')
        {
            from = put + 4;
            continue;
        }
        size_t onto = low.find(" onto the battlefield", put);
        size_t token = low.find(" token", put);
        size_t stop = low.find('.', put);
        if (onto == string::npos || token == string::npos || token > onto || (stop != string::npos && stop < onto))
        {
            from = put + 4;
            continue;
        }
        string verb = s[put] == 'P' ? "Create " : "create ";
        s = s.substr(0, put) + verb + s.substr(put + 4, onto - put - 4) + s.substr(onto + 21);
        from = put + verb.size();
    }
    return s;
}

//Keywords a token is created "with": the " and " in "with flying and haste" does not end the token
static bool orderIsKeyword(const string& word)
{
    static const char * words[] = { "flying", "haste", "vigilance", "trample", "lifelink", "deathtouch", "reach",
        "menace", "first", "double", "defender", "hexproof", "indestructible", "ward", "prowess", "\"", 0 };
    for (int i = 0; words[i]; i++)
        if (word.compare(0, strlen(words[i]), words[i]) == 0)
            return true;
    return false;
}

//"create a 1/1 black Faerie Rogue token with flying" -> "create Faerie";
//"create two 1/1 white Spirit tokens with flying" -> "create two Spirit tokens"
static string orderShortTokens(string s)
{
    size_t from = 0;
    while (from < s.size())
    {
        string low = orderLower(s);
        size_t c = low.find("create ", from);
        if (c == string::npos)
            break;
        size_t tok = low.find(" token", c);
        size_t stop = low.find_first_of(".;", c);
        if (tok == string::npos || (stop != string::npos && tok > stop))
        {
            from = c + 7;
            continue;
        }
        string body = s.substr(c + 7, tok - c - 7);
        bool plural = low.compare(tok, 7, " tokens") == 0;
        size_t end = tok + (plural ? 7 : 6);
        //what the token is "with"/"named"/"that ...": dropped up to the next clause
        if (low.compare(end, 6, " with ") == 0 || low.compare(end, 7, " named ") == 0 || low.compare(end, 6, " that ") == 0)
        {
            size_t e = end + 1;
            while (e < s.size())
            {
                if (low[e] == '.' || low[e] == ';' || low.compare(e, 2, ", ") == 0)
                    break;
                if (low.compare(e, 5, " and ") == 0 && !orderIsKeyword(low.substr(e + 5)))
                    break;
                e++;
            }
            end = e;
        }
        string count = body.substr(0, body.find(' '));
        string type;
        size_t w = 0;
        while (w < body.size())
        {
            size_t sp = body.find(' ', w);
            string word = body.substr(w, sp == string::npos ? string::npos : sp - w);
            if (word.size() && word[0] >= 'A' && word[0] <= 'Z')
            {
                type = word;
                break;
            }
            if (sp == string::npos)
                break;
            w = sp + 1;
        }
        if (type.empty())
        {
            from = end;
            continue;
        }
        string repl = (count == "a" || count == "an") ? type : count + " " + type + " tokens";
        s = s.substr(0, c + 7) + repl + s.substr(end);
        from = c + 7 + repl.size();
    }
    return s;
}

static bool orderStartsWith(const string& s, const char * prefix)
{
    return orderLower(s).compare(0, strlen(prefix), prefix) == 0;
}

//The menu's short form of an effect: enough to tell which trigger it is (John, 2026-12-04:
//"Bitterblossom: Lose life and create Faerie ... enough to know which trigger it is").
static string orderShorten(string e)
{
    //reminder text, then the first sentence only
    size_t open;
    while ((open = e.find(" (")) != string::npos && e.find(')', open) != string::npos)
        e.erase(open, e.find(')', open) - open + 1);
    bool more = false;
    size_t stop = e.find(". ");
    if (stop != string::npos)
    {
        e = e.substr(0, stop);
        more = true;
    }
    e = orderShortTokens(e);
    //"each opponent loses 1 life and you gain 1 life" -> "Drain 1"
    static const char * drainers[] = { "each opponent loses ", "target opponent loses ", "target player loses ", 0 };
    for (int d = 0; drainers[d]; d++)
    {
        string low = orderLower(e);
        size_t at = low.find(drainers[d]);
        if (at == string::npos)
            continue;
        size_t n = at + strlen(drainers[d]);
        size_t lifeAt = low.find(" life and you gain ", n);
        if (lifeAt == string::npos)
            continue;
        string amount = low.substr(n, lifeAt - n);
        size_t g = lifeAt + 19;
        if (low.compare(g, amount.size() + 5, amount + " life") == 0 && amount.size() < 12)
            e = e.substr(0, at) + "drain " + amount + e.substr(g + amount.size() + 5);
    }
    static const char * swaps[][2] = {
        { " until end of turn", " this turn" },
        { " onto the battlefield", " onto battlefield" },
        { " from your graveyard", " from graveyard" },
        { " into your hand", " to hand" },
        { " to your hand", " to hand" },
        { " to its owner's hand", " to hand" },
        { " to their owner's hand", " to hand" },
        { " of your choice", "" },
        { " and you gain ", " and gain " },
        { " and you lose ", " and lose " },
        { " and you draw ", " and draw " },
        { ", then ", ", " },
        { "each opponent loses ", "opponents lose " },
        { "Each opponent loses ", "Opponents lose " },
        { 0, 0 } };
    for (int i = 0; swaps[i][0]; i++)
        orderReplaceAll(e, swaps[i][0], swaps[i][1]);
    if (orderStartsWith(e, "until end of turn, "))
        e = e.substr(19);
    if (orderStartsWith(e, "you may "))
        e = "may " + e.substr(8);
    else if (orderStartsWith(e, "you "))
        e = e.substr(4);
    if (orderStartsWith(e, "it deals "))
        e = "deal " + e.substr(9);
    e = orderTrim(e);
    while (e.size() && (e[e.size() - 1] == ',' || e[e.size() - 1] == '.'))
        e.erase(e.size() - 1);
    if (more)
        e += "...";
    if (e.size() && e[0] >= 'a' && e[0] <= 'z')
        e[0] = (char) (e[0] - 'a' + 'A');
    return e;
}

string ActionStack::triggerOrderLabel(MTGAbility * a, bool shortForm)
{
    if (!a || !a->source)
        return "Triggered ability";
    MTGCardInstance * card = a->source;
    string name = card->name;
    //Drawing a card (the menu's own preview, a zoom) formats its text once and empties card->text
    //(CardPrimitive::getFormattedText): read it back from the formatted lines then, or the menu
    //reopened after "Look at the board" loses the card's words ("Cinder Giant: Deal 2 Damage")
    string text = card->text;
    if (text.empty())
    {
        const vector<string>& lines = card->getFormattedText(true);
        for (size_t i = 0; i < lines.size(); i++)
            text += (i ? " " : "") + orderTrim(lines[i]);
    }
    GenericTriggeredAbility * gta = dynamic_cast<GenericTriggeredAbility *>(a);
    string spec = gta ? gta->triggerSpec : "";
    string effectLine = gta ? gta->effectLine : "";
    string lowEffect = orderLower(effectLine);
    string effect;
    size_t chapterPrefix = 0; //"III - ": kept whole when the chapter text is shortened

    //A Saga's own "add a lore counter" step (each first main phase); its text is reminder text
    if (lowEffect.find("counter(0/0,1,lore)") != string::npos && orderLower(spec).find("lore") == string::npos)
        effect = "Add a lore counter";

    //Saga chapters: "counteradded(...Lore) from(this):this(counter{0/0.3.Lore}) ..."
    size_t lore = lowEffect.find(".lore}");
    if (effect.empty() && orderLower(spec).find("lore") != string::npos && lore != string::npos)
    {
        size_t dot = lowEffect.rfind('.', lore - 1);
        int chapter = dot != string::npos ? atoi(lowEffect.substr(dot + 1, lore - dot - 1).c_str()) : 0;
        if (lowEffect.find("sacrifice(this)") != string::npos || lowEffect.find("sacrifice all(this)") != string::npos)
            effect = "Sacrifice this Saga";
        else if (chapter > 0)
        {
            static const char * numerals[] = { "", "I", "II", "III", "IV", "V", "VI", "VII" };
            string chapterText = chapter <= 7 ? orderChapterText(text, chapter) : "";
            effect = string(chapter <= 7 ? numerals[chapter] : "") + (chapterText.size() ? " - " + chapterText : "");
            if (chapterText.size())
                chapterPrefix = effect.size() - chapterText.size();
        }
    }

    //The card's own words for this trigger: the "When/Whenever/At" clause it implements, from the comma on
    if (effect.empty())
    {
        //the card's name reads "it" ("When it dies, ..."): done first, as a legend's name has a comma
        string ownText = text;
        orderReplaceAll(ownText, name, "it");
        size_t shortComma = name.find(", ");
        if (shortComma != string::npos && shortComma >= 4)
            orderReplaceAll(ownText, name.substr(0, shortComma), "it");
        vector<string> keys = orderKeywords(spec, !gta && a->etbTrigger);
        vector<string> clauses;
        int best = -1, bestScore = 0;
        //the card's rules text first, then its reminder text (Afterlife's dies trigger is only there)
        for (int pass = 0; pass < 2 && best < 0; pass++)
        {
            clauses = orderTriggerClauses(ownText, pass == 1);
            for (size_t c = 0; c < clauses.size(); c++)
            {
                size_t comma = clauses[c].find(", ");
                string condition = orderLower(clauses[c].substr(0, comma));
                int score = 0;
                for (size_t k = 0; k < keys.size(); k++)
                    if (condition.find(keys[k]) != string::npos)
                        score++;
                if (score > bestScore)
                {
                    bestScore = score;
                    best = (int) c;
                }
            }
        }
        if (best < 0)
            clauses = orderTriggerClauses(ownText);
        //Several clauses fit equally (Momentum Rumbler's two attack triggers): the card's k-th such
        //trigger, in the order its lines were written, is taken to be the k-th clause
        if (best >= 0 && gta && card->getObserver() && card->getObserver()->mLayers)
        {
            vector<int> tied;
            for (size_t c = 0; c < clauses.size(); c++)
            {
                string condition = orderLower(clauses[c].substr(0, clauses[c].find(", ")));
                int score = 0;
                for (size_t k = 0; k < keys.size(); k++)
                    if (condition.find(keys[k]) != string::npos)
                        score++;
                if (score == bestScore)
                    tied.push_back((int) c);
            }
            if (tied.size() > 1)
            {
                ActionLayer * al = card->getObserver()->mLayers->actionLayer();
                size_t rank = 0;
                for (size_t i = 0; al && i < al->mObjects.size() && al->mObjects[i] != a; i++)
                {
                    GenericTriggeredAbility * other = dynamic_cast<GenericTriggeredAbility *>(al->mObjects[i]);
                    if (other && other->source == card && orderKeywords(other->triggerSpec, false) == keys)
                        rank++;
                }
                best = tied[rank < tied.size() ? rank : tied.size() - 1];
            }
        }
        //a trigger the keywords cannot place, on a card with one trigger sentence: that sentence
        if (best < 0 && clauses.size() == 1 && keys.empty())
            best = 0;
        if (best >= 0)
        {
            size_t comma = clauses[best].find(", ");
            if (comma != string::npos)
                effect = orderTrim(clauses[best].substr(comma + 2));
            //an intervening "if ..., " is checked by the game; the menu names what happens
            if (effect.compare(0, 3, "if ") == 0 && effect.find(", ") != string::npos)
                effect = orderTrim(effect.substr(effect.find(", ") + 2));
        }
    }
    if (effect.empty())
    {
        string named = orderNameFromLine(effectLine);
        if (orderReadable(named))
            effect = named;
    }
    if (effect.empty())
    {
        string menu = a->getMenuText();
        if (orderReadable(menu))
            effect = menu;
    }
    if (effect.empty())
        effect = "Triggered ability";

    //"put a +1/+1 counter on Ajani's Pridemate" -> "on it"; a legend's text uses its short name
    orderReplaceAll(effect, name, "it");
    size_t nameComma = name.find(", ");
    if (nameComma != string::npos && nameComma >= 4)
        orderReplaceAll(effect, name.substr(0, nameComma), "it");
    //older token wording, said the short way: "Put a 1/1 red Elemental creature token onto the
    //battlefield" -> "Create a 1/1 red Elemental token"
    effect = orderPutToCreate(effect);
    orderReplaceAll(effect, " creature token", " token");
    if (effect.size() && effect[effect.size() - 1] == '.')
        effect.erase(effect.size() - 1);
    if (effect.size() && effect[0] >= 'a' && effect[0] <= 'z')
        effect[0] = (char) (effect[0] - 'a' + 'A');

    if (shortForm && chapterPrefix < effect.size())
        effect = effect.substr(0, chapterPrefix) + orderShorten(effect.substr(chapterPrefix));

    //Fit the menu: cut the effect at a word, never the card name.
    //(the short form: about 44 characters, but a label only a few over is left whole rather than
    //losing its last word - "Orzhov Racketeers: That player discards a card")
    const size_t maxLabel = shortForm ? 46 : 72;
    const size_t slack = shortForm ? 6 : 0;
    size_t budget = name.size() + 2 + 16 >= maxLabel ? 16 : maxLabel - name.size() - 2;
    if (effect.size() > budget + slack)
    {
        size_t cut = effect.rfind(' ', budget - 3);
        if (cut == string::npos || cut < budget / 2)
            cut = budget - 3;
        effect = orderTrim(effect.substr(0, cut));
        while (effect.size() && (effect[effect.size() - 1] == ',' || effect[effect.size() - 1] == '.'))
            effect.erase(effect.size() - 1);
        effect += "...";
    }
    return name + ": " + effect;
}

//The intervening-if of a "this(...)" trigger effect is false: it will do nothing, so it is not offered.
static bool orderIsNoOp(MTGAbility * a)
{
    GenericTriggeredAbility * gta = dynamic_cast<GenericTriggeredAbility *>(a);
    AThis * cond = gta ? dynamic_cast<AThis *>(gta->ability) : NULL;
    return cond && !cond->conditionHolds();
}

//Steps that are not the player's to order (and do not make a menu): a Saga's lore counter is a
//turn-based action, so its step resolves first (+1); the Saga's sacrifice after its last chapter is a
//state-based action, so it stays below the chapter triggers (-1). 0: an ordinary trigger.
static int orderPin(MTGAbility * a)
{
    GenericTriggeredAbility * gta = dynamic_cast<GenericTriggeredAbility *>(a);
    if (!gta)
        return 0;
    string spec = orderLower(gta->triggerSpec);
    string effect = orderLower(gta->effectLine);
    if (effect.find("counter(0/0,1,lore)") != string::npos && spec.find("lore") == string::npos)
        return 1;
    if (spec.find("lore") != string::npos && effect.find(".lore}") != string::npos
        && (effect.find("sacrifice(this)") != string::npos || effect.find("sacrifice all(this)") != string::npos))
        return -1;
    return 0;
}

static int orderPinOf(Interruptible * item)
{
    StackAbility * sa = dynamic_cast<StackAbility *>(item);
    return sa ? orderPin(sa->ability) : 0;
}

static Player * orderController(Interruptible * item)
{
    StackAbility * sa = dynamic_cast<StackAbility *>(item);
    if (!sa || !sa->ability || !sa->ability->source)
        return NULL;
    return sa->ability->source->controller();
}

void ActionStack::finalizeTriggerBatch()
{
    vector<Interruptible *> batch;
    batch.swap(triggerBatch);
    int orderMode = effectiveTriggerOrderMode();
    if (orderMode == TRIGGER_ORDER_OFF)
        return;

    //The batch's live items and the stack stackSlots they hold (bottom first)
    vector<int> stackSlots;
    vector<Interruptible *> items;
    for (size_t i = 0; i < mObjects.size(); i++)
    {
        Interruptible * current = (Interruptible *) mObjects[i];
        if (current->state != NOT_RESOLVED || !orderController(current))
            continue;
        if (std::find(batch.begin(), batch.end(), current) == batch.end())
            continue;
        stackSlots.push_back((int) i);
        items.push_back(current);
    }
    if (items.size() < 2)
        return;

    //APNAP: the active player's triggers go on the stack first (lower), each player's in trigger order,
    //a Saga's sacrifice below its chapters and its lore step above everything of that player's
    Player * active = observer->currentPlayer;
    vector<Interruptible *> sorted;
    for (int side = 0; side < 2; side++)
        for (int pin = -1; pin <= 1; pin++)
            for (size_t i = 0; i < items.size(); i++)
                if ((orderController(items[i]) == active) == (side == 0) && orderPinOf(items[i]) == pin)
                    sorted.push_back(items[i]);
    for (size_t k = 0; k < stackSlots.size(); k++)
        mObjects[stackSlots[k]] = sorted[k];

    if (orderMode != TRIGGER_ORDER_ASK)
        return;
    //Who is asked: a person. The test suite (scripted AI players) asks its player 1 when a test opts in.
    Player * asker = NULL;
    if (triggerOrderMode == TRIGGER_ORDER_ASK)
        asker = observer->players[0];
    else
        for (size_t i = 0; i < observer->players.size() && !asker; i++)
            if (observer->players[i]->isHuman())
                asker = observer->players[i];
    if (!asker)
        return;

    orderPending.clear();
    orderFixed.clear();
    orderGroups.clear();
    orderPicks = 0;
    for (int k = (int) sorted.size() - 1; k >= 0; k--) //top of the stack resolves first
        if (orderController(sorted[k]) == asker && !orderPinOf(sorted[k]) && !orderIsNoOp(((StackAbility *) sorted[k])->ability))
            orderPending.push_back(sorted[k]);
    orderingPlayer = asker;
    if (orderNeedsMenu())
        openTriggerOrderMenu();
    else
    {
        orderPending.clear();
        orderingPlayer = NULL;
    }
}

//Two or more of the triggers left to order, and not all the same ability
bool ActionStack::orderNeedsMenu()
{
    if (orderPending.size() < 2)
        return false;
    string first = triggerOrderLabel(((StackAbility *) orderPending[0])->ability, false);
    for (size_t i = 1; i < orderPending.size(); i++)
        if (triggerOrderLabel(((StackAbility *) orderPending[i])->ability, false) != first)
            return true;
    return false;
}

//The entry as the menu draws it, cut at a word until, highlighted (the enlarged size), it ends left
//of the card preview: measured with the menu's own font, at the game's virtual screen size, which
//the window scales as a whole (John's 2000-pixel window shows the same layout as 480).
static string orderFitMenuLabel(const string& number, string label, const string& suffix)
{
    string out = number + label + suffix;
    WFont * font = WResourceManager::Instance() ? WResourceManager::Instance()->GetWFont(Fonts::MAIN_FONT) : NULL;
    if (!font)
        return out;
    const float room = SimpleMenu::itemRoomLeftOf(ActionLayer::menuPreviewLeft());
    float backup = font->GetScale();
    font->SetScale(1.2f); //SimpleButton's SCALE_SELECTED: every entry is compact, as some are 20+ long
    //a font with no glyphs loaded (the headless test build) measures nothing: leave the label whole
    float probe = font->GetStringWidth("Keep this order");
    while (probe > 0 && probe < 1000 && font->GetStringWidth(out.c_str()) > room && label.size() > 8)
    {
        string body = label;
        if (body.size() > 3 && body.compare(body.size() - 3, 3, "...") == 0)
            body.erase(body.size() - 3);
        size_t space = body.rfind(' ');
        if (space == string::npos || space < 4)
            body.erase(body.size() - 1);
        else
            body.erase(space);
        while (body.size() && string(",.:- ").find(body[body.size() - 1]) != string::npos)
            body.erase(body.size() - 1);
        label = body + "...";
        out = number + label + suffix;
    }
    font->SetScale(backup);
    return out;
}

//One entry's triggers split into real triggers (CR 603.3b: each is ordered on its own). A card the
//engine writes as several lines for one printed ability (Bitterblossom: lose life / create Faerie)
//fires all of them for one event: they are one instance and move together. The k-th time a source's
//line fired belongs to its k-th instance (two Palace Familiars, or Blood Artist seeing two deaths,
//are two). Order of first appearance, items in their pending order.
static vector< vector<Interruptible *> > orderInstances(const vector<Interruptible *>& group)
{
    vector< vector<Interruptible *> > instances;
    vector<MTGCardInstance *> sources;
    vector< vector<string> > seenLines; //per source: one entry per item already placed
    vector< vector<int> > seenInstance;
    for (size_t i = 0; i < group.size(); i++)
    {
        MTGAbility * a = ((StackAbility *) group[i])->ability;
        GenericTriggeredAbility * gta = dynamic_cast<GenericTriggeredAbility *>(a);
        std::ostringstream key;
        if (gta)
            key << gta->triggerSpec << ":" << gta->effectLine;
        else
            key << (void *) a;
        size_t s = std::find(sources.begin(), sources.end(), a->source) - sources.begin();
        if (s == sources.size())
        {
            sources.push_back(a->source);
            seenLines.push_back(vector<string>());
            seenInstance.push_back(vector<int>());
        }
        //this line's n-th firing for this source joins the source's n-th instance
        int n = 0;
        for (size_t k = 0; k < seenLines[s].size(); k++)
            if (seenLines[s][k] == key.str())
                n++;
        vector<int> mine; //this source's instances, in order of creation
        for (size_t k = 0; k < seenInstance[s].size(); k++)
            if (std::find(mine.begin(), mine.end(), seenInstance[s][k]) == mine.end())
                mine.push_back(seenInstance[s][k]);
        int target;
        if (n < (int) mine.size())
            target = mine[n];
        else
        {
            target = (int) instances.size();
            instances.push_back(vector<Interruptible *>());
        }
        instances[target].push_back(group[i]);
        seenLines[s].push_back(key.str());
        seenInstance[s].push_back(target);
    }
    return instances;
}

void ActionStack::openTriggerOrderMenu()
{
    MTGCardInstance * menuCard = ((StackAbility *) orderPending[0])->ability->source;
    orderGroups.clear();
    vector<string> labels; //long form: the same ability (copies) is one entry
    for (size_t i = 0; i < orderPending.size(); i++)
    {
        string label = triggerOrderLabel(((StackAbility *) orderPending[i])->ability, false);
        size_t g = std::find(labels.begin(), labels.end(), label) - labels.begin();
        if (g == labels.size())
        {
            labels.push_back(label);
            orderGroups.push_back(vector<Interruptible *>());
        }
        orderGroups[g].push_back(orderPending[i]);
    }
    //the short form, unless two different entries would read the same: those keep the long form
    vector<string> shown;
    for (size_t g = 0; g < orderGroups.size(); g++)
        shown.push_back(triggerOrderLabel(((StackAbility *) orderGroups[g][0])->ability, true));
    vector<bool> clash(shown.size(), false);
    for (size_t g = 0; g < shown.size(); g++)
        for (size_t h = g + 1; h < shown.size(); h++)
            if (shown[g] == shown[h])
                clash[g] = clash[h] = true;
    vector<MTGAbility *> entries;
    entries.push_back(NEW ATriggerOrderEntry(observer, menuCard, "Keep this order", NULL));
    entries.push_back(NEW ATriggerOrderEntry(observer, menuCard, "Look at the board (Next to come back)", NULL));
    for (size_t g = 0; g < orderGroups.size(); g++)
    {
        MTGAbility * a = ((StackAbility *) orderGroups[g][0])->ability;
        std::ostringstream number, suffix;
        number << (orderPicks + g + 1) << ". ";
        size_t times = orderInstances(orderGroups[g]).size(); //real triggers, not engine lines
        if (times > 1)
            suffix << " (x" << times << ")";
        string label = orderFitMenuLabel(number.str(), clash[g] ? labels[g] : shown[g], suffix.str());
        entries.push_back(NEW ATriggerOrderEntry(observer, menuCard, label, a->source));
    }
    ATriggerOrderMenu * menu = NEW ATriggerOrderMenu(observer, observer->mLayers->actionLayer()->getMaxId(), menuCard, entries);
    menu->addToGame();
    orderMenu = menu;
    if (!orderingTriggers)
        orderPreviousInterrupter = observer->isInterrupting;
    orderingTriggers = true;
    //the menu is the asking player's to answer: the other player (an AI) must not act meanwhile
    observer->isInterrupting = orderingPlayer;
    std::ostringstream trace;
    for (size_t i = 0; i < entries.size(); i++)
        trace << (i ? " | " : "") << entries[i]->getMenuText();
    DebugTrace("TRIGGER ORDER menu: " << trace.str());
}

void ActionStack::triggerOrderPicked(int choice)
{
    if (!orderingTriggers)
        return;
    if (choice == 1)
    {
        //"Look at the board": the menu goes away and the stack stays paused until Next
        orderBrowsing = true;
        return;
    }
    int index = choice - 2;
    if (choice <= 0 || index >= (int) orderGroups.size())
    {
        finishTriggerOrder(); //"Keep this order"
        return;
    }
    //one real trigger resolves first: copies stay in the menu, so others can go between them
    vector< vector<Interruptible *> > instances = orderInstances(orderGroups[index]);
    vector<Interruptible *> picked = instances.size() ? instances[0] : vector<Interruptible *>();
    for (size_t i = 0; i < picked.size(); i++)
    {
        Interruptible * item = picked[i];
        vector<Interruptible *>::iterator it = std::find(orderPending.begin(), orderPending.end(), item);
        if (it == orderPending.end())
            continue; //gone from the stack meanwhile
        orderFixed.push_back(item);
        orderPending.erase(it);
    }
    orderPicks++;
    if (orderNeedsMenu())
        openTriggerOrderMenu();
    else
        finishTriggerOrder();
}

void ActionStack::finishTriggerOrder()
{
    vector<Interruptible *> order = orderFixed; //first to resolve first
    order.insert(order.end(), orderPending.begin(), orderPending.end());
    //The stackSlots these items hold now, bottom first; the top one gets the first to resolve
    vector<int> stackSlots;
    vector<Interruptible *> present;
    for (size_t i = 0; i < mObjects.size(); i++)
        if (std::find(order.begin(), order.end(), (Interruptible *) mObjects[i]) != order.end())
            stackSlots.push_back((int) i);
    for (size_t i = 0; i < order.size(); i++)
        for (size_t j = 0; j < mObjects.size(); j++)
            if (mObjects[j] == order[i])
            {
                present.push_back(order[i]);
                break;
            }
    for (size_t j = 0; j < present.size() && j < stackSlots.size(); j++)
        mObjects[stackSlots[stackSlots.size() - 1 - j]] = present[j];
    orderPending.clear();
    orderFixed.clear();
    orderGroups.clear();
    orderPicks = 0;
    orderingTriggers = false;
    orderBrowsing = false;
    orderReopen = false;
    orderMenu = NULL;
    if (observer->isInterrupting == orderingPlayer)
        observer->isInterrupting = orderPreviousInterrupter;
    orderingPlayer = NULL;
    orderPreviousInterrupter = NULL;
}

void ActionStack::stopBrowsingTriggerOrder()
{
    if (!isBrowsingTriggerOrder())
        return;
    orderBrowsing = false;
    orderReopen = true;
}
