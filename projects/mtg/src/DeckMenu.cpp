#include "PrecompiledHeader.h"

#include "DeckMenu.h"
#include "DeckMenuItem.h"
#include "DeckMetaData.h"
#include "DeckManager.h"
#include "InteractiveButton.h"
#include "JTypes.h"
#include "GameApp.h"
#include "Translate.h"
#include "TextScroller.h"
#include "Tasks.h"
#include "MenuSheet.h"

#include <iomanip>

namespace DeckMenuConst
{
    const float kVerticalMargin = 16;
    const float kHorizontalMargin = 20;
    const float kLineHeight = 25;
    const float kDescriptionVerticalBoxPadding = -5;
    const float kDescriptionHorizontalBoxPadding = 5;
    
    const float kVerticalScrollSpeed = 7.0f;

    const int DETAILED_INFO_THRESHOLD = 20;
    const int kDetailedInfoButtonId = 10000;
}

hgeParticleSystem* DeckMenu::stars = NULL;

//
//  For the additional info window, maximum characters per line is roughly 30 characters across.
//  TODO:        
//    *** Need to make this configurable in a file somewhere to allow for class reuse

DeckMenu::DeckMenu(int id, JGuiListener* listener, int fontId, const string _title, const int&, bool showDetailsOverride, bool chooseOpponent) :
JGuiController(JGE::GetInstance(), id, listener), fontId(fontId), mShowDetailsScreen( showDetailsOverride )
{

    backgroundName = "DeckMenuBackdrop";
    mAlwaysShowDetailsButton = false;
    mSelectedDeck = NULL;
    mY = 50;
    mWidth = 176;
    mX = 115;

    titleX = 110; // center point in title box
    titleY = 15;
    titleWidth = 180; // width of inner box of title

    descX = 260 + DeckMenuConst::kDescriptionHorizontalBoxPadding;
    descY = 100 + DeckMenuConst::kDescriptionVerticalBoxPadding;
    descHeight = 145;
    descWidth = 195;

    detailedInfoBoxX = 400;
    detailedInfoBoxY = 235;
    starsOffsetX = 50;

    statsX = 300;
    statsY = 15;
    statsHeight = 50;
    statsWidth = 227;

    avatarX = 232;
    avatarY = 11;

    menuInitialized = false;

    float scrollerWidth = 200.0f;
    float scrollerHeight = 28.0f;
    mScroller = NEW VerticalTextScroller(Fonts::MAIN_FONT, 14, 235, scrollerWidth, scrollerHeight, DeckMenuConst::kVerticalScrollSpeed);

    mAutoTranslate = true;
    maxItems = MenuSheet::kRows;
    mHeight = 2 * DeckMenuConst::kVerticalMargin + (maxItems * DeckMenuConst::kLineHeight);

    // we want to cap the deck titles to 15 characters to avoid overflowing deck names
    title = _(_title);
    displayTitle = title;
    mFont = WResourceManager::Instance()->GetWFont(fontId);

    startId = 0;
    selectionT = 0;
    timeOpen = 0;
    mClosed = false;
    isOpponent = chooseOpponent;

    if (mFont->GetStringWidth(title.c_str()) > titleWidth)
        titleFontScale = SCALE_SHRINK;
    else
        titleFontScale = SCALE_NORMAL;

    mSelectionTargetY = selectionY = MenuSheet::rowY(0);

    if (NULL == stars)
        stars = NEW hgeParticleSystem(WResourceManager::Instance()->RetrievePSI("stars.psi", WResourceManager::Instance()->GetQuad("stars").get()));
    stars->FireAt(mX, mY);
    
    const string detailedInfoString = _("info");
    WFont *descriptionFont = WResourceManager::Instance()->GetWFont(Fonts::MAIN_FONT);

    float stringWidth = descriptionFont->GetStringWidth(detailedInfoString.c_str());
    float boxStartX = detailedInfoBoxX - stringWidth / 2 + 20;
    //dismiss button?
#if defined PSP   
    dismissButton = NEW InteractiveButton( this, DeckMenuConst::kDetailedInfoButtonId, Fonts::MAIN_FONT, detailedInfoString, boxStartX+25, detailedInfoBoxY-10.0f, JGE_BTN_CANCEL);
#else
    dismissButton = NEW InteractiveButton( this, DeckMenuConst::kDetailedInfoButtonId, Fonts::MAIN_FONT, detailedInfoString, boxStartX+30, detailedInfoBoxY+4.5f, JGE_BTN_CANCEL);
#endif
    JGuiController::Add(dismissButton, true);

    updateScroller();
}

void DeckMenu::RenderDeckManaColors()
{
    // display the deck mana colors if known
    // We only want to display the mana symbols on the game screens and not the Deck Editor screens.  
    // Need a better way to determine where/when to display the mana symbols.  Perhaps make it a property setting.
    bool displayDeckMana = backgroundName.find("DeckMenuBackdrop") != string::npos;
    // current set of coordinates puts the mana symbols to the right of the last stat info in the upper right
    // box of the deck selection screen.
    //float manaIconX = 398;
    //float manaIconY = 55;
    float manaIconX = 288;
    float manaIconY = 248;
    if (mSelectedDeck &&displayDeckMana)
    {
        string deckManaColors = mSelectedDeck->getColorIndex().c_str();
        if (deckManaColors.size() >= 6)
        {   
            // due to space constraints don't display icons for colorless mana.
            for( int colorIdx = Constants::MTG_COLOR_ARTIFACT; colorIdx < Constants::MTG_COLOR_WASTE; ++colorIdx )
            {               
                if ( (deckManaColors.at(colorIdx) == '1') != 0)
                {
                    //JRenderer::GetInstance()->FillCircle(manaIconX,manaIconY,8.5f,ARGB(240,255,255,5));
                    JRenderer::GetInstance()->RenderQuad(manaIcons[colorIdx].get(), manaIconX, manaIconY, 0, 0.6f, 0.6f);
                    manaIconX += 26;
                }
            }
        }
        else if (deckManaColors.compare("") != 0 )
            DebugTrace("Error with color index string for "<< mSelectedDeck->getName() << ". [" << deckManaColors << "].");
    }
}

void DeckMenu::RenderBackground()
{
    ostringstream bgFilename;
#if !defined (PSP)
    if(backgroundName.find("menubgdeckeditor") != string::npos) //Now it's possibile to randomly use up to 10 background images for deck editor selection.
        bgFilename << backgroundName << ".jpg";
    else
        bgFilename << backgroundName << ".png";
#else
    if(backgroundName == "menubgdeckeditor")
        bgFilename << "pspmenubgdeckeditor.jpg";
    else
        bgFilename << "pspmenubgdeckeditor.png";
#endif

    static bool loadBackground = true;
    if (loadBackground)
    {
        //Erwan 2010/07/11 the TEXTURE_SUB_5551 below is useless, JGE doesn't support it for png. I'm letting it here to avoid causing a bug, but it should be removed
        JQuadPtr background = WResourceManager::Instance()->RetrieveTempQuad(bgFilename.str(), TEXTURE_SUB_5551);
        if (background.get())
        {
            float scaleX = SCREEN_WIDTH_F / background.get()->mWidth;
            float scaleY = SCREEN_HEIGHT_F / background.get()->mHeight;
            JRenderer::GetInstance()->RenderQuad(background.get(), 0, 0,0,scaleX, scaleY);
        }
        else
            loadBackground = false;
    }
}

DeckMetaData * DeckMenu::getSelectedDeck()
{
    if (mSelectedDeck) return mSelectedDeck;

    return NULL;
}

void DeckMenu::enableDisplayDetailsOverride()
{
    mAlwaysShowDetailsButton = true;
}

bool DeckMenu::showDetailsScreen()
{
    DeckMetaData * currentMenuItem = getSelectedDeck();
    if (currentMenuItem)
    {
        if (mAlwaysShowDetailsButton) return true;
        if (mShowDetailsScreen && currentMenuItem->getVictories() > DeckMenuConst::DETAILED_INFO_THRESHOLD) return true;
    }

    return false;
}

void DeckMenu::initMenuItems()
{
    //the rows of the list on the left of the sheet (MenuSheet)
    float sY = MenuSheet::rowY(0);
    for (int i = 0; i < mCount; ++i)
    {
        float y = MenuSheet::rowY(i);
        DeckMenuItem * currentMenuItem = static_cast<DeckMenuItem*> (mObjects[i]);
        currentMenuItem->Relocate(MenuSheet::kLeft, y);
        if (currentMenuItem->hasFocus()) sY = y;
    }
    mSelectionTargetY = selectionY = sY;

#ifndef TOUCH_ENABLED
    //Grab a texture in VRAM.
    pspIconsTexture = WResourceManager::Instance()->RetrieveTexture("iconspsp.png", RETRIEVE_MANAGE);

    char buf[512];
    for (int i = 0; i < 8; i++)
    {
        sprintf(buf, "iconspsp%d", i);
        pspIcons[i] = WResourceManager::Instance()->RetrieveQuad("iconspsp.png", (float) i * 32, 0, 32, 32, buf);
        pspIcons[i]->SetHotSpot(16, 16);
    }
    dismissButton->setImage(pspIcons[5]);
#endif
}

void DeckMenu::selectRandomDeck(bool isAi)
{
    DeckManager *deckManager = DeckManager::GetInstance();
    vector<DeckMetaData *> *deckList = isAi ? deckManager->getAIDeckOrderList() : deckManager->getPlayerDeckOrderList();
    int random = rand() % (int)deckList->size();
    selectDeck( random, isAi );
}

void DeckMenu::selectDeck(int deckId, bool isAi)
{
    DeckManager *deckManager = DeckManager::GetInstance();
    vector<DeckMetaData *> *deckList = isAi ? deckManager->getAIDeckOrderList() : deckManager->getPlayerDeckOrderList();
    mSelectedDeck = deckList->at(deckId);
}

//The picture of the deck under the cursor (an opponent's portrait, the avatar of the player's deck), its name, its record,
//its colours and its text, in the info panel on the right of the sheet
void DeckMenu::renderInfo(DeckMenuItem * item)
{
    using namespace PanelLook;
    JRenderer * renderer = JRenderer::GetInstance();
    const string text = _(item->getDescription());
    DeckMetaData * deck = item->getMetaData();
    if (!deck)
    {
        MenuSheet::info(item->getText(), "", text);
        return;
    }
    if (!deck->mStatsLoaded)
        deck->LoadStats();
    const float x = MenuSheet::kInfoX + 12, y = MenuSheet::kTop + 12;
    const float pictureWidth = 56, pictureHeight = 78;
    JQuadPtr quad;
    const string avatar = item->getImageFilename();
    if (avatar.size())
        quad = WResourceManager::Instance()->RetrieveTempQuad(avatar, TEXTURE_SUB_AVATAR);
    if (quad.get())
    {
        quad->SetHFlip(item->getText() == "Evil Twin");
        renderer->RenderQuad(quad.get(), x, y, 0, pictureWidth / quad->mWidth, pictureHeight / quad->mHeight);
        quad->SetHFlip(false);
    }
    else
        renderer->FillRect(x, y, pictureWidth, pictureHeight, SCREEN_COLOR(255, 24, 24, 29));
    renderer->DrawRect(x, y, pictureWidth, pictureHeight, SCREEN_COLOR(200, 3, 3, 3));

    const float textX = x + 70, width = MenuSheet::kInfoWidth - 94;
    write(item->getText(), textX, y, 1.4f, gold(), JGETEXT_LEFT, width);
    float line = y + 23;
    if (deck->mIsAI)
    {
        write(_(deck->getDifficultyString()), textX, line, 1.05f, white(), JGETEXT_LEFT, width);
        line += 16;
    }
    char record[64];
    if (deck->getGamesPlayed())
        sprintf(record, "%s %i / %i", _("Won").c_str(), deck->getVictories(), deck->getGamesPlayed());
    else
        sprintf(record, "%s", _("Not played yet").c_str());
    write(record, textX, line, 1.05f, grey(), JGETEXT_LEFT, width);

    const string colours = deck->getColorIndex();
    float manaX = textX;
    if (colours.size() >= 6)
        for (int i = Constants::MTG_COLOR_ARTIFACT; i < Constants::MTG_COLOR_WASTE; ++i)
            if (colours[i] == '1')
            {
                renderer->RenderQuad(manaIcons[i].get(), manaX + 7, line + 25, 0, 0.45f, 0.45f);
                manaX += 17;
            }
    renderer->FillRect(x, y + 86, MenuSheet::kInfoWidth - 24, 1, SCREEN_COLOR(160, 92, 84, 66));
    paragraph(text, x, y + 94, MenuSheet::kInfoWidth - 24);
}

//The sheet of the new menus (MenuSheet): the title, the list on the left, the entry under the cursor on the right,
//what the buttons do at the bottom
void DeckMenu::Render()
{
    if (!menuInitialized)
    {
        initMenuItems();
        timeOpen = 0;
        menuInitialized = true;
    }
    MenuSheet::background();
    char place[24] = "";
    if (mCount > maxItems)
        sprintf(place, "%i / %i", mCurr + 1, mCount);
    MenuSheet::title(title, place);

    MenuSheet::panel();
    DeckMenuItem::setYOffset(-MenuSheet::kRow * startId); //where a click finds the rows
    MenuSheet::highlight(selectionY - MenuSheet::kRow * startId);
    for (int i = startId; i < startId + maxItems && i < mCount; ++i)
    {
        DeckMenuItem * item = static_cast<DeckMenuItem*> (mObjects[i]);
        DeckMetaData * deck = item->getMetaData();
        if (deck && !deck->mStatsLoaded)
            deck->LoadStats();
        MenuSheet::row(item->getText(), item->getY() - MenuSheet::kRow * startId, item->hasFocus(),
                deck && !deck->getGamesPlayed() ? _("new") : "");
    }
    MenuSheet::scrollbar(startId, mCount);

    MenuSheet::infoPanel();
    MenuSheet::Hints hints;
    dismissButton->setIsSelectionValid(false);
    if (mCurr < mCount)
    {
        DeckMenuItem * item = static_cast<DeckMenuItem*> (mObjects[mCurr]);
        mSelectedDeck = item->getMetaData();
        renderInfo(item);
        hints.add(JGE_BTN_OK, _("Choose"));
        if (showDetailsScreen())
        {
            dismissButton->setIsSelectionValid(true);
            hints.add(JGE_BTN_CANCEL, _("Details"));
        }
    }
}

void DeckMenu::Update(float dt)
{
    JGuiController::Update(dt);
    
    if (mCurr > startId + maxItems - 1)
        startId = mCurr - maxItems + 1;
    else if (mCurr < startId) 
        startId = mCurr;

    stars->Update(dt);
    selectionT += 3 * dt;
    selectionY += (mSelectionTargetY - selectionY) * 8 * dt;

    float starsX = starsOffsetX + ((mWidth - 2 * DeckMenuConst::kHorizontalMargin) * (1 + cos(selectionT)) / 2);
    float starsY = selectionY + 5 * cos(selectionT * 2.35f) + DeckMenuConst::kLineHeight / 2 - DeckMenuConst::kLineHeight * startId;
    stars->MoveTo(starsX, starsY);
    
    // 
    
    if (timeOpen < 0)
    {
        timeOpen += dt * 10;
        if (timeOpen >= 0)
        {
            timeOpen = 0;
            mClosed = true;
            stars->FireAt(mX, mY);
        }
    }
    else
    {
        mClosed = false;
        timeOpen += dt * 10;
    }
    if (mScroller) 
        mScroller->Update(dt);
    
}

void DeckMenu::Add(int id, const string& text, const string& desc, bool forceFocus, DeckMetaData * deckMetaData)
{
    DeckMenuItem * menuItem = NEW DeckMenuItem(this, id, fontId, text, MenuSheet::kLeft,
            MenuSheet::rowY(mCount), (mCount == 0), mAutoTranslate, deckMetaData);
    const char * found = Translator::GetInstance()->deckValues.find(text);
    string deckDescription = "";
    
    if (found) //translate decks desc
        deckDescription = found;
    else
        deckDescription = deckMetaData ? deckMetaData->getDescription() : desc;

    if(deckMetaData && deckMetaData->isCommanderDeck())
        deckDescription = deckDescription + " (" + _("CMD") + ")"; // It will show a CMD suffix for Commander Decks.

    menuItem->setDescription(deckDescription);

    JGuiController::Add(menuItem);
    if (mCount <= maxItems) mHeight += DeckMenuConst::kLineHeight;

    if (forceFocus)
    {
        mObjects[mCurr]->Leaving(JGE_BTN_DOWN);
        mCurr = mCount - 1;
        menuItem->Entering();
    }
}

void DeckMenu::updateScroller()
{
    // add all the items from the Tasks db.
    TaskList taskList;
    mScroller->Reset();

    for (vector<Task*>::iterator it = taskList.tasks.begin(); it != taskList.tasks.end(); it++)
    {
        ostringstream taskDescription;
        taskDescription << "Credits: " << setw(4) << (*it)->getReward() << " / "
            << "Days Left: " << (*it)->getExpiration() << endl 
            << (*it)->getDesc() << endl << endl;
        mScroller->Add(taskDescription.str());
    }
    
}

void DeckMenu::Close()
{
    timeOpen = -1.0;
    stars->Stop(true);
}

void DeckMenu::destroy()
{
    SAFE_DELETE(DeckMenu::stars);
}

DeckMenu::~DeckMenu()
{
    WResourceManager::Instance()->Release(pspIconsTexture);
    SAFE_DELETE(mScroller);
    dismissButton = NULL;
}
