#include "PrecompiledHeader.h"
#include "DeckEditorMenu.h"
#include "DeckDataWrapper.h"
#include "DeckStats.h"
#include "JTypes.h"
#include "GameApp.h"
#include <iomanip>
#include "Translate.h"
#include "MenuSheet.h"
#include "DeckMenuItem.h"

DeckEditorMenu::DeckEditorMenu(int id, JGuiListener* listener, int fontId, const string& _title, DeckDataWrapper *_selectedDeck, StatsWrapper *stats) :
    DeckMenu(id, listener, fontId, _title), selectedDeck(_selectedDeck), stw(stats)
{
#if !defined (PSP)
    //Now it's possibile to randomly use up to 10 background images for deck editor selection (if random index is 0, it will be rendered the default "menubgdeckeditor.jpg" image).
    ostringstream bgFilename;
    char temp[4096];
    sprintf(temp, "menubgdeckeditor%i", std::rand() % 10);
    backgroundName.assign(temp);
    bgFilename << backgroundName << ".jpg";
    JQuadPtr background = WResourceManager::Instance()->RetrieveTempQuad(bgFilename.str(), TEXTURE_SUB_5551);
    if (!background.get()){
        backgroundName = "menubgdeckeditor"; //Fallback to default background image for deck editor selection.
    }
#else
    backgroundName = "menubgdeckeditor";
#endif

    mShowDetailsScreen = false;
    deckTitle = selectedDeck ? selectedDeck->parent->meta_name : "";

    mX = 123;
    mY = 70;
    starsOffsetX = 50;

    //titleX = 110; // center point in title box
    if(selectedDeck)
    {
#if defined PSP
        titleX = (SCREEN_WIDTH_F/2.f) + 10;
#else
        titleX = (SCREEN_WIDTH_F/2.f);
#endif
        titleY = 13;
    }
    else
    {
        titleX = SCREEN_WIDTH_F/6.5f; // center point in title box
        titleY = 25;
    }
    titleWidth = 180; // width of inner box of title

    descX = 275;
    descY = 80;
    descHeight = 154;
    descWidth = 175;

    statsHeight = 50;
    statsWidth = 185;
    statsX = 280;
    statsY = 12;

    avatarX = 222;
    avatarY = 8;

    float scrollerWidth = 80;
    SAFE_DELETE(mScroller); // need to delete the scroller init in the base class
    mScroller = NEW VerticalTextScroller(Fonts::MAIN_FONT, 40, 230, scrollerWidth, 100);

}

void DeckEditorMenu::Render()
{
    DeckMenu::Render();
}

//In the deck editor's own menu the info panel shows the deck being edited: its name, its numbers, then what the entry does
void DeckEditorMenu::renderInfo(DeckMenuItem * item)
{
    if (!stw || !selectedDeck)
    {
        DeckMenu::renderInfo(item);
        return;
    }
    MenuSheet::info(deckTitle.size() ? deckTitle : item->getText(), deckStatistics(), _(item->getDescription()));
}

string DeckEditorMenu::deckStatistics()
{
    ostringstream s;
    const int colours[] = { Constants::MTG_COLOR_WHITE, Constants::MTG_COLOR_BLUE, Constants::MTG_COLOR_BLACK,
            Constants::MTG_COLOR_RED, Constants::MTG_COLOR_GREEN, Constants::MTG_COLOR_ARTIFACT };
    const char * letters[] = { "W", "U", "B", "R", "G", "A" };
    s << _("Cards: ") << stw->cardCount << "   " << _("Sideboard: ") << selectedDeck->parent->Sideboard.size() << endl;
    s << _("Creatures: ") << stw->countCreatures << "   " << _("Enchantments: ") << stw->countEnchantments << endl;
    s << _("Instants: ") << stw->countInstants << "   " << _("Sorceries: ") << stw->countSorceries << endl;
    s << _("Lands: ");
    for (int i = 0; i < 6; ++i)
        s << letters[i] << " " << stw->countLandsPerColor[colours[i]] + stw->countBasicLandsPerColor[colours[i]] << "  ";
    s << endl << _("Colours: ");
    for (int i = 0; i < 6; ++i)
        s << letters[i] << " " << selectedDeck->getCount(colours[i]) << "  ";
    s << endl << _("Average cost: ") << setprecision(2) << stw->avgManaCost << "   " << _("Creature: ") << setprecision(2)
            << stw->avgCreatureCost;
    return s.str();
}

DeckEditorMenu::~DeckEditorMenu()
{
    SAFE_DELETE( mScroller );
}
