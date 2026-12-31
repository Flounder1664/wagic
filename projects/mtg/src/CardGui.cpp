/*
* CardGui.cpp
* This class is in charge of rendering Cards on the screen
*/

#include "PrecompiledHeader.h"

#include "JGE.h"
#include "CardGui.h"
#include "ManaCostHybrid.h"
#include "ExtraCost.h"
#include "Subtypes.h"
#include "Translate.h"
#include "MTGDefinitions.h"
#include "GameObserver.h"
#include <Vector2D.h>
#include "Counters.h"
#include "ModRules.h"
#include "CardDescriptor.h"
#include "GameApp.h"
#include "GameOptions.h"
#include <map>
#include <sstream>
#include <ctime>

namespace CardStatusStore
{
    struct Entry { int grade; string date; };
    static std::map<string, Entry> sGrades;   // one entry per card name (deduped)
    static bool sLoaded = false;

    const char* gradeName(int g)
    {
        switch (g)
        {
        case Constants::GRADE_SUPPORTED:   return "Supported";
        case Constants::GRADE_BORDERLINE:  return "Borderline";
        case Constants::GRADE_UNOFFICIAL:  return "Unofficial";
        case Constants::GRADE_CRAPPY:      return "Crappy";
        case Constants::GRADE_UNSUPPORTED: return "Unsupported";
        case Constants::GRADE_DANGEROUS:   return "Dangerous";
        }
        return "Supported";
    }
    static int gradeFromName(const string& s)
    {
        if (s == "Borderline")  return Constants::GRADE_BORDERLINE;
        if (s == "Unofficial")  return Constants::GRADE_UNOFFICIAL;
        if (s == "Crappy")      return Constants::GRADE_CRAPPY;
        if (s == "Unsupported") return Constants::GRADE_UNSUPPORTED;
        if (s == "Dangerous")   return Constants::GRADE_DANGEROUS;
        return Constants::GRADE_SUPPORTED;
    }

    // Rewrite the whole (deduped) file so it stays one row per card and never
    // grows unbounded — writes happen only on a keypress, so cost is trivial.
    static void rewrite()
    {
        std::ofstream f;
        if (!JFileSystem::GetInstance()->openForWrite(f, "card_grades.tsv", ios_base::out))
            return;
        f << "name\tgrade\tdate\n";
        for (std::map<string, Entry>::iterator it = sGrades.begin(); it != sGrades.end(); ++it)
            f << it->first << '\t' << gradeName(it->second.grade) << '\t' << it->second.date << '\n';
        f.close();
    }

    void reload()
    {
        sGrades.clear();
        sLoaded = true;
        string contents;
        if (!JFileSystem::GetInstance()->readIntoString("card_grades.tsv", contents))
            return;
        std::stringstream stream(contents);
        string line;
        std::getline(stream, line);                 // header
        while (std::getline(stream, line))
        {
            size_t t1 = line.find('\t');            // name \t grade \t date
            if (t1 == string::npos) continue;
            size_t t2 = line.find('\t', t1 + 1);
            string name = line.substr(0, t1);
            string grade = line.substr(t1 + 1, t2 == string::npos ? string::npos : t2 - t1 - 1);
            if (name.empty()) continue;
            Entry e;
            e.grade = gradeFromName(grade);
            e.date = (t2 == string::npos) ? "" : line.substr(t2 + 1);
            sGrades[name] = e;
        }
    }

    int get(const string& name)
    {
        if (!sLoaded) reload();
        std::map<string, Entry>::iterator it = sGrades.find(name);
        return it == sGrades.end() ? UNTESTED : it->second.grade;
    }

    void set(const string& name, int grade)
    {
        if (!sLoaded) reload();
        char date[16];
        time_t now = time(NULL);
        strftime(date, sizeof date, "%Y-%m-%d", localtime(&now));
        Entry e; e.grade = grade; e.date = date;
        sGrades[name] = e;                          // dedup: update in place
        rewrite();
    }
}

const float CardGui::Width = 28.0;
const float CardGui::Height = 40.0;
const float CardGui::BigWidth = 200.0;
const float CardGui::BigHeight = 285.0;

const float kWidthScaleFactor = 0.8f;

map<string, string> CardGui::counterGraphics;
map<string, string> CardGui::keywordGraphics;

namespace
{
    inline float SineHelperFunction(const float& value)
    {
        return sinf(2 * M_PI * (value) / 256.0f);
    }

    inline float CosineHelperFunction(const float& value)
    {
        return cosf(2 * M_PI * (value - 35) / 256.0f);
    }

    // Safely fetch a mana-icon quad. Returns NULL (not UB) if idx is
    // negative or past the end of manaIcons. Belt-and-braces guard:
    // a bad index here used to read out of the vector's heap buffer
    // and the resulting MTE-tagged pointer would crash RenderQuad on
    // Android 13. RenderQuad already null-checks, so a NULL from here
    // skips the draw safely. The real fix lives in ManaCost.cpp; this
    // just stops any future regression from being a crash.
    inline JQuad* SafeManaIcon(int idx)
    {
        if (idx < 0) return NULL;
        if ((size_t) idx >= manaIcons.size()) return NULL;
        return manaIcons[idx].get();
    }

    // Morph, megamorph, disguise, manifest and manifest dread all end up isMorphed; a copy of a
    // face-down creature is renamed "Morph" without the flag.
    inline bool FaceDown(MTGCardInstance* card)
    {
        return card && card->faceDownKind().size();
    }

    // You may look at your own face-down permanents and spells (CR 708.5), so the zoomed view
    // shows their real card to a human controller. Never to anyone else.
    inline bool CanPeekFaceDown(MTGCardInstance* card)
    {
        return card && card->controller() && card->controller()->isHuman();
    }

    // The face-down card image: morph.jpg is full size (672x936, like card art), morph_thumb.jpg
    // the 120x172 thumbnail; manifest.jpg / manifest_thumb.jpg are the same pair for cards put
    // face down by manifest or manifest dread, and disguise.jpg for disguise (see
    // MTGCardInstance::faceDownKind); cloak uses the disguise pair, and a card exiled face down
    // (hideaway) the plain card back, back.jpg / back_thumb.jpg. All resolve through graphicsFile, so a theme can override
    // them. Falls back from thumb to full, and to morph, if a file is missing.
    inline JQuadPtr FaceDownQuad(WResourceManager* resources, MTGCardInstance* card, bool full)
    {
        if (!resources) return JQuadPtr();
        string base = card->faceDownKind();
        if (base.empty())
            base = "morph";
        //a cloaked card is A Mysterious Creature, the same face-down card as disguise
        if (base == "cloak")
            base = "disguise";
        JQuadPtr q;
        if (!full)
            q = resources->RetrieveTempQuad(base + "_thumb.jpg");
        if (!q.get() || !q->mTex)
            q = resources->RetrieveTempQuad(base + ".jpg");
        if ((!q.get() || !q->mTex) && base != "morph")
            q = resources->RetrieveTempQuad("morph.jpg");
        if (q.get() && q->mTex)
        {
            q->SetHotSpot(static_cast<float> (q->mTex->mWidth / 2), static_cast<float> (q->mTex->mHeight / 2));
            q->SetColor(ARGB(255,255,255,255));
        }
        return q;
    }

}

CardGui::CardGui(MTGCardInstance* card, float x, float y)
    : PlayGuiObject(Height, x, y, 0, false), card(card)
{
}
CardGui::CardGui(MTGCardInstance* card, const Pos& ref)
    : PlayGuiObject(Height, ref, 0, false), card(card)
{
}

float CardView::GetCenterX()
{
    bool largeCard = mHeight == BigHeight;

    float centerX = x + (largeCard ? BigWidth : Width) * 0.5f * zoom;
    return centerX;
}

float CardView::GetCenterY()
{
    bool largeCard = mHeight == BigHeight;

    float centerY = y + (largeCard ? BigHeight : Height) * 0.5f * zoom;
    return centerY;
}


CardView::CardView(const SelectorZone owner, MTGCardInstance* card, float x, float y)
    : CardGui(card, x, y), owner(owner)
{
    const Pos* ref = card->view;
    while (card)
    {
        if (ref == card->view)
            card->view = this;
        card = card->next;
    }
}

CardView::CardView(const SelectorZone owner, MTGCardInstance* card, const Pos& ref)
    : CardGui(card, ref), owner(owner)
{
    const Pos* r = card->view;
    while (card)
    {
        if (r == card->view)
            card->view = this;
        card = card->next;
    }
}

CardView::~CardView()
{
    if (card)
    {
        const Pos* r = this;
        while (card)
        {
            if (r == card->view)
                card->view = NULL;
            card = card->next;
        }
    }
}

// Draw the base card, then a small verification-status badge in the top-left
// corner when the "Card status badges" option is on (1=untested only, 2=all).
static PIXEL_TYPE gradeColor(int g)
{
    if (g <= Constants::GRADE_SUPPORTED)  return ARGB(255, 90, 220, 90);   // green
    if (g <= Constants::GRADE_UNOFFICIAL) return ARGB(255, 255, 170, 40);  // amber
    return ARGB(255, 255, 80, 80);                                         // red (crappy+)
}

static void drawBadge(JRenderer* r, float x, float y, float s, PIXEL_TYPE col)
{
    r->FillRect(x, y, s, s, ARGB(255, 0, 0, 0));                 // outline
    r->FillRect(x + 0.5f, y + 0.5f, s - 1.0f, s - 1.0f, col);
}

// Draw the card, then verification badges when the "Card status badges" option
// is on. The card's persisted grade (from the primitive) is the top-left badge;
// a pending flag from card_grades.tsv (a proposed change, not yet reviewed) is a
// second top-right badge. Mode 1 = flagged cards only; mode 2 = all cards.
void CardView::Render()
{
    CardGui::Render();

    int mode = options[Options::CARDSTATUS_BADGES].number;
    if (!mode || !card)
        return;

    int flag = CardStatusStore::get(card->getName());   // proposed grade, or UNTESTED
    JRenderer * r = JRenderer::GetInstance();
    float s = 6.0f * actZ;

    if (mode == OptionCardBadges::FLAGGED_ONLY)
    {
        if (flag != CardStatusStore::UNTESTED)
            drawBadge(r, actX + 1.0f, actY + 1.0f, s, gradeColor(flag));
        return;
    }

    // mode == ALL: show the grade badge only when worse than supported (keep
    // green cards clean); a pending flag overlaps the badge's bottom-right, or
    // stands alone when the (green) base badge is hidden.
    int baseGrade = (card->model && card->model->data) ? card->model->data->grade
                                                       : Constants::GRADE_SUPPORTED;
    float bx = actX + 1.0f, by = actY + 1.0f;
    bool showBase = baseGrade > Constants::GRADE_SUPPORTED;
    bool showFlag = flag != CardStatusStore::UNTESTED && flag != baseGrade;

    if (showBase)
        drawBadge(r, bx, by, s, gradeColor(baseGrade));
    if (showFlag)
    {
        if (showBase)
        {
            float fs = s * 0.6f;   // small overlay on the badge's bottom-right quarter
            drawBadge(r, bx + s - fs, by + s - fs, fs, gradeColor(flag));
        }
        else
            drawBadge(r, bx, by, s, gradeColor(flag)); // green base hidden: flag is the badge
    }
}

//Unstable augment. A combined creature is drawn the way the two cards sit on the table: the
//augment card whole, its right edge on the host's seam, and the host from that seam rightwards
//(its right part, with the host's power/toughness box). The augment card covers the host's left part.
//Host frames put the seam at the same place on every card: 250 of 646 pixels on Ordinary Pony.
static const float kAugmentHostSeam = 0.387f;

//the augment card combined with this creature, or NULL
static MTGCardInstance * augmentOn(MTGCardInstance * card)
{
    if (!card || !card->getObserver() || !card->getObserver()->isInPlay(card))
        return NULL;
    if (card->mutation && card->hasType("mutated"))
        return NULL; //a component itself, not the combined creature
    MTGCardInstance * aug = NULL;
    for (size_t i = 0; i < card->childrenCards.size(); ++i)
    {
        MTGCardInstance * c = card->childrenCards[i];
        if (!c || !c->mutation || !c->has(Constants::AUGMENT) || !c->hasType("mutated"))
            continue;
        for (size_t j = 0; j < c->parentCards.size(); ++j)
            if (c->parentCards[j] == card)
                aug = c;
    }
    return aug;
}

//width of the host + augment picture, in host card widths
static float augmentWidthFactor(JQuad * hostQ, JQuad * augQ)
{
    float augW = augQ->mWidth * hostQ->mHeight / augQ->mHeight;
    return (augW + hostQ->mWidth * (1.f - kAugmentHostSeam)) / hostQ->mWidth;
}

//Draws the combined picture centred on (x, y), turned by angle, at the host picture's scale.
static void renderAugmentPair(JQuad * hostQ, JQuad * augQ, float x, float y, float angle, float scale, PIXEL_TYPE color)
{
    JRenderer * renderer = JRenderer::GetInstance();
    const float augScale = scale * hostQ->mHeight / augQ->mHeight;
    const float augW = augScale * augQ->mWidth;
    const float hostRightW = scale * hostQ->mWidth * (1.f - kAugmentHostSeam);
    const float total = augW + hostRightW;
    const float dxAug = -total / 2 + augW / 2;
    const float dxHost = total / 2 - hostRightW / 2;
    //RenderQuad turns clockwise on screen: an offset along the card's width moves by (cos, sin)
    const float c = cosf(angle), s = sinf(angle);
    JQuad hostRight(hostQ->mTex, hostQ->mX + hostQ->mWidth * kAugmentHostSeam, hostQ->mY,
                    hostQ->mWidth * (1.f - kAugmentHostSeam), hostQ->mHeight);
    hostRight.SetHotSpot(hostRight.mWidth / 2, hostRight.mHeight / 2);
    hostRight.SetColor(color);
    renderer->RenderQuad(&hostRight, x + dxHost * c, y + dxHost * s, angle, scale, scale);
    augQ->SetColor(color);
    renderer->RenderQuad(augQ, x + dxAug * c, y + dxAug * s, angle, augScale, augScale);
}

float CardGui::AugmentExtraWidth(MTGCardInstance * card)
{
    //the augment card is a whole card, so the host's right part is what is added
    return augmentOn(card) ? 1.f - kAugmentHostSeam : 0.f;
}

void CardGui::Update(float dt)
{
    PlayGuiObject::Update(dt);
}

void CardGui::DrawCard(const Pos& inPosition, int inMode, bool thumb, bool noborder, bool gdv)
{
    DrawCard(card, inPosition, inMode, thumb, noborder, gdv);
}

void CardGui::DrawCard(MTGCard* inCard, const Pos& inPosition, int inMode, bool thumb, bool noborder, bool gdv)
{
    switch (inMode)
    {
    case DrawMode::kNormal:
        RenderBig(inCard, inPosition, thumb, noborder, gdv);
        break;
    case DrawMode::kText:
        AlternateRender(inCard, inPosition);
        break;
    default:
        break;
    }
}

void CardGui::Render()
{
    //An empty slot in a card display has no card - CardView::Render already guards for it
    //a few lines below, but this dereference ran first. A reveal display with fewer cards
    //than slots (MTGRevealingCards::Render -> CardDisplay::Render) walked straight into it.
    if (!card)
        return;
    GameObserver * game = card->getObserver();
    //The console/TESTSUITE build has no resource manager at all, so this dereferenced NULL and
    //segfaulted: any card that renders a card display - a reveal window above all - killed the
    //test run before it could resolve (measured 2026-09-12, stack via gdb). Nothing to draw
    //without fonts, so leave quietly instead.
    //getResourceManager() never returns NULL now, so this is the plain original line again.
    //The font itself IS NULL in the console/TESTSUITE build, which has no fonts to draw with:
    //bail there rather than crash. (John's blank second duel came from bailing too eagerly.)
    WResourceManager * resources = game ? game->getResourceManager() : WResourceManager::Instance();
    WFont * mFont = resources ? resources->GetWFont(Fonts::MAIN_FONT) : NULL;
    if (!mFont)
        return;
    JRenderer * renderer = JRenderer::GetInstance();
    TargetChooser * tc = NULL;

    if (game)
        tc = game->getCurrentTargetChooser();

    bool alternate = true;
    // #32: the thumbnail texture is only ~120x172, so it looks blurry once a card is
    // drawn magnified (focus zoom 1.4x, combat/damage zoom 2.2x). Above ~1.2x draw
    // scale, pull the full-resolution card image instead. Only the one or two focused
    // cards ever hit this, and their full image is usually already resident because the
    // preview panel is showing it, so the extra cache pressure is negligible.
    int cardStyle = (actZ > 1.2f) ? RETRIEVE_NORMAL : CACHE_THUMB;
    JQuadPtr quad = game? game->getResourceManager()->RetrieveCard(card, cardStyle):WResourceManager::Instance()->RetrieveCard(card, cardStyle);
    if(card && !card->isToken && card->name != card->model->data->name)
    {
        MTGCard * fcard = MTGCollection()->getCardByName(card->name);
        quad = game->getResourceManager()->RetrieveCard(fcard, cardStyle);
    }
    if (game && card->hasCopiedToken && !quad.get())
    {
        MTGCard * tcard = MTGCollection()->getCardById(abs(card->copiedID));
        quad = game->getResourceManager()->RetrieveCardToken(tcard, cardStyle, 1, abs(card->copiedID));
    }
    //Face-down cards (morph, disguise, manifest, manifest dread) are renamed "Morph",
    //which matches no card, so the lookup above came back empty and the card fell through to
    //the plain text render: the morph.jpg overlay below never drew. Use the face-down image
    //as the card's own picture instead, at the same thumb/full split as real card art.
    if (FaceDown(card))
    {
        JQuadPtr fd = FaceDownQuad(resources, card, actZ > 1.2f);
        if (fd.get())
            quad = fd;
    }
    //augmented: the joined name matches no card, so take the host's own picture (by id) and the augment's
    JQuadPtr augQuad;
    if (MTGCardInstance * aug = augmentOn(card))
    {
        JQuadPtr hostQ = resources->RetrieveCard(card, cardStyle);
        JQuadPtr augQ = resources->RetrieveCard(aug, cardStyle);
        if (hostQ.get() && augQ.get() && hostQ->mHeight >= hostQ->mWidth && augQ->mHeight >= augQ->mWidth)
        {
            quad = hostQ;
            augQuad = augQ;
        }
        else if (hostQ.get())
            quad = hostQ;
    }
    if (quad.get())
        alternate = false;
    else
        quad = AlternateThumbQuad(card);

    float cardScale = quad ? 38 / quad->mHeight : 1;
    //I want the below for melded cards but I dont know how to adjust everything else
    //to look neat and clean. leaving this here incase someone else wants to pretty up the p/t box
    //and line up the position.
   /* if (card->MeldedFrom.size())
        cardScale = cardScale + (10 / quad->mHeight);*/
    float scale = actZ * cardScale;

    JQuadPtr shadow;
    if (actZ > 1)
    {
        shadow = game? game->getResourceManager()->GetQuad("shadow"):WResourceManager::Instance()->GetQuad("shadow");
        if (shadow) 
        {
            shadow->SetColor(ARGB(static_cast<unsigned char>(actA)/2,255,255,255));
            renderer->RenderQuad(shadow.get(), actX + (actZ - 1) * 15, actY + (actZ - 1) * 15, actT, 28 * actZ / 16, 40 * actZ / 16);
        }
    }

    JQuadPtr extracostshadow;
    if (card->isExtraCostTarget)
    {
        extracostshadow = card->getObserver()->getResourceManager()->GetQuad("extracostshadow");
        if (extracostshadow) 
        {
            extracostshadow->SetColor(ARGB(static_cast<unsigned char>(actA)/2,100,0,0));
            renderer->RenderQuad(extracostshadow.get(), actX + (actZ - 1) * 15, actY + (actZ - 1) * 15, actT, 28 * actZ / 16, 40 * actZ / 16);
        }
    }

    if(game && game->connectRule)
    {
        // Am I a parent of a selected card, or am I a parent and myself being selected?
        bool isActiveConnectedParent = mHasFocus && card->childrenCards.size();
        if (!isActiveConnectedParent)
        {
            for (size_t i = 0; i < card->childrenCards.size(); ++i)
            {
                MTGCardInstance * child = card->childrenCards[i];
                if (CardView* cv = dynamic_cast<CardView*>(child->view.get()))
                {
                    if (cv->mHasFocus)
                    {
                        isActiveConnectedParent = true;
                        break;
                    }
                }
            }
        }
        if (isActiveConnectedParent)
        {
            JQuadPtr white = card->getObserver()->getResourceManager()->GetQuad("white");
            if(white)
            {
                white->SetColor(ARGB(255,230,50,50));
                renderer->RenderQuad(white.get(), actX, actY, actT, 30 * actZ / 16, 42 * actZ / 16);
            }
        }

        // Am I a child of a selected card, or am I a child and myself being selected?
        bool isActiveConnectedChild = mHasFocus && card->parentCards.size();
        if (!isActiveConnectedChild)
        {
            for (size_t i = 0; i < card->parentCards.size(); ++i)
            {
                MTGCardInstance * parent = card->parentCards[i];
                if (CardView* cv = dynamic_cast<CardView*>(parent->view.get()))
                {
                    if (cv->mHasFocus)
                    {
                        isActiveConnectedChild = true;
                        break;
                    }
                }
            }
        }
        if (isActiveConnectedChild)
        {
            JQuadPtr white = card->getObserver()->getResourceManager()->GetQuad("white");
            if(white)
            {
                white->SetColor(ARGB(255,0,0,255));
                renderer->RenderQuad(white.get(), actX, actY, actT, 30 * actZ / 16, 42 * actZ / 16);
            }
        }
    }
    if (quad)
    {
        quad->SetColor(ARGB(static_cast<unsigned char>(actA),255,255,255));
        //fake border...
        JQuadPtr fakeborder;
        JQuadPtr highlightborder;
        fakeborder = game? game->getResourceManager()->GetQuad("white"):WResourceManager::Instance()->GetQuad("white");
        highlightborder = fakeborder;
        if(fakeborder)
        {
            if(game)
            {
                if(card->has(Constants::PAYZERO) ||
                    ((card->has(Constants::CANPLAYFROMGRAVEYARD) || card->has(Constants::TEMPFLASHBACK) || card->getManaCost()->getFlashback() || card->getManaCost()->getRetrace()) && game->isInGrave(card)) ||
                    (((card->has(Constants::FORETELL) && card->foretellTurn > -1 && game->turn > card->foretellTurn) || card->has(Constants::CANPLAYFROMEXILE)) && game->isInExile(card)))
                    fakeborder->SetColor(ARGB((int)(actA),7,235,7)); //green border
                else if(card->isCommander)
                    fakeborder->SetColor(ARGB((int)(actA),255,255,255)); //white border for commanders
                else
                    fakeborder->SetColor(ARGB((int)(actA),15,15,15));
            }
            else
                fakeborder->SetColor(ARGB((int)(actA),15,15,15));

            renderer->RenderQuad(fakeborder.get(), actX, actY, actT, (29 * actZ + 1) / 16, 42 * actZ / 16);
        }
        //draw border for highlighting
        if (game)
        {
            if (card && card->forcedBorderA && highlightborder)
            {
                highlightborder->SetColor(ARGB(95,255,0,0));
                renderer->RenderQuad(highlightborder.get(), actX, actY, actT, (30 * actZ + 1) / 16, 43 * actZ / 16);
            }
            if (card && card->forcedBorderB && highlightborder)
            {
                highlightborder->SetColor(ARGB(95,0,245,0));
                renderer->RenderQuad(highlightborder.get(), actX, actY, actT, (30 * actZ + 1) / 16, 43 * actZ / 16);
            }
            if(card->myPair && card->myPair->isInPlay(game) && highlightborder)
            {
                if(mHasFocus)
                {
                    highlightborder->SetColor(ARGB(200,7,98,248));
                    renderer->RenderQuad(highlightborder.get(), actX, actY, actT, (30 * actZ + 1) / 16, 43 * actZ / 16);
                }
                if(CardView* cv = dynamic_cast<CardView*>(card->myPair->view.get()))
                {
                    if(cv->mHasFocus)
                    {
                        highlightborder->SetColor(ARGB(200,57,28,248));
                        renderer->RenderQuad(highlightborder.get(), actX, actY, actT, (30 * actZ + 1) / 16, 43 * actZ / 16);
                    }
                }
            }
            if(card->shackled && card->shackled->isInPlay(game) && highlightborder)
            {
                if(mHasFocus)
                {
                    if(card->has(Constants::SHACKLER))
                        highlightborder->SetColor(ARGB(200,7,98,248));
                    else
                        highlightborder->SetColor(ARGB(200,57,28,248));

                    renderer->RenderQuad(highlightborder.get(), actX, actY, actT, (30 * actZ + 1) / 16, 43 * actZ / 16);
                }
                if(CardView* cv = dynamic_cast<CardView*>(card->shackled->view.get()))
                {
                    if(cv->mHasFocus)
                    {
                        if(!card->shackled->has(Constants::SHACKLER))
                            highlightborder->SetColor(ARGB(200,7,98,248));
                        else
                            highlightborder->SetColor(ARGB(200,57,28,248));

                        renderer->RenderQuad(highlightborder.get(), actX, actY, actT, (30 * actZ + 1) / 16, 43 * actZ / 16);
                    }
                }
            }
        }
        //draw the card image
        if (augQuad.get())
            renderAugmentPair(quad.get(), augQuad.get(), actX, actY, actT, scale, ARGB(static_cast<unsigned char>(actA),255,255,255));
        else
            renderer->RenderQuad(quad.get(), actX, actY, actT, scale, scale);
    }

    if (alternate)
    {
        mFont->SetColor(ARGB(static_cast<unsigned char>(actA), 0, 0, 0));
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE * 0.5f * actZ);
        mFont->DrawString(_(card->getName()), actX - actZ * Width / 2 + 1, actY - actZ * Height / 2 + 1);
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);

        JQuadPtr icon;
        if (card->hasSubtype("plains"))
            icon = game?game->getResourceManager()->GetQuad("c_white"):WResourceManager::Instance()->GetQuad("c_white");
        else if (card->hasSubtype("swamp"))
            icon = game?game->getResourceManager()->GetQuad("c_black"):WResourceManager::Instance()->GetQuad("c_black");
        else if (card->hasSubtype("forest"))
            icon = game?game->getResourceManager()->GetQuad("c_green"):WResourceManager::Instance()->GetQuad("c_green");
        else if (card->hasSubtype("mountain"))
            icon = game?game->getResourceManager()->GetQuad("c_red"):WResourceManager::Instance()->GetQuad("c_red");
        else if (card->hasSubtype("island"))
            icon = game?game->getResourceManager()->GetQuad("c_blue"):WResourceManager::Instance()->GetQuad("c_blue");
        if (icon.get())
        {
            icon->SetColor(ARGB(static_cast<unsigned char>(actA),255,255,255));
            renderer->RenderQuad(icon.get(), actX, actY, actT);
            icon->SetColor(ARGB(255,255,255,255)); //Putting color back as this quad is shared
        }

    }
    //draw line
    if (game)
    {
        //choose attacker mask (first what is quick to know: hasPossibleAttackers looks at all the cards, and this is done for each card)
        if(game->getCurrentGamePhase() > MTG_PHASE_FIRSTMAIN && game->getCurrentGamePhase() < MTG_PHASE_SECONDMAIN
            && card->controller() == game->currentPlayer && card->controller()->isHuman() && game->currentPlayer->hasPossibleAttackers())
        {
            if(card->isInPlay(game) && card->isCreature() 
                && ((!card->canAttack() || (card->attackCost > 0)) && (!card->canAttack(true) || (card->attackPlaneswalkerCost > 0)))
                && !card->isPhased && !card->didattacked )
            {
                if(game->getCurrentGamePhase() > MTG_PHASE_FIRSTMAIN 
                    && game->getCurrentGamePhase() < MTG_PHASE_SECONDMAIN 
                    && card->controller() == game->currentPlayer )
                {
                    JQuadPtr ssMask = card->getObserver()->getResourceManager()->GetQuad("white");
                    if(card->controller()->isHuman() && ssMask)
                    {
                        ssMask->SetColor(ARGB(170,64,64,64));
                        renderer->RenderQuad(ssMask.get(), actX, actY, actT, (27 * actZ + 1) / 16, 40 * actZ / 16);
                    }
                }
            }
        }

        if (card && card->forcedBorderA)
        {
            if(card->isTapped())
            {
                if(mHasFocus)
                    renderer->DrawRoundRect(actX - (scale * quad->mWidth / 2)-10,actY - (scale * quad->mHeight / 2)+6.5f, (scale * quad->mHeight)-0.02f, (scale * quad->mWidth)-0.02f, 1.8f,ARGB(250,255,0,0));
                else
                    renderer->DrawRoundRect(actX - (scale * quad->mWidth / 2)-8,actY - (scale * quad->mHeight / 2)+4, (scale * quad->mHeight)-0.02f, (scale * quad->mWidth)-0.02f, 1.8f,ARGB(250,255,0,0));
            }
            else
                renderer->DrawRoundRect(actX - (scale * quad->mWidth / 2)-2,actY - (scale * quad->mHeight / 2)-2, (scale * quad->mWidth)-0.02f, (scale * quad->mHeight)-0.02f, 1.8f,ARGB(250,255,0,0));
        }
        if (card && card->forcedBorderB)
        {
            if(card->isTapped())
            {
                if(mHasFocus)
                    renderer->DrawRoundRect(actX - (scale * quad->mWidth / 2)-10,actY - (scale * quad->mHeight / 2)+6.5f, (scale * quad->mHeight)-0.02f, (scale * quad->mWidth)-0.02f, 1.8f,ARGB(250,0,255,0));
                else
                    renderer->DrawRoundRect(actX - (scale * quad->mWidth / 2)-8,actY - (scale * quad->mHeight / 2)+4, (scale * quad->mHeight)-0.02f, (scale * quad->mWidth)-0.02f, 1.8f,ARGB(250,0,255,0));
            }
            else
                renderer->DrawRoundRect(actX - (scale * quad->mWidth / 2)-2,actY - (scale * quad->mHeight / 2)-2, (scale * quad->mWidth)-0.02f, (scale * quad->mHeight)-0.02f, 1.8f,ARGB(250,0,255,0));
       }
    }

    // Render a mask over the card, if set
    if (mask && quad)
        JRenderer::GetInstance()->FillRect(actX - (scale * quad->mWidth / 2),actY - (scale * quad->mHeight / 2), scale * quad->mWidth, scale* quad->mHeight, mask);

    if ((tc && tc->alreadyHasTarget(card)) || (game && card == game->mLayers->actionLayer()->currentActionCard))//paint targets red.
    {
        JQuadPtr rMask = card->getObserver()->getResourceManager()->GetQuad("white");
        rMask->SetColor(ARGB(128,255,0,0));//red
        renderer->RenderQuad(rMask.get(), actX, actY, actT, (27 * actZ + 1) / 16, 40 * actZ / 16);
    }
    if(tc && tc->source && tc->source->view && tc->source->view->actZ >= 1.3 && card == tc->source)//paint the source green while infocus.
    {
        JQuadPtr gMask = card->getObserver()->getResourceManager()->GetQuad("white");
        gMask->SetColor(ARGB(128,0,255,0));//green
        renderer->RenderQuad(gMask.get(), actX, actY, actT, (27 * actZ + 1) / 16, 40 * actZ / 16);
    }

    //draws the numbers power/toughness
    if (card->isCreature())
    {
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
        char buffer[200];
        sprintf(buffer, "%i/%i", card->power, card->life);
         //move up the p/t box by increasing ymody
         float ymody = ((card->isAttacker()||card->isDefenser())&&card->isTapped())?-6.0f:0.0f;
        renderer->FillRect(actX - (13 * actZ), actY + ymody + 4 * actZ, 25.5f * actZ, 14 * actZ,
            ARGB(((static_cast<unsigned char>(actA))/2),0,0,0));
        renderer->DrawRect(actX - (13 * actZ), actY + ymody + 4 * actZ, 25.5f * actZ, 14 * actZ,
            ARGB(((static_cast<unsigned char>(actA))),20,20,20));
        //damaged or buffed or powered down        
        if(card->wasDealtDamage > 0 && card->life <= 2)
            mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,0,0));//red critical and damaged
        else if(card->wasDealtDamage == 0 && card->pbonus < 0)
            mFont->SetColor(ARGB(static_cast<unsigned char>(actA),216,191,216));//thistle powered down
        else if(card->wasDealtDamage == 0 && card->pbonus >= 3)
            mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,255,0));//yellow buff
        else if(card->hasType("legendary") && card->hasType("eldrazi") && !card->has(Constants::CHANGELING))
            mFont->SetColor(ARGB(static_cast<unsigned char>(actA),238,130,238));//violet legendary eldrazi
        else
            mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,255,255));//white default
        mFont->SetScale(actZ);
        mFont->SetScale(actZ);
        float halfbufferW = (mFont->GetStringWidth(buffer))/2;
        mFont->DrawString(buffer, actX - halfbufferW, actY + ymody + 7 * actZ);
        mFont->SetScale(1);
    }

    string buff = "";
    string starMark = "";
    if(card->exerted)
        starMark += "exerted";
    if(card->isToken && !card->isACopier)
        buff = "T";
    if(card->isToken && card->isACopier)
        buff = "CT";
    if(!card->isToken && card->isACopier)
        buff = "C";
    buff = starMark + buff;
    //if(card->has(Constants::PAYZERO))
        //buff += "Z";
    if(card->chooseacolor >= 1)
    {
        if(card->chooseacolor == 1)
        {
            renderer->FillRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(255,0,255,0));
            renderer->DrawRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(180,10,10,10));
        }
        else if(card->chooseacolor == 2)
        {
            renderer->FillRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(255,0,206,209));
            renderer->DrawRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(180,10,10,10));
        }
        else if(card->chooseacolor == 3)
        {
            renderer->FillRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(255,255,0,0));
            renderer->DrawRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(180,10,10,10));
        }
        else if(card->chooseacolor == 4)
        {
            renderer->FillRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(255,20,20,20));
            renderer->DrawRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(180,210,210,210));
        }
        else if(card->chooseacolor == 5)
        {
            renderer->FillRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(255,250,235,215));
            renderer->DrawRect(actX - 10 * actZ, actY - (1 * actZ), 6.f,6.f,ARGB(180,10,10,10));
        }
    }
    if(card->chooseasubtype.size() && !alternate && game)
    {
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
        char buffer[200];
        sprintf(buffer, "%s", card->chooseasubtype.c_str());
        mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,215,0));//Gold indicator
        mFont->SetScale(0.8f);
        mFont->DrawString(buffer, actX - 10 * actZ, actY - (25.3f * actZ));
        mFont->SetScale(1);
    }
    if(card->chooseaname.size() && !alternate && game)
    {
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
        char buffer[200];
        sprintf(buffer, "%s", card->chooseaname.c_str());
        mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,215,0));//Gold indicator
        mFont->SetScale(0.8f);
        mFont->DrawString(buffer, actX - 10 * actZ, actY - (25.3f * actZ));
        mFont->SetScale(1);
    }
    if(!alternate && buff != "" && game)
    {
        mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
        char buffer[200];
        sprintf(buffer, "%s", buff.c_str());
        mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,215,0));//Gold indicator
        mFont->SetScale(actZ);
        mFont->DrawString(buffer, actX - 10 * actZ, actY - (18.3f * actZ));
        mFont->SetScale(1);
    }
#if !defined (PSP)
    if(game && game->gameType() == GAME_TYPE_MOMIR)
    {
        if(game->isInHand(card) && !card->controller()->isAI())
        {
            if ((game->currentPlayer != card->controller()) || (card->controller()->game->playRestrictions->canPutIntoZone(card, card->controller()->game->inPlay) == PlayRestriction::CANT_PLAY))
            {
                mFont->SetScale(0.4f);
                mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,0,0));
                mFont->SetScale(actZ);
                mFont->DrawString("+", actX - 12 * actZ, actY - (18.8f * actZ));
                mFont->SetScale(1);
            }
            else
            {
                mFont->SetScale(0.4f);
                mFont->SetColor(ARGB(static_cast<unsigned char>(actA),0,255,0));
                mFont->SetScale(actZ);
                mFont->DrawString("+", actX - 12 * actZ, actY - (18.8f * actZ));
                mFont->SetScale(1);
            }
        }
    }
#endif
    if (card->counters->mCount > 0)
    {
        unsigned c = -1;
        for (int i = 0; i < card->counters->mCount; i++)
        {
            if (card->counters->counters[i]->name != "")
                c = i;
            break;
        }
        if (c + 1)
        {
            mFont->SetScale(DEFAULT_MAIN_FONT_SCALE);
            char buffer[200];
            sprintf(buffer, "%i", card->counters->counters[0]->nb);
            mFont->SetColor(ARGB(static_cast<unsigned char>(actA),255,255,255));
            mFont->SetScale(actZ);
            mFont->DrawString(buffer, actX - 10 * actZ, actY - (10.8f * actZ));
            mFont->SetScale(1);
        }
    }

    //shadow that covers the whole card for targetchooser...
    if (tc && !tc->canTarget(card))
    {
        if (!shadow)
            shadow = card->getObserver()->getResourceManager()->GetQuad("shadow");
        if (shadow)
        {
            shadow->SetColor(ARGB(190,255,255,255));
            renderer->RenderQuad(shadow.get(), actX, actY, actT, (28 * actZ + 1) / 16, 40 * actZ / 16);
        }
    }
    
    //for necro
    if(game)
    {
        if (!shadow)
            shadow = card->getObserver()->getResourceManager()->GetQuad("shadow");
        if (shadow)
        {
            int myA = 0;
            if(game && card->has(Constants::NECROED))//no peeking...
                myA = 255;
            else
                myA = 0;
            
            shadow->SetColor(ARGB(myA,255,255,255));
            if(myA > 0)
                renderer->RenderQuad(shadow.get(), actX, actY, actT, (28 * actZ + 1) / 16, 40 * actZ / 16);
        }
    }

    PlayGuiObject::Render();
}

JQuadPtr CardGui::AlternateThumbQuad(MTGCard * card)
{
    JQuadPtr q;
    vector<ModRulesBackGroundCardGuiItem *>items = gModRules.cardgui.background;
    ModRulesBackGroundCardGuiItem * item;
    int numItems = (int)items.size();
    if (card->data->countColors() > 1)
    {
         item = items[numItems-1];
    }
    else
    {
        item = items[card->data->getColor()];
    }
    
    
    q = WResourceManager::Instance()->RetrieveTempQuad(item->mDisplayThumb);
    items.clear();  
    if (q && q->mTex)
        q->SetHotSpot(static_cast<float> (q->mTex->mWidth / 2), static_cast<float> (q->mTex->mHeight / 2));
    return q;
}

void CardGui::AlternateRender(MTGCard * card, const Pos& pos)
{
    // Draw the "unknown" card model
    JRenderer * renderer = JRenderer::GetInstance();
    JQuadPtr q;
    MTGCardInstance * thiscard = dynamic_cast<MTGCardInstance*> (card);
    int zpos = 0;
    float x = pos.actX;
   
    vector<ModRulesBackGroundCardGuiItem *>items = gModRules.cardgui.background;
    ModRulesBackGroundCardGuiItem * item;
    int numItems = (int)items.size();
    if (card->data->countColors() > 1)
    {
         item = items[numItems-1];
    }
    else
    {
        item = items[card->data->getColor()];
    }
    
    q = WResourceManager::Instance()->RetrieveTempQuad(item->mDisplayImg,TEXTURE_SUB_5551);

    items.clear();
    if (q.get() && q->mTex)
    {
        if(thiscard && thiscard->getObserver())
        {
            zpos = thiscard->zpos;
        }

        q->SetHotSpot(static_cast<float> (q->mTex->mWidth / 2), static_cast<float> (q->mTex->mHeight / 2));

        float scale = pos.actZ * 250 / q->mHeight;
        q->SetColor(ARGB((int)pos.actA,255,255,255));
        //new border
        renderer->FillRoundRect(pos.actX - (scale * q->mWidth / 2)-5.8f,pos.actY - (scale * q->mHeight / 2)-5.8f, (scale * q->mWidth)-0.02f, (scale * q->mHeight)-0.02f, 5.8f,ARGB(255,5,5,5));
        renderer->DrawRoundRect(pos.actX - (scale * q->mWidth / 2)-5.8f,pos.actY - (scale * q->mHeight / 2)-5.8f, (scale * q->mWidth)-0.02f, (scale * q->mHeight)-0.02f, 5.8f,ARGB(50,240,240,240));
        //end
        renderer->RenderQuad(q.get(), x, pos.actY, pos.actT, scale, scale);
    }

    vector<ModRulesRenderCardGuiItem *>Carditems = gModRules.cardgui.renderbig;
    
    WFont * font = WResourceManager::Instance()->GetWFont(Fonts::MAGIC_FONT);
    float backup_scale = font->GetScale();
    font->SetColor(ARGB((int)pos.actA, 0, 0, 0));
    string sFormattedData = "";
    
    for( size_t i =0 ; i < Carditems.size(); i ++)
    {
        ModRulesRenderCardGuiItem * Carditem = Carditems[i];
        if (Carditem->mFilter.length() == 0 || FilterCard(card,Carditem->mFilter.c_str()))
        {

           if (Carditem->mFont) 
            {
                font->SetColor(Carditem->mFontColor);
                font->SetScale(((float)Carditem->mFontSize / 100) * pos.actZ);
                
            }
            else
            {
                font->SetColor(ARGB((int)pos.actA, 0, 0, 0));
                font->SetScale(kWidthScaleFactor * pos.actZ);

            }
            
            if (Carditem->mName == "description")
            {

                std::vector<string> txt = card->data->getFormattedText();

                unsigned i = 0;
                unsigned h = neofont ? 14 : 11;
                for (std::vector<string>::const_iterator it = txt.begin(); it != txt.end(); ++it, ++i)
                    font->DrawString(_(it->c_str()), x + (Carditem->mPosX - BigWidth / 2) * pos.actZ, pos.actY + (-BigHeight / 2 + Carditem->mPosY + h * i) * pos.actZ);
            }
            else if (Carditem->mName == "mana")
            {
                // Mana
                // Need Create a realy generic struct for mana render
                ManaCost* manacost = card->data->getManaCost();
                ManaCostHybrid* h;
                ExtraCost* e;
                unsigned int j = 0;
                unsigned int z = 0;
                unsigned char t = (JGE::GetInstance()->GetTime() / 3) & 0xFF;
                unsigned char v = t + 127;
                float yOffset = (float)Carditem->mPosY;
                
                JQuadPtr quad = WResourceManager::Instance()->RetrieveQuad("menuicons.png", 0, 0, 0, 0, "", RETRIEVE_NORMAL, TEXTURE_SUB_5551, 1);
                if (quad.get())
                    if (quad->mHeight >= 78)
                    while ((e = manacost->getExtraCost(z)))
                    {
                            if(e->mCostRenderString == "Phyrexian Mana")
                            {
                                float _color = (float)card->data->getColor() -1;
                                JQuadPtr ExtraManas = WResourceManager::Instance()->RetrieveQuad("menuicons.png", 2 + _color * 36, 76, 32, 32, "c_extra", RETRIEVE_MANAGE);
                                if (ExtraManas)
                                {
                                    ExtraManas->SetHotSpot(16, 16);
                                    renderer->RenderQuad(ExtraManas.get(), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f
                                    * pos.actZ, 0.4f * pos.actZ);
                                }
                            }
                   
                        ++j;
                        ++z;
                    }
               
                z=0;
                while ((h = manacost->getHybridCost(z)))
                {
                    float scale = pos.actZ * 0.05f * cosf(2 * M_PI * ((float) t) / 256.0f);

                    if (scale < 0)
                    {
                        renderer->RenderQuad(SafeManaIcon(h->color1), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) t)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) t)) * pos.actZ, 0, 0.4f + scale, 0.4f
                            + scale);
                        renderer->RenderQuad(SafeManaIcon(h->color2), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) v)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) v)) * pos.actZ, 0, 0.4f - scale, 0.4f
                            - scale);
                    }
                    else
                    {
                        renderer->RenderQuad(SafeManaIcon(h->color2), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) v)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) v)) * pos.actZ, 0, 0.4f - scale, 0.4f
                            - scale);
                        renderer->RenderQuad(SafeManaIcon(h->color1), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) t)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) t)) * pos.actZ, 0, 0.4f + scale, 0.4f
                            + scale);
                    }
                    ++j;
                    ++z;
                }
                for (int i = Constants::NB_Colors - 2; i >= 1; --i)
                {
                     int cost;
                    for (cost = manacost->getCost(i); cost > 0; --cost)
                    {
                        renderer->RenderQuad(SafeManaIcon(i), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f
                            * pos.actZ, 0.4f * pos.actZ);
                        ++j;
                    }
                    
                }
                // Colorless mana
                if (int cost = manacost->getCost(0))
                {
                    char buffer[10];
                    sprintf(buffer, "%d", cost);
                    renderer->RenderQuad(SafeManaIcon(0), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f * pos.actZ,
                        0.4f * pos.actZ);
                    float w = font->GetStringWidth(buffer);
                    font->DrawString(buffer, x + (-12 * j + (Carditem->mPosX +1) - w / 2) * pos.actZ, pos.actY + (yOffset - 5) * pos.actZ);
                    ++j;
                }
                //Has X?
                if (manacost->hasX())
                {
                    char buffer[10];
                    sprintf(buffer, "X");
                    renderer->RenderQuad(SafeManaIcon(0), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f * pos.actZ,
                        0.4f * pos.actZ);
                    float w = font->GetStringWidth(buffer);
                    font->DrawString(buffer, x + (-12 * j + (Carditem->mPosX + 1) - w / 2) * pos.actZ, pos.actY + (yOffset - 5) * pos.actZ);
                }
    
            }
            else if (Carditem->mName == "icon")
            {
                float yOffseticon = (float)Carditem->mPosY;
                JQuadPtr ExtraIcons = WResourceManager::Instance()->RetrieveQuad(Carditem->mFileName.c_str(), 2 + (float)(Carditem->mIconPosX - 1) * 36, (float)(Carditem->mIconPosY -1) * 38 , 32, 32, "", RETRIEVE_MANAGE);
                if (ExtraIcons)
                {
                    ExtraIcons->SetHotSpot(16,16);
                    renderer->RenderQuad(ExtraIcons.get(), x + (Carditem->mPosX) * pos.actZ, pos.actY + (yOffseticon) * pos.actZ, 0, (float)Carditem->mSizeIcon * 0.4f
                    * pos.actZ, (float)Carditem->mSizeIcon* 0.4f * pos.actZ);
                }
            }
            else 
            {
                string formattedfield = Carditem->mFormattedData;
                size_t found = Carditem->mName.find("title"); // Write the title
                if (found != string::npos)
                {
                    stringstream st;
                    st << _(card->data->name);
                    formattedfield = FormattedData(formattedfield, "title", st.str());
                
                }

                found = Carditem->mName.find("cardid"); // Write the cardid
                if (found != string::npos)
                {
                    stringstream st;
                    st << "id:" << card->getMTGId() << " zpos:" << zpos;
                    formattedfield = FormattedData(formattedfield, "mtgid", st.str());
                }

                found = Carditem->mName.find("power"); // Write the strength
                if (found != string::npos)
                {
                    stringstream st;
                    st << card->data->power;
                    formattedfield = FormattedData(formattedfield, "power", st.str());
                }
                found = Carditem->mName.find("life"); // Write the toughness
                if (found != string::npos)
                {
                    stringstream st;
                    st << card->data->toughness;
                    formattedfield = FormattedData(formattedfield, "life", st.str());

                }

                found = Carditem->mName.find("types"); //types
                if (found != string::npos)
                {
                    string s = "";
                    if (card->data->basicAbilities[(int)Constants::CHANGELING])
                    {
                        // this avoids drawing the list of subtypes on changeling cards.
                        if (card->data->types.size()){
                            s = _(MTGAllCards::findType(card->data->types[0])) + _(" - Shapeshifter");
                        } else {
                            s = _("Shapeshifter");
                        }
                    } else {
                        for (unsigned int i = 0; i < card->data->types.size() - 1; i++)
                        {
                            s += _(MTGAllCards::findType(card->data->types[i]));
                            if (card->data->types[i] == Subtypes::TYPE_CREATURE || card->data->types[i] == Subtypes::TYPE_LAND)
                                s += _(" - ");
                            else
                                s += _(" ");
                        }
                        s += _(MTGAllCards::findType(card->data->types[card->data->types.size()-1]));
                    }
                    if (!card->data->types.size()){
                        DebugTrace("Typeless card: " << setlist[card->setId].c_str() << card->data->getName() << card->getId());
                    }
                    formattedfield = FormattedData(formattedfield, "types", s);
                }

                found = Carditem->mName.find("rarity");
                if (found != string::npos)
                {
                    
                    string sRarity;
                    switch(card->getRarity())
                    {
                    case Constants::RARITY_M:
                        sRarity =_("Mythic");
                        break;
                    case Constants::RARITY_R:
                        sRarity =_("Rare");
                        break;
                    case Constants::RARITY_U:
                        sRarity =_("Uncommon");
                        break;
                    case Constants::RARITY_C:
                        sRarity =_("Common");
                        break;
                    case Constants::RARITY_L:
                        sRarity =_("Land");
                        break;
                    case Constants::RARITY_T:
                        sRarity =_("Token");
                        break;
                    default:
                    case Constants::RARITY_S:
                        sRarity =_("Special");
                        break;
                    }
                    formattedfield = FormattedData(formattedfield, "rarity", sRarity);
                }

                 found = Carditem->mName.find("expansion");
                if (found != string::npos)
                {
                    formattedfield = FormattedData(formattedfield, "expansion", setlist[card->setId].c_str());
                }

                if (!Carditem->mFont) 
                {          
                    float w = font->GetStringWidth(formattedfield.c_str()) * kWidthScaleFactor * pos.actZ;
                    if (w > BigWidth - 30)
                        font->SetScale((BigWidth - 30) / w);
                }
                font->DrawString(formattedfield.c_str(), x + (Carditem->mPosX  - BigWidth / 2) * pos.actZ, pos.actY + (Carditem->mPosY - BigHeight / 2) * pos.actZ);
            
            }
         
        }
    }


    
    font->SetScale(backup_scale);

    RenderCountersBig(card, pos, DrawMode::kText);
}

void CardGui::TinyCropRender(MTGCard * card, const Pos& pos, JQuad * quad)
{
    if (!quad)
        return;

    JRenderer * renderer = JRenderer::GetInstance();
    JQuadPtr q;

    float x = pos.actX;
    float displayScale = 250 / BigHeight;
   
    vector<ModRulesBackGroundCardGuiItem *>items = gModRules.cardgui.background;
    ModRulesBackGroundCardGuiItem * item;
    int numItems = (int)items.size();
    if (card->data->countColors() > 1)
    {
         item = items[numItems-1];
    }
    else
    {
        item = items[card->data->getColor()];
    }
    
    q = WResourceManager::Instance()->RetrieveTempQuad(item->mDisplayImg,TEXTURE_SUB_5551);
    items.clear();
    if (q.get() && q->mTex)
    {
        q->SetHotSpot(static_cast<float> (q->mTex->mWidth / 2), static_cast<float> (q->mTex->mHeight / 2));

        float scale = pos.actZ * displayScale * BigHeight / q->mHeight;
        q->SetColor(ARGB((int)pos.actA,255,255,255));
        renderer->RenderQuad(q.get(), x, pos.actY, pos.actT, scale, scale);
    }
    
    std::vector<string> txt = card->data->getFormattedText();
    size_t nbTextLines = txt.size();

    //Render the image on top of that
    quad->SetColor(ARGB((int)pos.actA,255,255,255));
    float imgScale = pos.actZ * (displayScale * (BigWidth - 15)) / quad->mWidth;
    float imgY = pos.actY - (20 * imgScale);
    if (nbTextLines > 6)
    {
        imgY -= 10 * imgScale;
        imgScale *= 0.75;
    }
    renderer->RenderQuad(quad, x, imgY, pos.actT, imgScale, imgScale);



    vector<ModRulesRenderCardGuiItem *>Carditems = gModRules.cardgui.rendertinycrop;
    
    WFont * font = WResourceManager::Instance()->GetWFont(Fonts::MAGIC_FONT);
    float backup_scale = font->GetScale();
    string sFormattedData = "";
    for( size_t i =0 ; i < Carditems.size(); i ++)
    {
        ModRulesRenderCardGuiItem * Carditem = Carditems[i];
        if (Carditem->mFilter.length() == 0 || FilterCard(card,Carditem->mFilter.c_str()))
        {

           if (Carditem->mFont) 
            {
                font->SetColor(Carditem->mFontColor);
                font->SetScale(((float)Carditem->mFontSize / 100) * pos.actZ);
                    
            }
            else
            {
                font->SetColor(ARGB((int)pos.actA, 0, 0, 0));
                font->SetScale(kWidthScaleFactor * pos.actZ);

            }
            
            if (Carditem->mName == "description")
            {

                std::vector<string> txt = card->data->getFormattedText();
                float imgBottom = imgY + (imgScale * quad->mHeight / 2);

                unsigned i = 0;
                unsigned h = neofont ? 14 : 11;
                for (std::vector<string>::const_iterator it = txt.begin(); it != txt.end(); ++it, ++i)
                    font->DrawString(it->c_str(), x + (Carditem->mPosX - BigWidth / 2) * pos.actZ, imgBottom + (Carditem->mPosY + h * i) * pos.actZ);
            }
            else if (Carditem->mName == "mana")
            {
                // Mana
                // Need Create a realy generic struct for mana render
                ManaCost* manacost = card->data->getManaCost();
                ManaCostHybrid* h;
                ExtraCost* e;
                unsigned int j = 0;
                unsigned int z = 0;
                unsigned char t = (JGE::GetInstance()->GetTime() / 3) & 0xFF;
                unsigned char v = t + 127;
                float yOffset = (float)Carditem->mPosY;
                
                JQuadPtr quad = WResourceManager::Instance()->RetrieveQuad("menuicons.png", 0, 0, 0, 0, "", RETRIEVE_NORMAL, TEXTURE_SUB_5551, 1);
                if (quad.get())
                    if (quad->mHeight >= 78)
                    while ((e = manacost->getExtraCost(z)))
                    {
                            if(e->mCostRenderString == "Phyrexian Mana")
                            {
                                float _color = (float)card->data->getColor() -1;
                                JQuadPtr ExtraManas = WResourceManager::Instance()->RetrieveQuad("menuicons.png", 2 + _color * 36, 76, 32, 32, "c_extra", RETRIEVE_MANAGE);
                                if (ExtraManas)
                                {
                                    ExtraManas->SetHotSpot(16, 16);
                                    renderer->RenderQuad(ExtraManas.get(), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f
                                    * pos.actZ, 0.4f * pos.actZ);
                                }
                            }
                   
                        ++j;
                        ++z;
                    }
               
                z=0;
                while ((h = manacost->getHybridCost(z)))
                {
                    float scale = pos.actZ * 0.05f * cosf(2 * M_PI * ((float) t) / 256.0f);

                    if (scale < 0)
                    {
                        renderer->RenderQuad(SafeManaIcon(h->color1), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) t)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) t)) * pos.actZ, 0, 0.4f + scale, 0.4f
                            + scale);
                        renderer->RenderQuad(SafeManaIcon(h->color2), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) v)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) v)) * pos.actZ, 0, 0.4f - scale, 0.4f
                            - scale);
                    }
                    else
                    {
                        renderer->RenderQuad(SafeManaIcon(h->color2), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) v)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) v)) * pos.actZ, 0, 0.4f - scale, 0.4f
                            - scale);
                        renderer->RenderQuad(SafeManaIcon(h->color1), x + (-12 * j + Carditem->mPosX + 3 * SineHelperFunction((float) t)) * pos.actZ,
                            pos.actY + (yOffset + 3 * CosineHelperFunction((float) t)) * pos.actZ, 0, 0.4f + scale, 0.4f
                            + scale);
                    }
                    ++j;
                    ++z;
                }
                for (int i = Constants::NB_Colors - 2; i >= 1; --i)
                {
                     int cost;
                    for (cost = manacost->getCost(i); cost > 0; --cost)
                    {
                        renderer->RenderQuad(SafeManaIcon(i), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f
                            * pos.actZ, 0.4f * pos.actZ);
                        ++j;
                    }
                    
                }
                // Colorless mana
                if (int cost = manacost->getCost(0))
                {
                    char buffer[10];
                    sprintf(buffer, "%d", cost);
                    renderer->RenderQuad(SafeManaIcon(0), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f * pos.actZ,
                        0.4f * pos.actZ);
                    float w = font->GetStringWidth(buffer);
                    font->DrawString(buffer, x + (-12 * j + (Carditem->mPosX +1) - w / 2) * pos.actZ, pos.actY + (yOffset - 5) * pos.actZ);
                    ++j;
                }
                //Has X?
                if (manacost->hasX())
                {
                    char buffer[10];
                    sprintf(buffer, "X");
                    renderer->RenderQuad(SafeManaIcon(0), x + (-12 * j + Carditem->mPosX) * pos.actZ, pos.actY + (yOffset) * pos.actZ, 0, 0.4f * pos.actZ,
                        0.4f * pos.actZ);
                    float w = font->GetStringWidth(buffer);
                    font->DrawString(buffer, x + (-12 * j + (Carditem->mPosX + 1) - w / 2) * pos.actZ, pos.actY + (yOffset - 5) * pos.actZ);
                }
    
            }
            else if (Carditem->mName == "icon")
            {
                float yOffseticon = (float)Carditem->mPosY;
                JQuadPtr ExtraIcons = WResourceManager::Instance()->RetrieveQuad(Carditem->mFileName.c_str(), 2 + (float)(Carditem->mIconPosX - 1) * 36, (float)(Carditem->mIconPosY -1) * 38 , 32, 32, "", RETRIEVE_MANAGE);
                if (ExtraIcons)
                {
                    ExtraIcons->SetHotSpot(16,16);
                    renderer->RenderQuad(ExtraIcons.get(), x + (Carditem->mPosX) * pos.actZ, pos.actY + (yOffseticon) * pos.actZ, 0, (float)Carditem->mSizeIcon * 0.4f
                    * pos.actZ, (float)Carditem->mSizeIcon* 0.4f * pos.actZ);
                }
            }
            else 
            {
                string formattedfield = Carditem->mFormattedData;
                size_t found = Carditem->mName.find("title"); // Write the title
                if (found != string::npos)
                {
                    stringstream st;
                    st << card->data->name;
                    formattedfield = FormattedData(formattedfield, "title", st.str());
                
                }

                found = Carditem->mName.find("power"); // Write the strength
                if (found != string::npos)
                {
                    stringstream st;
                    st << card->data->power;
                    formattedfield = FormattedData(formattedfield, "power", st.str());
                }
                found = Carditem->mName.find("life"); // Write the toughness
                if (found != string::npos)
                {
                    stringstream st;
                    st << card->data->toughness;
                    formattedfield = FormattedData(formattedfield, "life", st.str());

                }

                found = Carditem->mName.find("types"); //types
                if (found != string::npos)
                {
                    string s = "";
                    if (card->data->basicAbilities[(int)Constants::CHANGELING])
                    {
                        // this avoids drawing the list of subtypes on changeling cards.
                        if (card->data->types.size()){
                            s = _(MTGAllCards::findType(card->data->types[0])) + _(" - Shapeshifter");
                        } else {
                            s = _("Shapeshifter");
                        }
                    } else {
                        for (unsigned int i = 0; i < card->data->types.size() - 1; i++)
                        {
                            s += _(MTGAllCards::findType(card->data->types[i]));
                            if (card->data->types[i] == Subtypes::TYPE_CREATURE || card->data->types[i] == Subtypes::TYPE_LAND)
                                s += _(" - ");
                            else
                                s += _(" ");
                        }
                        s += _(MTGAllCards::findType(card->data->types[card->data->types.size()-1]));
                    }
                    if (!card->data->types.size()){
                        DebugTrace("Typeless card: " << setlist[card->setId].c_str() << card->data->getName() << card->getId());
                    }
                    formattedfield = FormattedData(formattedfield, "types", s);
                }

                found = Carditem->mName.find("rarity");
                if (found != string::npos)
                {
                    
                    string sRarity;
                    switch(card->getRarity())
                    {
                    case Constants::RARITY_M:
                        sRarity ="Mythic";
                        break;
                    case Constants::RARITY_R:
                        sRarity ="Rare";
                        break;
                    case Constants::RARITY_U:
                        sRarity ="Uncommon";
                        break;
                    case Constants::RARITY_C:
                        sRarity ="Common";
                        break;
                    case Constants::RARITY_L:
                        sRarity =_("Land");
                        break;
                    case Constants::RARITY_T:
                        sRarity ="Token";
                        break;
                    default:
                    case Constants::RARITY_S:
                        sRarity ="Special";
                        break;
                    }
                    formattedfield = FormattedData(formattedfield, "rarity", sRarity);
                }

                 found = Carditem->mName.find("expansion");
                if (found != string::npos)
                {
                    formattedfield = FormattedData(formattedfield, "expansion", setlist[card->setId].c_str());
                }

                if (!Carditem->mFont) 
                {          
                    float w = font->GetStringWidth(formattedfield.c_str()) * kWidthScaleFactor * pos.actZ;
                    if (w > BigWidth - 30)
                        font->SetScale((BigWidth - 30) / w);
                }
                font->DrawString(formattedfield.c_str(), x + (Carditem->mPosX  - BigWidth / 2) * pos.actZ, pos.actY + (Carditem->mPosY - BigHeight / 2) * pos.actZ);
            
            }
         
        }
    }


    
    font->SetScale(backup_scale);

    RenderCountersBig(card, pos);
    RenderComponentsBig(card, pos);
}

//Renders a big card on screen. Defaults to the "alternate" rendering if no image is found
void CardGui::RenderBig(MTGCard* card, const Pos& pos, bool thumb, bool noborder, bool gdv)
{
    JRenderer * renderer = JRenderer::GetInstance();
    //GameObserver * game = GameObserver::GetInstance();
    //if((MTGCard*)game->mLayers->actionLayer()->currentActionCard != NULL)
    //    card = (MTGCard*)game->mLayers->actionLayer()->currentActionCard;
    //i want this but ai targets cards so quickly that it can crash the game.
    float x = pos.actX;
    JQuadPtr alphabeta = WResourceManager::Instance()->RetrieveTempQuad("alphabeta.png");
    JQuadPtr quad = thumb ? WResourceManager::Instance()->RetrieveCard(card, RETRIEVE_THUMB)
                          : WResourceManager::Instance()->RetrieveCard(card);
    MTGCardInstance * kcard =  dynamic_cast<MTGCardInstance*>(card);
    GameObserver * game = NULL;
    //TargetChooser * tc = NULL;
    bool myA = true;
    if(kcard)
    {
        game = kcard->getObserver();
        if(game)
        {
            if(kcard->has(Constants::NECROED))
                myA = false;
            else
                myA = true;
        }
    }
    if(kcard && !kcard->isToken && kcard->name != kcard->model->data->name)
    {
        MTGCard * fcard = MTGCollection()->getCardByName(kcard->name);
        quad = WResourceManager::Instance()->RetrieveCard(fcard);
    }
#if defined (PSP)
    //While the picture is loaded there is the back of a card. The small picture is better, if it is in memory
    const JQuadPtr back = WResourceManager::Instance()->GetQuad(kGenericCardID);
    if (!thumb && quad.get() && back.get() && quad->mTex == back->mTex && (!kcard || kcard->name == kcard->model->data->name))
    {
        JQuadPtr small_ = WResourceManager::Instance()->RetrieveCard(card, RETRIEVE_EXISTING, TEXTURE_SUB_THUMB);
        if (small_.get())
            quad = small_;
    }
#endif
    if (kcard && kcard->hasCopiedToken && !quad.get())
    {
        MTGCard * tcard = MTGCollection()->getCardById(abs(kcard->copiedID));
        quad = thumb ? WResourceManager::Instance()->RetrieveCardToken(tcard, RETRIEVE_THUMB, 1, abs(kcard->copiedID))
                     : WResourceManager::Instance()->RetrieveCardToken(tcard, RETRIEVE_NORMAL, 1, abs(kcard->copiedID));
    }
    //augmented: the host's own picture (by id) with the augment card over its left part
    JQuadPtr augQuad;
    if (MTGCardInstance * aug = augmentOn(kcard))
    {
        JQuadPtr hostQ = thumb ? WResourceManager::Instance()->RetrieveCard(card, RETRIEVE_THUMB)
                               : WResourceManager::Instance()->RetrieveCard(card);
        JQuadPtr augQ = thumb ? WResourceManager::Instance()->RetrieveCard(aug, RETRIEVE_THUMB)
                              : WResourceManager::Instance()->RetrieveCard(aug);
        if (hostQ.get() && augQ.get() && hostQ->mHeight >= hostQ->mWidth && augQ->mHeight >= augQ->mWidth)
        {
            quad = hostQ;
            augQuad = augQ;
        }
        else if (hostQ.get())
            quad = hostQ;
    }
    bool faceDown = kcard && FaceDown(kcard);
    //the face-down image, drawn as a small inset over the real card when its controller peeks
    JQuadPtr faceDownInset;
    if (faceDown)
    {
        //the image lookup is by id, so the first RetrieveCard above got the real card's art
        JQuadPtr real = thumb ? WResourceManager::Instance()->RetrieveCard(card, RETRIEVE_THUMB)
                              : WResourceManager::Instance()->RetrieveCard(card);
        JQuadPtr fd = FaceDownQuad(WResourceManager::Instance(), kcard, !thumb);
        if (CanPeekFaceDown(kcard) && real.get() && real->mHeight >= real->mWidth)
        {
            quad = real;
            //the full image: the inset is drawn a third of the zoomed card's height, and the
            //thumbnails (back_thumb.jpg is 45x64) blur at that size
            faceDownInset = FaceDownQuad(WResourceManager::Instance(), kcard, true);
        }
        else if (fd.get())
            quad = fd;
    }
    if (quad.get() && myA)
    {
        if (quad->mHeight < quad->mWidth)
        {
            return TinyCropRender(card, pos, quad.get());
        }
        quad->SetColor(ARGB(255,255,255,255));
        float scale = pos.actZ * 250.f / quad->mHeight;
        //the picture's centre and width: one card, or the wider host + augment picture, which grows
        //toward the middle of the screen so it stays on it
        float bx = x;
        float bw = scale * quad->mWidth;
        if (augQuad.get())
        {
            float total = bw * augmentWidthFactor(quad.get(), augQuad.get());
            bx = (x > SCREEN_WIDTH_F / 2) ? x - (total - bw) / 2 : x + (total - bw) / 2;
            bw = total;
        }
        //init setname
        //a face-down card must not give its set away through the border style
        string cardsetname = faceDown ? "" : setlist[card->setId].c_str();
        /*if(!noborder)
        {
            if(cardsetname == "2ED"||cardsetname == "RV"||cardsetname == "4ED"||cardsetname == "5ED"||cardsetname == "6ED"||cardsetname == "7ED"||cardsetname == "8ED"||cardsetname == "9ED"||cardsetname == "S00"||cardsetname == "S99"||cardsetname == "PTK"||cardsetname == "BTD"||cardsetname == "ATH"||cardsetname == "BRB"||cardsetname == "CHR"||cardsetname == "DM")
            {//Draw white border
                renderer->FillRoundRect((pos.actX - (pos.actZ * 84.f))-11.5f,(pos.actY - (pos.actZ * 119.7f))-14.f,pos.actZ * 168.f + 6.5f,pos.actZ * 239.4f + 12.f,8.f,ARGB(255,248,248,255));
                renderer->DrawRoundRect((pos.actX - (pos.actZ * 84.f))-11.5f,(pos.actY - (pos.actZ * 119.7f))-14.f,pos.actZ * 168.f + 6.5f,pos.actZ * 239.4f + 12.f,8.f,ARGB(150,20,20,20));
            }
            else
            {
                if(cardsetname == "LEA")
                {//BETA HAS REGULAR BORDER
                    //Draw more rounder black border
                    renderer->FillRoundRect((pos.actX - (pos.actZ * 84.f))-10.f,(pos.actY - (pos.actZ * 119.7f))-14.f,pos.actZ * 168.f - 0.5f,pos.actZ * 239.4f + 8.f,10.f,ARGB(255,5,5,5));
                    renderer->DrawRoundRect((pos.actX - (pos.actZ * 84.f))-10.f,(pos.actY - (pos.actZ * 119.7f))-14.f,pos.actZ * 168.f - 0.5f,pos.actZ * 239.4f + 8.f,10.f,ARGB(50,240,240,240));
                }
                else
                {//draw black border
                    renderer->FillRoundRect((pos.actX - (pos.actZ * 84.f))-11.5f,(pos.actY - (pos.actZ * 119.7f))-14.f,pos.actZ * 168.f + 6.5f,pos.actZ * 239.4f + 12.f,8.f,ARGB(255,5,5,5));
                    renderer->DrawRoundRect((pos.actX - (pos.actZ * 84.f))-11.5f,(pos.actY - (pos.actZ * 119.7f))-14.f,pos.actZ * 168.f + 6.5f,pos.actZ * 239.4f + 12.f,8.f,ARGB(50,240,240,240));
                }
            }
        }*///disabled this for universal border across game, deck editor, etc...
        //universal border
        if(options[Options::SHOWBORDER].number)
        {
            if((cardsetname == "2ED"||cardsetname == "RV"||cardsetname == "4ED"||cardsetname == "5ED"||cardsetname == "6ED"||cardsetname == "7ED"||cardsetname == "8ED"||cardsetname == "9ED"||cardsetname == "S00"||cardsetname == "S99"||cardsetname == "PTK"||cardsetname == "BTD"||cardsetname == "ATH"||cardsetname == "BRB"||cardsetname == "CHR"||cardsetname == "DM")
                && !options[Options::BLKBORDER].number)
            {//white border
                renderer->FillRoundRect(bx - (bw / 2)-6.f,pos.actY - (scale * quad->mHeight / 2)-5.8f, bw-0.02f, (scale * quad->mHeight)-0.02f, 5.8f,ARGB(255,248,248,255));
                renderer->DrawRoundRect(bx - (bw / 2)-6.f,pos.actY - (scale * quad->mHeight / 2)-5.8f, bw-0.02f, (scale * quad->mHeight)-0.02f, 5.8f,ARGB(150,20,20,20));
            }
            else
            {//black border
                renderer->FillRoundRect(bx - (bw / 2)-6.f,pos.actY - (scale * quad->mHeight / 2)-5.8f, bw-0.02f, (scale * quad->mHeight)-0.02f, 5.8f,ARGB(255,5,5,5));
                renderer->DrawRoundRect(bx - (bw / 2)-6.f,pos.actY - (scale * quad->mHeight / 2)-5.8f, bw-0.02f, (scale * quad->mHeight)-0.02f, 5.8f,ARGB(50,240,240,240));
            }
            //end new border
            //draw inner border
            if(cardsetname == "LEA"||cardsetname == "LEB")
            {
                if(alphabeta.get())
                {
                    alphabeta->SetHotSpot(static_cast<float> (alphabeta->mWidth / 2), static_cast<float> (alphabeta->mHeight / 2));
                    float myscale = pos.actZ * 255 / alphabeta->mHeight;
                    alphabeta->SetColor(ARGB((int)pos.actA,255,255,255));
                    renderer->RenderQuad(alphabeta.get(), x, pos.actY+0.2f, pos.actT, myscale, myscale);
                }
            }
        }
        float modxscale = (cardsetname =="UNH")?0.015f:0.0f;
        float modyscale = (cardsetname =="UNH")?0.010f:0.0f;
        float gdvadd = gdv?0.008f:0.0f;//scale add grid deck view
        if (augQuad.get())
            renderAugmentPair(quad.get(), augQuad.get(), bx, pos.actY, pos.actT, scale-0.005f, ARGB(255,255,255,255));
        else
            renderer->RenderQuad(quad.get(), x, pos.actY, pos.actT, (scale-0.005f)+modxscale+gdvadd, (scale-0.005f)+modyscale+gdvadd);
        if (faceDownInset.get())
        {
            //bottom-right corner, a third of the card's height, so it is plain the real card is
            //only shown because it is yours and it is still face down (a 2/2 with no name)
            float insetScale = pos.actZ * 250.f / 3.f / faceDownInset->mHeight;
            float insetX = x + (scale * quad->mWidth / 2) - (insetScale * faceDownInset->mWidth / 2) - 4.f * pos.actZ;
            float insetY = pos.actY + (scale * quad->mHeight / 2) - (insetScale * faceDownInset->mHeight / 2) - 4.f * pos.actZ;
            float iw = insetScale * faceDownInset->mWidth;
            float ih = insetScale * faceDownInset->mHeight;
            renderer->FillRoundRect(insetX - iw / 2 - 2.f, insetY - ih / 2 - 2.f, iw + 4.f, ih + 4.f, 2.f, ARGB(255, 5, 5, 5));
            renderer->RenderQuad(faceDownInset.get(), insetX, insetY, pos.actT, insetScale, insetScale);
        }

        RenderCountersBig(card, pos);
        RenderAbilityIconsBig(card, pos);
        //the combined picture already shows both cards; the list is for a mutated pile, or no pictures
        if (!augQuad.get())
            RenderComponentsBig(card, pos);
        return;
    }

    //DebugTrace("Unable to fetch image: " << card->getImageName());

    // If we come here, we do not have the picture.
    if(myA)
        AlternateRender(card, pos);
}

string CardGui::FormattedData(string data, string replace, string value)
{
    size_t found = data.find(replace.c_str());
    if (found != string::npos)
    {
        size_t len = replace.length();
        string teste = data.replace(found,len,value);
        return teste;
    }
    else
    {
        return value;
    }

}

bool CardGui::FilterCard(MTGCard * _card,string filter)
{
    CardDescriptor  cd;
    MTGCardInstance * card = (MTGCardInstance*) _card->data;
    cd.init();
    cd.mode = CardDescriptor::CD_OR;
    while (filter.size())
    {
        
        string typeName;
        //Advanced cards caracteristics ?
         size_t found = filter.find("[");
        if (found != string::npos)
        {
            int nbminuses = 0;
            int end = filter.find("]");
            string attributes = filter.substr(found + 1, end - found - 1);
            
            while (attributes.size())
            {
                size_t found2 = attributes.find(";");
                size_t foundAnd = attributes.find("&");
                string attribute;
                if (found2 != string::npos)
                {
                    cd.mode = CardDescriptor::CD_OR;
                    attribute = attributes.substr(0, found2);
                    attributes = attributes.substr(found2 + 1);
                }
                else if (foundAnd != string::npos)
                {
                    cd.mode = CardDescriptor::CD_AND;
                    attribute = attributes.substr(0, foundAnd);
                    attributes = attributes.substr(foundAnd + 1);
                }
                else
                {
                    attribute = attributes;
                    attributes = "";
                }
                int minus = 0;
                if (attribute[0] == '-')
                {
                    minus = 1;
                    nbminuses++;
                    attribute = attribute.substr(1);
                }
                int comparisonMode = COMPARISON_NONE;
                int comparisonCriterion = 0;
                if (attribute.size() > 1)
                {
                    size_t operatorPosition = attribute.find("=", 1);
                    if (operatorPosition != string::npos)
                    {
                        string numberCD = attribute.substr(operatorPosition + 1, attribute.size() - operatorPosition - 1);
                        
                        switch (attribute[operatorPosition - 1])
                        {
                        case '<':
                            if (minus)
                            {
                                comparisonMode = COMPARISON_GREATER;
                            }
                            else
                            {
                                comparisonMode = COMPARISON_AT_MOST;
                            }
                            operatorPosition--;
                            break;
                        case '>':
                            if (minus)
                            {
                                comparisonMode = COMPARISON_LESS;
                            }
                            else
                            {
                                comparisonMode = COMPARISON_AT_LEAST;
                            }
                            operatorPosition--;
                            break;
                        default:
                            if (minus)
                            {
                                comparisonMode = COMPARISON_UNEQUAL;
                            }
                            else
                            {
                                comparisonMode = COMPARISON_EQUAL;
                            }
                        }
                        attribute = attribute.substr(0, operatorPosition);
                    }
                }

                //Attacker
                if (attribute.find("attacking") != string::npos)
                {
                    if (minus)
                    {
                        cd.attacker = -1;
                    }
                    else
                    {
                        cd.attacker = 1;
                    }
                }
                //Blocker
                else if (attribute.find("blocking") != string::npos)
                {
                    if (minus)
                    {
                        cd.defenser = &MTGCardInstance::NoCard;
                    }
                    else
                    {
                        cd.defenser = &MTGCardInstance::AnyCard;
                    }
                }
                //Tapped, untapped
                else if (attribute.find("tapped") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetTapped(-1);
                    }
                    else
                    {
                        cd.unsecureSetTapped(1);
                    }
                }
                //Has been foretold
                else if (attribute.find("foretold") != string::npos)
                {
                    cd.foretellTurn = comparisonCriterion;
                    cd.foretoldComparisonMode = comparisonMode;
                }
                //Has been kicked
                else if (attribute.find("kicked") != string::npos)
                {
                    cd.kicked = comparisonCriterion;
                    cd.kickedComparisonMode = comparisonMode;
                }
                //Has kicker cost
                else if (attribute.find("haskicker") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetHasKickerCost(-1);
                    }
                    else
                    {
                        cd.unsecureSetHasKickerCost(1);
                    }
                }
                //Has convoke cost
                else if (attribute.find("hasconvoke") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetHasConvokeCost(-1);
                    }
                    else
                    {
                        cd.unsecureSetHasConvokeCost(1);
                    }
                }
                //Has flashback cost
                else if (attribute.find("hasflashback") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetHasFlashbackCost(-1);
                    }
                    else
                    {
                        cd.unsecureSetHasFlashbackCost(1);
                    }
                }
                //Has backside
                else if (attribute.find("hasbackside") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetHasBackSide(-1);
                    }
                    else
                    {
                        cd.unsecureSetHasBackSide(1);
                    }
                }
                //Is modified
                else if (attribute.find("modified") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetModified(-1);
                    }
                    else
                    {
                        cd.unsecureSetModified(1);
                    }
                }
                //Has toxic
                else if (attribute.find("hastoxic") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetHasToxic(-1);
                    }
                    else
                    {
                        cd.unsecureSetHasToxic(1);
                    }
                }
                //Has partner
                else if (attribute.find("haspartner") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetHasPartner(-1);
                    }
                    else
                    {
                        cd.unsecureSetHasPartner(1);
                    }
                }
                //Is a permanent
                else if (attribute.find("permanent") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecureSetIsPermanent(-1);
                    }
                    else
                    {
                        cd.unsecureSetIsPermanent(1);
                    }
                }
                //Token
                else if (attribute.find("token") != string::npos)
                {
                    if (minus)
                    {
                        cd.isToken = -1;
                    }
                    else
                    {
                        cd.isToken = 1;
                    }
                }
                //Has been flipped
                else if (attribute.find("isflipped") != string::npos)
                {
                    if (minus)
                    {
                        cd.isFlipped = -1;
                    }
                    else
                    {
                        cd.isFlipped = 1;
                    }
                }
                //Card is commander
                else if (attribute.find("iscommander") != string::npos)
                {
                    if (minus)
                    {
                        cd.isCommander = -1;
                    }
                    else
                    {
                        cd.isCommander = 1;
                    }
                }
                //Card is Ring bearer
                else if (attribute.find("ringbearer") != string::npos)
                {
                    if (minus)
                    {
                        cd.isRingBearer = -1;
                    }
                    else
                    {
                        cd.isRingBearer = 1;
                    }
                }
                //Has x in cost
                else if (attribute.find("hasx") != string::npos)
                {
                    if (minus)
                    {
                        cd.hasXCost = -1;
                    }
                    else
                    {
                        cd.hasXCost = 1;
                    }
                }
                //has been discarded
                else if (attribute.find("discarded") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDdiscarded = -1;
                    }
                    else
                    {
                        cd.CDdiscarded = 1;
                    }
                }
                //put in its zone this turn
                else if (attribute.find("fresh") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecuresetfresh(-1);
                    }
                    else
                    {
                        cd.unsecuresetfresh(1);
                    }
                }
                else if (attribute.find("recent") != string::npos)
                {
                    if (minus)
                    {
                        cd.unsecuresetrecent(-1);
                    }
                    else
                    {
                        cd.unsecuresetrecent(1);
                    }
                }
                else if (attribute.find("geared") != string::npos || attribute.find("equipped") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDgeared = -1;
                    }
                    else
                    {
                        cd.CDgeared = 1;
                    }
                }
                else if (attribute.find("attached") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDattached = -1;
                    }
                    else
                    {
                        cd.CDattached = 1;
                    }
                }
                //creature is a level up creature
                else if (attribute.find("leveler") != string::npos)
                {
                    if (minus)
                    {
                        cd.isLeveler = -1;
                    }
                    else
                    {
                        cd.isLeveler = 1;
                    }
                }
                //creature is enchanted
                else if (attribute.find("enchanted") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDenchanted = -1;
                    }
                    else
                    {
                        cd.CDenchanted = 1;
                    }
                }
                //creature was damaged
                else if (attribute.find("damaged") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDdamaged = -1;
                    }
                    else
                    {
                        cd.CDdamaged = 1;
                    }
                }
                //creature dealt damage to opponent
                else if (attribute.find("opponentdamager") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDopponentDamaged = -1;
                    }
                    else
                    {
                        cd.CDopponentDamaged = 1;
                    }
                }
                //creature dealt damage to controller
                else if (attribute.find("controllerdamager") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDcontrollerDamaged = -1;
                    }
                    else
                    {
                        cd.CDcontrollerDamaged = 1;
                    }
                }
                //creature dealt damage to anything
                else if (attribute.find("damager") != string::npos)
                {
                    if (minus)
                    {
                        cd.CDdamager = -1;
                    } 
                    else 
                    {
                        cd.CDdamager = 1;
                    }
                }
                else if (attribute.find("multicolor") != string::npos)
                {
                    //card is multicolored?
                    if (minus)
                    {
                        cd.setisMultiColored(-1);
                        cd.SetExclusionColor(0);//not multicolored is monocolored not colorless, use iscolorless attribute
                        cd.SetExclusionColor(6);//restriction... green, red, blue, black or white colored only
                        cd.mode = CardDescriptor::CD_OR;
                    }
                    else
                    {
                        cd.setisMultiColored(1);
                    }

                }
                else if (attribute.find("numofcols") != string::npos)
                {
                    //Number of color restrictions
                    cd.numofColors = comparisonCriterion;
                    cd.numofColorsComparisonMode = comparisonMode;
                }
                else if (attribute.find("power") != string::npos)
                {
                    //Power restrictions
                    cd.setPower(comparisonCriterion);
                    cd.powerComparisonMode = comparisonMode;
                }
                else if (attribute.find("toughness") != string::npos)
                {
                    //Toughness restrictions
                    cd.setToughness(comparisonCriterion);
                    cd.toughnessComparisonMode = comparisonMode;
                }
                else if (attribute.find("zpos") != string::npos)
                {//using > or < don't have effect unless like this: >= or <= or =
                    //zpos restrictions
                    cd.zposition = comparisonCriterion;
                    cd.zposComparisonMode = comparisonMode;
                }
                else if (attribute.find("manacost") != string::npos)
                {
                    //Manacost restrictions
                    cd.convertedManacost = comparisonCriterion;
                    cd.manacostComparisonMode = comparisonMode;
                }
                else
                {
                    int attributefound = 0;
                    ////Colors - remove Artifact and Land from the loop
                    
                    for (int cid = 1; cid < Constants::NB_Colors - 1; cid++)
                    { 
                        if (attribute.find(Constants::MTGColorStrings[cid]) != string::npos)
                        {
                            attributefound = 1;
                            if (minus)
                                cd.SetExclusionColor(cid);
                            else
                                cd.setColor(cid);
                        }
                    }
                    if (!attributefound)
                    {
                        //Abilities
                        for (int j = 0; j < Constants::NB_BASIC_ABILITIES; j++)
                        {
                            if (attribute.find(Constants::MTGBasicAbilities[j]) != string::npos)
                            {
                                attributefound = 1;
                                if (minus)
                                    cd.mAbilityExclusions.set(j);
                                else
                                    cd.basicAbilities.set(j);
                            }
                        }
                    }

                    if (!attributefound)
                    {
                        //Subtypes
                        if (minus)
                        {
                            cd.setNegativeSubtype(attribute);
                        }
                        else
                        {
                            cd.setSubtype(attribute);
                        }
                    }
                }
            }
            if (nbminuses)
                cd.mode = CardDescriptor::CD_AND;
            filter = filter.substr(0, found);
        }
        else
        {
            
            found = filter.find(",");
            
            if (found != string::npos)
            {
                cd.mode = CardDescriptor::CD_OR;
                typeName = filter.substr(0, found);
                filter = filter.substr(found + 1);
            }
            else
            {
                typeName = filter;
                filter = "";
            }
            
             cd.setSubtype(typeName);
        }

        
     } 
     if(cd.match(card)) 
         return true;
    return false;
    
}

void CardGui::RenderCountersBig(MTGCard * mtgcard, const Pos& pos, int drawMode)
{
    MTGCardInstance * card = dynamic_cast<MTGCardInstance*> (mtgcard);
    if (!card)
        return;

    int ringTemptations = 0;
    if(card->controller())
        ringTemptations = card->controller()->ringTemptations;

    if (!card->counters && !ringTemptations)
        return;
    if (!card->counters->mCount && !ringTemptations)
        return;

    // Write Named Counters
    WFont * font = WResourceManager::Instance()->GetWFont(Fonts::MAGIC_FONT);
    font->SetColor(ARGB((int)pos.actA, 0, 0, 0));
    font->SetScale(kWidthScaleFactor * pos.actZ);

    unsigned i = 0; 
    if (drawMode == DrawMode::kText)
    {
        std::vector<string> txt = card->data->getFormattedText();
        i = txt.size() + 1;
    }
    
    if (ringTemptations > 0 && card->name == "The Ring") // Added a label on Ring to show the number of temptations.
    {
        char buf[512];
        bool renderText = true;
        string gfx = "";
        if (counterGraphics.find("temptations") == counterGraphics.end())
        {
            string gfxRelativeName = "counters/";
            gfxRelativeName.append("temptations");
            gfxRelativeName.append(".png");
            string _gfx = WResourceManager::Instance()->graphicsFile(gfxRelativeName);
            if (!fileExists(_gfx.c_str()))
                _gfx = "";
            counterGraphics["temptations"] = _gfx;
        }
        gfx = counterGraphics["temptations"];
        if (gfx.size())
            renderText = false;
           
        if (renderText)
        {
            std::string s = "temptations";
            s[0] = toupper(s[0]);
            sprintf(buf, _("%s: %i").c_str(), s.c_str(), ringTemptations);
        }
        
        if (!gfx.size())
        {
            gfx = "counters/default.png";
        }
        
        float x = pos.actX + (22 - BigWidth / 2) * pos.actZ;
        float y =  pos.actY + (-BigHeight / 2 + 80 + 11 * i + 21 * 0) * pos.actZ;
        if (y > pos.actY + 105) 
        {
           y =  (-BigHeight / 2 + 80 + 11 * i) * pos.actZ + (y - 105 - 21);
           x +=  (BigWidth / 2) * pos.actZ;
        }

        if (gfx.size())
        {
            JQuadPtr q = WResourceManager::Instance()->RetrieveTempQuad(gfx);

            if (q.get() && q->mTex)
            {
                float scale = 20.f / q->mHeight;
                if (renderText)
                {
                    float scaleX = (font->GetStringWidth(buf) + 20) / q->mWidth;
                    JRenderer::GetInstance()->RenderQuad(q.get(), x, y, 0, scaleX, scale);
                }
                else
                {
                    JRenderer::GetInstance()->RenderQuad(q.get(), x + (scale * q->mWidth * 0), y, 0, scale, scale);
                }
            }
        }

        if (renderText)
        {
            font->SetColor(ARGB(255,0,0,0));
            font->DrawString(buf, x + 5, y + 5);
        }

        return; // No need to check counters on The Ring.
    }

    for (size_t t = 0; t < card->counters->counters.size(); t++)
    {
        Counter * c = card->counters->counters[t];

        if (!c || c->nb <= 0)
            continue;

        char buf[512];
        bool renderText = true;
        string gfx = "";
        //TODO cache the gfx fetch results?
        if (c->name.size()) 
        {
            if (c->nb < 6) //we only render a counter's specific quad if there are 5 counters of this type or less. Otherwise we will use the generic one
            {
                if (counterGraphics.find(c->name) == counterGraphics.end())
                {
                    string gfxRelativeName = "counters/";
                    gfxRelativeName.append(c->name);
                    gfxRelativeName.append(".png");
                    string _gfx = WResourceManager::Instance()->graphicsFile(gfxRelativeName);
                    if (!fileExists(_gfx.c_str()))
                        _gfx = "";
                    counterGraphics[c->name] = _gfx;
                }
                gfx = counterGraphics[c->name];
                if (gfx.size())
                    renderText = false;
            }

            if (renderText)
            {
                std::string s = c->name;
                s[0] = toupper(s[0]);
                sprintf(buf, _("%s: %i").c_str(), s.c_str(), c->nb);
            }
        }
        else
        {
            sprintf(buf, _("%s%i/%s%i").c_str(), ((c->power > 0) ? "+": ""), c->power * c->nb, ((c->toughness > 0) ? "+": ""),c->toughness* c->nb);
        }

        if (!gfx.size())
        {
            gfx = "counters/default.png";
        }
        
        float x = pos.actX + (22 - BigWidth / 2) * pos.actZ;
        float y =  pos.actY + (-BigHeight / 2 + 80 + 11 * i + 21 * t) * pos.actZ;
        if (y > pos.actY + 105) 
        {
           y =  (-BigHeight / 2 + 80 + 11 * i) * pos.actZ + (y - 105 - 21);
           x +=  (BigWidth / 2) * pos.actZ;
        }

        if (gfx.size())
        {
            JQuadPtr q = WResourceManager::Instance()->RetrieveTempQuad(gfx);

            if (q.get() && q->mTex)
            {
                float scale = 20.f / q->mHeight;
                if (renderText)
                {
                    float scaleX = (font->GetStringWidth(buf) + 20) / q->mWidth;
                    JRenderer::GetInstance()->RenderQuad(q.get(), x, y, 0, scaleX, scale);
                }
                else
                {
                    for (int j = 0; j < c->nb; ++j)
                    {
                        JRenderer::GetInstance()->RenderQuad(q.get(), x + (scale * q->mWidth * j), y, 0, scale, scale);
                    }
                }
            }
        }

        if (renderText)
        {
            font->SetColor(ARGB(255,0,0,0));
            font->DrawString(buf, x + 5, y + 5);
        }
    }

}

//The cards a mutated or augmented creature is made of. The top card (the host, for augment) keeps
//the battlefield identity; the others sit under it as "Mutated" components linked by
//parentCards/childrenCards. Focusing either the top card or a component lists the whole pile.
vector<string> CardGui::componentLines(MTGCardInstance * card)
{
    vector<string> lines;
    if (!card)
        return lines;
    MTGCardInstance * top = card;
    //a component: show the pile of the creature it belongs to
    if (card->mutation && card->parentCards.size() && card->hasType("mutated"))
        top = card->parentCards[0];
    if (!top)
        return lines;
    vector<MTGCardInstance *> parts;
    for (size_t i = 0; i < top->childrenCards.size(); ++i)
    {
        MTGCardInstance * c = top->childrenCards[i];
        if (!c || !c->mutation || !c->hasType("mutated"))
            continue;
        bool linked = false;
        for (size_t j = 0; j < c->parentCards.size(); ++j)
            if (c->parentCards[j] == top)
                linked = true;
        if (linked)
            parts.push_back(c);
    }
    if (!parts.size())
        return lines;
    bool augmented = false;
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i]->has(Constants::AUGMENT))
            augmented = true;
    if (augmented)
    {
        //the host keeps its own object; its printed name is the model's
        string hostName = (top->model && top->model->data) ? top->model->data->name : top->name;
        lines.push_back(_("Combined creature:"));
        lines.push_back(string("  ") + hostName + _(" (host)"));
        for (size_t i = 0; i < parts.size(); ++i)
        {
            string n = (parts[i]->model && parts[i]->model->data) ? parts[i]->model->data->name : parts[i]->name;
            lines.push_back(string("  ") + n + (parts[i]->has(Constants::AUGMENT) ? _(" (augment)") : ""));
        }
    }
    else
    {
        lines.push_back(_("Mutated pile:"));
        lines.push_back(string("  ") + top->name + _(" (top)"));
        for (size_t i = 0; i < parts.size(); ++i)
            lines.push_back(string("  ") + parts[i]->name);
    }
    return lines;
}

void CardGui::RenderComponentsBig(MTGCard * mtgcard, const Pos& pos)
{
    MTGCardInstance * card = dynamic_cast<MTGCardInstance*>(mtgcard);
    if (!card || !card->getObserver())
        return;
    if (!card->getObserver()->isInPlay(card))
        return;
    vector<string> lines = componentLines(card);
    if (!lines.size())
        return;

    JRenderer * renderer = JRenderer::GetInstance();
    WFont * font = WResourceManager::Instance()->GetWFont(Fonts::MAIN_FONT);
    const float oldFontScale = font->GetScale();
    font->SetScale(DEFAULT_MAIN_FONT_SCALE * 0.85f * pos.actZ);
    const float lineH = font->GetHeight() * font->GetScale();
    const float pad = 3.f * pos.actZ;
    float w = 0;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        float lw = font->GetStringWidth(lines[i].c_str());
        if (lw > w)
            w = lw;
    }
    const float maxW = (BigWidth - 16) * pos.actZ;
    if (w > maxW)
        w = maxW;
    const float boxW = w + 2 * pad;
    const float boxH = lineH * lines.size() + 2 * pad;
    //across the bottom of the card, over the text box, clear of the power/toughness corner
    float x = pos.actX + (-BigWidth / 2 + 8) * pos.actZ;
    float y = pos.actY + (BigHeight / 2 - 26) * pos.actZ - boxH;
    renderer->FillRoundRect(x, y, boxW, boxH, 2.f * pos.actZ, ARGB((int)(pos.actA * 0.85f), 10, 10, 40));
    renderer->DrawRoundRect(x, y, boxW, boxH, 2.f * pos.actZ, ARGB((int)pos.actA, 120, 140, 255));
    for (size_t i = 0; i < lines.size(); ++i)
    {
        font->SetColor(i == 0 ? ARGB((int)pos.actA, 160, 180, 255) : ARGB((int)pos.actA, 245, 245, 250));
        font->DrawString(lines[i].c_str(), x + pad, y + pad + i * lineH);
    }
    font->SetScale(oldFontScale);
}

void CardGui::RenderAbilityIconsBig(MTGCard * mtgcard, const Pos& pos)
{
    // Only in-play card instances carry a live ability set (basicAbilities is rebuilt
    // as auras/equipment/lords/counters change), so this reflects *current* abilities,
    // including granted ones -- which is the whole point of the feature.
    MTGCardInstance * card = dynamic_cast<MTGCardInstance*>(mtgcard);
    if (!card)
        return;
    // Emblems and effect markers (No Prevention, Insult, ...) are carrier tokens with
    // shroud and indestructible only to keep them safe; their picture already says what
    // they do, so keyword badges on them were noise (John, scenario 184, 2026-11-26).
    if (card->hasType(Subtypes::TYPE_EMBLEM))
        return;

    // Curated evergreen keywords, in display order. `id` is the Constants basic-ability
    // index; `icon` is looked up as Res/graphics/keywords/<icon>.png (absent by default,
    // which is deliberate -- see #31 on the WotC-artwork licensing question); `badge` is
    // the copyright-free two-letter fallback drawn with the main font. Two letters because
    // single initials collide (Flying/First strike/Flash, Deathtouch/Defender/Double strike).
    // `warn` marks a non-keyword alert badge (currently only MISSING) so it can be
    // tinted red instead of the neutral keyword styling.
    struct KeywordIcon { int id; const char* icon; const char* badge; bool warn; };
    static const KeywordIcon kKeywords[] = {
        // Listed first so it is never crowded out by the maxIcons cap, and is the
        // first thing read. Ships with no artwork: the letter badge is the whole point.
        { Constants::MISSING,        "missing",        "!?", true  },
        { Constants::FLYING,         "flying",         "FL", false },
        { Constants::FIRSTSTRIKE,    "firststrike",    "FS" , false },
        { Constants::DOUBLESTRIKE,   "doublestrike",   "DS" , false },
        { Constants::DEATHTOUCH,     "deathtouch",     "DT" , false },
        { Constants::TRAMPLE,        "trample",        "TR" , false },
        { Constants::LIFELINK,       "lifelink",       "LL" , false },
        { Constants::VIGILANCE,      "vigilance",      "VG" , false },
        { Constants::MENACE,         "menace",         "MN" , false },
        { Constants::INTIMIDATE,     "intimidate",     "IT" , false },
        { Constants::REACH,          "reach",          "RC" , false },
        { Constants::HASTE,          "haste",          "HS" , false },
        { Constants::FLASH,          "flash",          "FH" , false },
        { Constants::DEFENDER,       "defender",       "DF" , false },
        { Constants::HEXPROOF,       "hexproof",       "HX" , false },
        { Constants::SHROUD,         "shroud",         "SH" , false },
        { Constants::INDESTRUCTIBLE, "indestructible", "ID" , false },
        { Constants::FEAR,           "fear",           "FE" , false },
        { Constants::UNBLOCKABLE,    "unblockable",    "UB" , false },
        { Constants::CHANGELING,     "changeling",     "CH" , false },
        { Constants::INFECT,         "infect",         "IF" , false },
        { Constants::WITHER,         "wither",         "WI" , false },
    };
    static const int kNumKeywords = (int)(sizeof(kKeywords) / sizeof(kKeywords[0]));

    JRenderer * renderer = JRenderer::GetInstance();
    // Use MAIN_FONT. In a Latin build this *is* the single-byte "simon" font (the companion
    // at MAIN_FONT+kSingleByteFontOffset only exists for CJK, so fetching that id directly
    // returns null and crashes). GetStringWidth() delegates to the ASCII glyphs with scale
    // applied either way, so box sizing from these metrics is correct.
    WFont * font = WResourceManager::Instance()->GetWFont(Fonts::MAIN_FONT);
    // Shared singleton; save/restore its scale so our badge text doesn't affect other text.
    const float oldFontScale = font->GetScale();

    font->SetScale(DEFAULT_MAIN_FONT_SCALE * 0.9f * pos.actZ);
    font->SetColor(ARGB((int)pos.actA, 245, 245, 250));

    // Each box is sized from the actual text metrics (+ padding), so the two-letter badge
    // is always snugly framed and centred. Column down the left edge, below the title bar
    // (over the art) in the BigWidth/BigHeight (200x285) reference frame scaled by actZ.
    const float padX  = 3.f * pos.actZ;
    const float padY  = 2.f * pos.actZ;
    const float gapY  = 3.f * pos.actZ;
    // GetStringWidth() is scaled but GetHeight() returns the *unscaled* line height, so the
    // real rendered glyph height is GetHeight() * GetScale(). Use that or the box is too
    // tall and the text rides up to the top-left instead of sitting centred.
    const float textH = font->GetHeight() * font->GetScale();
    const float bh    = textH + 2.f * padY;
    // One box size for every badge, icon or letters. Every badge string is two
    // characters, so sizing from a representative pair keeps them all identical.
    const float boxW  = font->GetStringWidth("!?") + 2.f * padX;
    const float stepY = bh + gapY;
    const int   maxIcons = 12;
    float x  = pos.actX + (-BigWidth / 2 + 8) * pos.actZ;
    float y0 = pos.actY + (-BigHeight / 2 + 46) * pos.actZ;

    int shown = 0;
    for (int k = 0; k < kNumKeywords && shown < maxIcons; ++k)
    {
        if (!card->has(kKeywords[k].id))
            continue;

        float y = y0 + shown * stepY;

        // Optional user-supplied icon; cached path ("" == not present -> letter badge).
        const string keyName = kKeywords[k].icon;
        if (keywordGraphics.find(keyName) == keywordGraphics.end())
        {
            string rel = "keywords/";
            rel.append(keyName);
            rel.append(".png");
            string _gfx = WResourceManager::Instance()->graphicsFile(rel);
            if (!fileExists(_gfx.c_str()))
                _gfx = "";
            keywordGraphics[keyName] = _gfx;
        }
        const string& gfx = keywordGraphics[keyName];

        if (gfx.size())
        {
            JQuadPtr q = WResourceManager::Instance()->RetrieveTempQuad(gfx);
            // mWidth/mHeight are guarded: a cache miss or a malformed PNG can hand back
            // a 0-sized quad, and dividing by it produced an inf scale (renderer crash).
            if (q.get() && q->mTex && q->mWidth > 0 && q->mHeight > 0)
            {
                // Stretch to the SAME box every badge uses, so icon and letter badges are
                // visually identical in size (they were not: the icon was scaled to bh but
                // laid out from its own origin, giving a smaller box than the text badge).
                q->SetColor(ARGB((int)pos.actA, 255, 255, 255));
                renderer->RenderQuad(q.get(), x, y, 0, boxW / q->mWidth, bh / q->mHeight);
                q->SetColor(ARGB(255, 255, 255, 255)); // shared quad: restore
            }
        }
        else
        {
            const float bw = boxW;
            const bool warn = kKeywords[k].warn;
            renderer->FillRoundRect(x, y, bw, bh, 2.f * pos.actZ,
                warn ? ARGB((int)(pos.actA * 0.85f), 120, 20, 20) : ARGB((int)(pos.actA * 0.7f), 15, 15, 22));
            renderer->DrawRoundRect(x, y, bw, bh, 2.f * pos.actZ,
                warn ? ARGB((int)pos.actA, 255, 190, 190) : ARGB((int)pos.actA, 225, 225, 232));
            // box == text + padding on all sides, so a padded top-left draw is centred
            font->DrawString(kKeywords[k].badge, x + padX, y + padY);
        }

        ++shown;
    }

    // A face-down disguised card has ward from its facedown side, which is a triggered ability
    // (the _WARDn_ macro), not a basic ability, and its own card text is hidden. "W2" = ward {2}.
    int ward = card->faceDownWard();
    if (ward > 0 && ward < 10 && FaceDown(card) && shown < maxIcons)
    {
        char badge[3] = { 'W', (char)('0' + ward), 0 };
        float y = y0 + shown * stepY;
        renderer->FillRoundRect(x, y, boxW, bh, 2.f * pos.actZ, ARGB((int)(pos.actA * 0.7f), 15, 15, 22));
        renderer->DrawRoundRect(x, y, boxW, bh, 2.f * pos.actZ, ARGB((int)pos.actA, 225, 225, 232));
        font->DrawString(badge, x + padX, y + padY);
        ++shown;
    }

    font->SetScale(oldFontScale);
}

MTGCardInstance* CardView::getCard()
{
    return card;
}

TransientCardView::TransientCardView(MTGCardInstance* card, float x, float y)
    : CardGui(card, x, y)
{
}

TransientCardView::TransientCardView(MTGCardInstance* card, const Pos& ref)
    : CardGui(card, ref)
{
}
;

ostream& CardView::toString(ostream& out) const
{
    return (CardGui::toString(out) << " : CardView ::: card : " << card << ";  actX,actY : " << actX << "," << actY << "; t : "
        << t << " ; actT : " << actT);
}
ostream& CardGui::toString(ostream& out) const
{
    return (out << "CardGui ::: x,y " << x << "," << y);
}


SimpleCardEffectRotate::SimpleCardEffectRotate(float rotation): mRotation(rotation)
{
}
    
void SimpleCardEffectRotate::doEffect(Pos * card)
{
    card->t = mRotation;
}

void SimpleCardEffectRotate::undoEffect(Pos * card)
{
    card->t = 0;
}

SimpleCardEffectMask::SimpleCardEffectMask(PIXEL_TYPE mask): mMask(mask)
{
}
    
void SimpleCardEffectMask::doEffect(Pos * card)
{
    card->mask = mMask;
}

void SimpleCardEffectMask::undoEffect(Pos * card)
{
    card->mask = 0;
}

