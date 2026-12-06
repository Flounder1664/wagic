/* Graphical representation of a Card Instance, used in game */

#ifndef _CARD_GUI_H_
#define _CARD_GUI_H_

#include <hge/hgeparticle.h>
#include <JGui.h>
#include "Pos.h"
#include "PlayGuiObject.h"
#include "WResource_Fwd.h"

class MTGCard;
class MTGCardInstance;
class PlayGuiObject;

// In-memory mirror of User/card_grades.tsv — human verification mapped onto
// Wagic's grade vocabulary (Supported/Borderline/Crappy = Constants::GRADE_*).
// Keyed by card name, one entry per card (deduped, rewritten on update so the
// file can't grow unbounded). reload() at duel start; set() by the V/P/T
// hotkeys; read by CardView to colour the badge.
namespace CardStatusStore
{
    static const int UNTESTED = -1;              // no entry for this card
    const char* gradeName(int grade);
    void reload();
    int  get(const string& name);                // a Constants::GRADE_* value, or UNTESTED
    void set(const string& name, int grade);     // GRADE_* ; persists (dedup rewrite)
}

namespace DrawMode
{
    enum
    {
        kNormal  = 0,
        kText,
        kHidden
    };
    const int kNumDrawModes = 3;
}

struct CardGui: public PlayGuiObject
{
protected:

    static map<string, string>counterGraphics;
    static map<string, string>keywordGraphics;

    /*
    ** Tries to render the Big version of a card picture, backups to text version in case of failure
    */
    static void RenderBig(MTGCard * card, const Pos& pos, bool thumb = false, bool noborder = false, bool gdv = false);

    static void RenderCountersBig(MTGCard * card, const Pos& pos, int drawMode = DrawMode::kNormal);
    // #31: overlay small icons/badges for the keyword abilities a card currently has
    // (including granted ones). Shown on the big preview only, to avoid board clutter.
    static void RenderAbilityIconsBig(MTGCard * card, const Pos& pos);
    //what a mutated or augmented creature is made of, listed across the bottom of the big card
    static void RenderComponentsBig(MTGCard * card, const Pos& pos);
    static vector<string> componentLines(MTGCardInstance * card);
    static void AlternateRender(MTGCard * card, const Pos& pos);
    static void TinyCropRender(MTGCard * card, const Pos& pos, JQuad * quad);
    static string FormattedData (string data, string replace, string value);
    static bool FilterCard (MTGCard * card,string filter);

public:
    //Unstable augment: a combined creature is drawn wider than one card (the augment card whole
    //plus the host's right part). The extra width, as a fraction of one card's width; 0 otherwise.
    static float AugmentExtraWidth(MTGCardInstance * card);
    static const float Width;
    static const float Height;
    static const float BigWidth;
    static const float BigHeight;

    PIXEL_TYPE mMask;

    MTGCardInstance* card;
    CardGui(MTGCardInstance* card, float x, float y);
    CardGui(MTGCardInstance* card, const Pos& ref);
    virtual void Render();
    virtual void Update(float dt);

    void DrawCard(const Pos& inPosition, int inMode = DrawMode::kNormal, bool thumb = false, bool noborder = false, bool gdv = false);
    static void DrawCard(MTGCard* inCard, const Pos& inPosition, int inMode = DrawMode::kNormal, bool thumb = false, bool noborder = false, bool gdv = false);

    static JQuadPtr AlternateThumbQuad(MTGCard * card);
    virtual ostream& toString(ostream&) const;
};

class CardView: public CardGui
{
public:

    typedef enum
    {
        nullZone, handZone, playZone
    } SelectorZone;

    const SelectorZone owner;

    MTGCardInstance* getCard(); // remove this when possible
    CardView(const SelectorZone, MTGCardInstance* card, float x, float y);
    CardView(const SelectorZone, MTGCardInstance* card, const Pos& ref);
    virtual ~CardView();

    void Render();   // CardGui::Render() + verification status badge (defined in CardGui.cpp)

    void Render(JQuad* q)
    {
        Pos::Render(q);
    }
    
    virtual ostream& toString(ostream&) const;

    float GetCenterX();
    float GetCenterY();
};

class TransientCardView: public CardGui
{
public:
    TransientCardView(MTGCardInstance* card, float x, float y);
    TransientCardView(MTGCardInstance* card, const Pos& ref);
};


class SimpleCardEffect 
{
public:
    virtual void doEffect(Pos * card) = 0;
    virtual void undoEffect(Pos * card) = 0;
    virtual ~SimpleCardEffect(){};
};

class SimpleCardEffectRotate:public SimpleCardEffect 
{
protected:
    float mRotation;
public:
    SimpleCardEffectRotate(float rotation);
    void doEffect(Pos * card);
    void undoEffect(Pos * card);
};

class SimpleCardEffectMask:public SimpleCardEffect 
{
protected:
    PIXEL_TYPE mMask;
public:
    SimpleCardEffectMask(PIXEL_TYPE mask);
    void doEffect(Pos * card);
    void undoEffect(Pos * card);
};


#endif
