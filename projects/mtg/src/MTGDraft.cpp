#include "PrecompiledHeader.h"

#include <algorithm>
#include <cctype>

#include "MTGDraft.h"
#include "MTGDeck.h"
#include "MTGCard.h"
#include "CardPrimitive.h"
#include "ManaCostHybrid.h"
#include "WDataSrc.h"
#include "MTGPack.h"
#include "MTGDefinitions.h"
#include "DebugRoutines.h"
#include "JFileSystem.h"
#ifdef TESTSUITE
#include "GameOptions.h"
#endif

DraftSeat::DraftSeat(int seatId, bool isBot, MTGAllCards* database) :
    mSeatId(seatId), mIsBot(isBot), mTotalPicks(0)
{
    mPool = NEW MTGDeck(database);
}

DraftSeat::~DraftSeat()
{
    SAFE_DELETE(mPool);
}

void DraftSeat::recordPick(MTGCard* card)
{
    if (!card || !card->data)
        return;

    mPool->add(card);
    mTotalPicks++;

    for (int c = Constants::MTG_COLOR_GREEN; c <= Constants::MTG_COLOR_WHITE; c++)
    {
        if (card->data->hasColor(c))
            mColorPickCounts[c]++;
    }
}

int DraftSeat::getColorPickCount(int mtgColor) const
{
    std::map<int, int>::const_iterator it = mColorPickCounts.find(mtgColor);
    return it == mColorPickCounts.end() ? 0 : it->second;
}

void DraftSeat::getTopColors(int& first, int& second) const
{
    first = -1;
    second = -1;
    int firstCount = 0, secondCount = 0;

    for (std::map<int, int>::const_iterator it = mColorPickCounts.begin(); it != mColorPickCounts.end(); ++it)
    {
        if (it->second > firstCount)
        {
            second = first;
            secondCount = firstCount;
            first = it->first;
            firstCount = it->second;
        }
        else if (it->second > secondCount)
        {
            second = it->first;
            secondCount = it->second;
        }
    }
}

//How bots value cards, and how a drafted pool becomes a deck: upstream #1211 (Draft.cpp, DraftBrain), fitted onto
//this draft. A card is judged by what its rules do (body for its cost, evasion, removal), plus a learned correction
//for the cards of upstream's draft sets; bots settle on two colours, and decks follow a mana curve.
namespace
{
    struct Learned
    {
        int id;
        signed char value;
    };
    const Learned kLearned[] = {
#include "DraftTable.inc"
        { 0, 0 }
    };
    const int kLearnedCount = sizeof(kLearned) / sizeof(kLearned[0]) - 1;

    const int kCurve[8] = { 1, 2, 6, 5, 4, 3, 2, 1 }; //how many cards of each cost a deck likes to have
    const int kSettledAt = 12; //picks after which a bot keeps to its two colours
    const int kCreatures = 16; //creatures a deck wants
    const int kTaste = 4; //how much two bots may differ about a card

    bool has(const string& text, const char * what)
    {
        return text.find(what) != string::npos;
    }

    //The highest number after "what": "damage:3" -> 3. An X counts as 4
    int amount(const string& text, const char * what)
    {
        int most = 0;
        const size_t length = strlen(what);
        for (size_t at = text.find(what); at != string::npos; at = text.find(what, at + length))
        {
            const char next = at + length < text.size() ? text[at + length] : 0;
            const int value = isdigit((unsigned char) next) ? atoi(text.c_str() + at + length) : next == 'x' ? 4 : 1;
            if (value > most) most = value;
        }
        return most;
    }

    //What a card does, as the game reads it, in small letters
    string rulesOf(MTGCard * card)
    {
        string text = "target(" + card->data->spellTargetType + ")\n" + card->data->magicText;
        std::transform(text.begin(), text.end(), text.begin(), ::tolower);
        return text;
    }

    bool hitsCreatures(const string& text)
    {
        return has(text, "target(creature") || has(text, "target(anytarget") || has(text, "target(other creature")
            || has(text, "target(*[creature") || has(text, "target(<1>creature") || has(text, "target(<2>creature")
            || has(text, "target(<upto:1>creature") || has(text, "target(<upto:2>creature") || has(text, "target(creature,player");
    }

    int lowest(int a, int b) { return a < b ? a : b; }
    int highest(int a, int b) { return a > b ? a : b; }

    //How well it gets rid of a creature: 0 not at all, 10 for good
    int killing(const string& text)
    {
        if (!hitsCreatures(text))
            return has(text, "all(creature") && (has(text, "destroy") || has(text, "damage:") || has(text, "bury")) ? 7 : 0;
        if (has(text, "|mybattlefield)") && !has(text, "|opponentbattlefield)") && !has(text, "fight"))
            return 0;
        if (has(text, "destroy") || has(text, "bury") || has(text, "moveto(exile)") || has(text, "moveto(removedfromgame)"))
            return 10;
        if (has(text, "damage:"))
            return lowest(10, 3 + 2 * amount(text, "damage:"));
        if (has(text, "cantattack") || has(text, "doesnotuntap") || has(text, "cantuntap"))
            return 8;
        if (has(text, "fight") || has(text, "dynamicability"))
            return 7;
        if (has(text, "-3/-3") || has(text, "-4/-4") || has(text, "-5/-5") || has(text, "-x/-x"))
            return 9;
        if (has(text, "-2/-2"))
            return 7;
        if (has(text, "-1/-1"))
            return 4;
        if (has(text, "moveto(myhand)") || has(text, "moveto(ownerhand)") || has(text, "moveto(hand)"))
            return 3;
        return 0;
    }

    int costOf(MTGCard * card)
    {
        return card->data->getManaCost()->getConvertedCost();
    }

    bool isCreature(MTGCard * card)
    {
        return card->data->isCreature();
    }

    //A fixed number for a seat and a card: two bots never see quite the same card
    int taste(unsigned int a, unsigned int b)
    {
        unsigned int h = a * 2654435761u ^ (b * 40503u + 977u);
        h ^= h >> 13;
        h *= 1274126177u;
        return (int) ((h >> 16) & 0x7fff);
    }

    //Can it be cast with these two colours (colourless and hybrid cards can)
    bool fits(MTGCard * card, int one, int two)
    {
        ManaCost * cost = card->data->getManaCost();
        for (int i = Constants::MTG_COLOR_GREEN; i <= Constants::MTG_COLOR_WHITE; ++i)
            if (i != one && i != two && cost->getCost(i) > 0)
                return false;
        for (unsigned int i = 0; ManaCostHybrid * hybrid = cost->getHybridCost(i); ++i)
            if (hybrid->color1 != one && hybrid->color1 != two && hybrid->color2 != one && hybrid->color2 != two
                && hybrid->color1 && hybrid->color2)
                return false;
        return true;
    }

    //About 30 is an ordinary card, 50 a very good one, 10 one that nobody wants
    int cardValue(MTGCard * card)
    {
        static map<int, int> known;
        map<int, int>::iterator was = known.find(card->getMTGId());
        if (was != known.end())
            return was->second;

        CardPrimitive * data = card->data;
        const string text = rulesOf(card);
        const int cost = costOf(card);
        const int kills = killing(text);
        int value = 0;
        if (data->isLand())
            value = data->hasType("basic") ? -20 : 8;
        else if (isCreature(card))
        {
            const int power = highest(0, lowest(9, data->getPower())), toughness = highest(0, lowest(9, data->getToughness()));
            //what it is, against what its cost should buy; large ones win games, those that cost too much stay in the hand
            int body = 4 * power + 3 * toughness - 7 * cost + 2 * lowest(cost, 6) + (power ? 0 : -8);
            if (cost > 6) body -= 5 * (cost - 6);
            int air = 0;
            if (data->basicAbilities[Constants::FLYING]) air += 5 + 2 * power;
            if (data->basicAbilities[Constants::UNBLOCKABLE] || data->basicAbilities[Constants::SHADOW]) air += 4 + 2 * power;
            if (data->basicAbilities[Constants::FEAR] || data->basicAbilities[Constants::INTIMIDATE]) air += 2 + 2 * power;
            if (data->basicAbilities[Constants::TRAMPLE]) air += power / 2;
            if (data->basicAbilities[Constants::FIRSTSTRIKE]) air += 4;
            if (data->basicAbilities[Constants::DOUBLESTRIKE]) air += 4 + 2 * power;
            if (data->basicAbilities[Constants::DEATHTOUCH]) air += 6;
            if (data->basicAbilities[Constants::LIFELINK]) air += 2 + power;
            if (data->basicAbilities[Constants::HASTE]) air += 2;
            if (data->basicAbilities[Constants::VIGILANCE]) air += 2;
            if (data->basicAbilities[Constants::REACH]) air += 2;
            if (data->basicAbilities[Constants::DEFENSER]) air -= 9;
            if (data->basicAbilities[Constants::CANTATTACK]) air -= 9;
            if (data->basicAbilities[Constants::CANTBLOCK]) air -= 3;
            value = 28 + body + air + kills * 13 / 10;
            if (has(text, "draw:")) value += 5;
            if (has(text, "token(")) value += 6;
            if (has(text, "lord(")) value += 4;
        }
        else
        {
            const bool aura = has(text, "target(") && data->hasSubtype("aura");
            if (kills)
                value = 14 + kills * 34 / 10 - highest(0, cost - 3) * 2;
            else if (data->hasType("planeswalker"))
                value = 44;
            else if (has(text, "token("))
                value = 30 - highest(0, cost - 4) * 2;
            else if (has(text, "draw:"))
                value = 16 + 5 * lowest(4, amount(text, "draw:")) - 2 * highest(0, cost - 2);
            else if (data->hasSubtype("equipment"))
                value = 22;
            else if (aura)
                value = 14;
            else if (has(text, "fizzle"))
                value = 13;
            else if (hitsCreatures(text))
                value = 16;
            else
                value = 11;
        }
        const char rare = card->getRarity();
        value += rare == Constants::RARITY_R || rare == Constants::RARITY_M ? 3 : rare == Constants::RARITY_U ? 1 : 0;

        //learned from upstream's simulated drafts; its ids name the same cards here (checked 2026-12-31)
        int low = 0, high = kLearnedCount;
        while (low < high)
        {
            const int middle = (low + high) / 2;
            if (kLearned[middle].id < card->getMTGId()) low = middle + 1;
            else high = middle;
        }
        if (low < kLearnedCount && kLearned[low].id == card->getMTGId())
            value += kLearned[low].value * 2;
        known[card->getMTGId()] = value;
        return value;
    }

    //The two colours of these cards, counted by how good the cards are, not how many there are. 0: none
    void pullOf(MTGDeck * pool, int pull[6], int& one, int& two, int * nbCards = NULL, int * nbCreatures = NULL)
    {
        for (int i = 0; i < 6; ++i)
            pull[i] = 0;
        if (nbCards) *nbCards = 0;
        if (nbCreatures) *nbCreatures = 0;
        one = two = 0;
        if (!pool)
            return;
        for (map<int, int>::iterator it = pool->cards.begin(); it != pool->cards.end(); ++it)
        {
            MTGCard * card = it->second > 0 ? pool->getCardById(it->first) : NULL;
            if (!card || !card->data || card->data->isLand())
                continue;
            if (nbCards) *nbCards += it->second;
            if (nbCreatures && isCreature(card)) *nbCreatures += it->second;
            const int worth = highest(1, cardValue(card) - 20) * it->second;
            for (int color = Constants::MTG_COLOR_GREEN; color <= Constants::MTG_COLOR_WHITE; ++color)
                if (card->data->hasColor(color))
                    pull[color] += worth;
        }
        one = two = 0;
        for (int color = Constants::MTG_COLOR_GREEN; color <= Constants::MTG_COLOR_WHITE; ++color)
        {
            if (!one || pull[color] > pull[one]) { two = one; one = color; }
            else if (!two || pull[color] > pull[two]) two = color;
        }
    }
}

//How much this seat wants this card now (upstream DraftBrain::pick)
float BotDraftPicker::scoreCard(MTGCard* card, const DraftSeat& seat)
{
    if (!card || !card->data)
        return -1000000.f;
    int pull[6], one, two, nbCards, nbCreatures;
    pullOf(seat.getPool(), pull, one, two, &nbCards, &nbCreatures);
    const int picks = seat.getTotalPicks();

    int value = 10 * cardValue(card) + taste(seat.getSeatId(), card->getMTGId()) % (20 * kTaste + 1) - 10 * kTaste;
    int colors = 0, weakest = 1000000;
    for (int color = Constants::MTG_COLOR_GREEN; color <= Constants::MTG_COLOR_WHITE; ++color)
        if (card->data->hasColor(color))
        {
            ++colors;
            weakest = lowest(weakest, pull[color]);
        }
    if (colors && picks)
    {
        if (picks >= kSettledAt)
        {
            if (!fits(card, one, two))
                value -= 300;
        }
        else //a card of a colour the seat has already is worth more, the more so the later it is
            value += 100 * lowest(picks, 8) * weakest / (6 * highest(1, pull[one]));
    }
    if (colors > 1 && picks < kSettledAt)
        value -= 40 * (colors - 1); //it closes doors
    //late in the draft a deck needs creatures more than it needs another trick
    if (picks > 15 && isCreature(card) && nbCreatures * 23 < kCreatures * nbCards)
        value += 60;
    return (float) value;
}

MTGCard* BotDraftPicker::pick(DraftSeat& seat, MTGDeck& pack)
{
    MTGCard* best = NULL;
    float bestScore = -1e9f;

    for (map<int, int>::iterator it = pack.cards.begin(); it != pack.cards.end(); ++it)
    {
        if (it->second <= 0)
            continue;
        MTGCard* card = pack.getCardById(it->first);
        if (!card)
            continue;
        float s = scoreCard(card, seat);
        if (s > bestScore)
        {
            bestScore = s;
            best = card;
        }
    }
    return best;
}

DraftSession::DraftSession(int numSeats, MTGAllCards* database, int numRounds, int cardsPerPack) :
    mNumRounds(numRounds), mCardsPerPack(cardsPerPack), mCurrentRound(-1), mPickInRound(0), mDirection(1)
{
    mRoundPacks.resize(numRounds, (MTGPack*) NULL);
    mSeats.resize(numSeats, NULL);
    mPickers.resize(numSeats, (DraftPicker*) NULL);
    mCurrentPacks.resize(numSeats, (MTGDeck*) NULL);
    mPickedThisStep.resize(numSeats, false);
    for (int i = 0; i < numSeats; i++)
        mSeats[i] = NEW DraftSeat(i, true, database);
}

DraftSession::~DraftSession()
{
    for (size_t i = 0; i < mCurrentPacks.size(); i++)
        SAFE_DELETE(mCurrentPacks[i]);
    for (size_t i = 0; i < mSeats.size(); i++)
        SAFE_DELETE(mSeats[i]);
}

void DraftSession::setPackTemplate(MTGPack* pack)
{
    for (size_t i = 0; i < mRoundPacks.size(); i++)
        mRoundPacks[i] = pack;
}

void DraftSession::setPackTemplateForRound(int round, MTGPack* pack)
{
    if (round >= 0 && round < (int) mRoundPacks.size())
        mRoundPacks[round] = pack;
}

void DraftSession::setPicker(int seatId, DraftPicker* picker)
{
    if (seatId >= 0 && seatId < (int) mPickers.size())
        mPickers[seatId] = picker;
}

DraftSeat* DraftSession::getSeat(int seatId) const
{
    if (seatId >= 0 && seatId < (int) mSeats.size())
        return mSeats[seatId];
    return NULL;
}

bool DraftSession::beginRound(int round)
{
    if (mSeats.empty() || round < 0 || round >= mNumRounds)
        return false;
    MTGPack* roundPack = mRoundPacks[round];
    if (!roundPack)
        return false;

    for (size_t i = 0; i < mCurrentPacks.size(); i++)
        SAFE_DELETE(mCurrentPacks[i]);

    int n = (int) mSeats.size();
    for (int i = 0; i < n; i++)
    {
        mCurrentPacks[i] = NEW MTGDeck(mSeats[i]->getPool()->database);
        roundPack->assemblePack(mCurrentPacks[i]);
    }

    mCurrentRound = round;
    mPickInRound = 0;
    mDirection = (round % 2 == 0) ? 1 : -1;
    std::fill(mPickedThisStep.begin(), mPickedThisStep.end(), false);
    return true;
}

MTGDeck* DraftSession::getPackForSeat(int seatId) const
{
    if (seatId < 0 || seatId >= (int) mCurrentPacks.size())
        return NULL;
    return mCurrentPacks[seatId];
}

bool DraftSession::submitPick(int seatId, MTGCard* card)
{
    if (seatId < 0 || seatId >= (int) mSeats.size() || !card)
        return false;
    if (mPickedThisStep[seatId])
        return false;
    MTGDeck* pack = mCurrentPacks[seatId];
    if (!pack || pack->totalCards() <= 0)
        return false;

    pack->remove(card);
    mSeats[seatId]->recordPick(card);
    mPickedThisStep[seatId] = true;
    return true;
}

bool DraftSession::hasPickedThisStep(int seatId) const
{
    if (seatId < 0 || seatId >= (int) mPickedThisStep.size())
        return false;
    return mPickedThisStep[seatId];
}

void DraftSession::resolveBotPicksForStep()
{
    for (size_t i = 0; i < mSeats.size(); i++)
    {
        if (mPickedThisStep[i] || !mSeats[i]->isBot())
            continue;
        MTGDeck* pack = mCurrentPacks[i];
        if (!pack || pack->totalCards() <= 0)
        {
            mPickedThisStep[i] = true; // nothing to pick; don't block the step on an empty pack
            continue;
        }
        DraftPicker* picker = mPickers[i] ? mPickers[i] : (DraftPicker*) &mDefaultBotPicker;
        MTGCard* chosen = picker->pick(*mSeats[i], *pack);
        if (chosen)
        {
            pack->remove(chosen);
            mSeats[i]->recordPick(chosen);
        }
        mPickedThisStep[i] = true;
    }
}

bool DraftSession::allSeatsPickedThisStep() const
{
    for (size_t i = 0; i < mPickedThisStep.size(); i++)
        if (!mPickedThisStep[i])
            return false;
    return true;
}

void DraftSession::endRound()
{
    for (size_t i = 0; i < mCurrentPacks.size(); i++)
        SAFE_DELETE(mCurrentPacks[i]);
}

bool DraftSession::advanceStep()
{
    if (mCurrentRound < 0 || !allSeatsPickedThisStep())
        return false;

    int n = (int) mSeats.size();
    if (mDirection > 0)
        std::rotate(mCurrentPacks.begin(), mCurrentPacks.begin() + (n - 1), mCurrentPacks.end());
    else
        std::rotate(mCurrentPacks.begin(), mCurrentPacks.begin() + 1, mCurrentPacks.end());

    mPickInRound++;
    std::fill(mPickedThisStep.begin(), mPickedThisStep.end(), false);

    if (mPickInRound >= mCardsPerPack)
        endRound();

    return true;
}

bool DraftSession::isRoundComplete() const
{
    return mCurrentRound >= 0 && mPickInRound >= mCardsPerPack;
}

bool DraftSession::isDraftComplete() const
{
    return isRoundComplete() && mCurrentRound == mNumRounds - 1;
}

bool DraftSession::runFullDraft()
{
    if (mSeats.empty())
        return false;

    for (int round = 0; round < mNumRounds; round++)
    {
        if (!beginRound(round))
            return false;

        do
        {
            resolveBotPicksForStep();
            if (!allSeatsPickedThisStep())
                return false; // a non-bot seat never got a pick submitted
            advanceStep();
        } while (!isRoundComplete());
    }

    return true;
}

MTGCard* DraftDeckBuilder::getBasicLand(MTGAllCards* database, int mtgColor)
{
    switch (mtgColor)
    {
        case Constants::MTG_COLOR_GREEN:
            return database->getCardByName("Forest");
        case Constants::MTG_COLOR_BLUE:
            return database->getCardByName("Island");
        case Constants::MTG_COLOR_RED:
            return database->getCardByName("Mountain");
        case Constants::MTG_COLOR_BLACK:
            return database->getCardByName("Swamp");
        case Constants::MTG_COLOR_WHITE:
            return database->getCardByName("Plains");
        default:
            return NULL;
    }
}

//The best deck of two colours from the pool (upstream DraftBrain::build): each pair of colours is tried, the cards
//are taken best first with a mana curve and enough creatures in mind, and the lands follow the deck: one less for a
//very cheap one, one more for a very expensive one, shared out by the colour symbols of the cards
MTGDeck* DraftDeckBuilder::buildDeck(DraftSeat* seat, MTGAllCards* database, int deckSize, int numLands)
{
    MTGDeck* result = NEW MTGDeck(database);
    if (!seat || !seat->getPool())
        return result;
    MTGDeck* pool = seat->getPool();

    vector<MTGCard*> best;
    int bestLands[6] = { 0, 0, 0, 0, 0, 0 };
    int most = -1000000;
    const int spells = deckSize - numLands;
    for (int one = Constants::MTG_COLOR_GREEN; one <= Constants::MTG_COLOR_WHITE; ++one)
        for (int two = one + 1; two <= Constants::MTG_COLOR_WHITE; ++two)
        {
            vector<MTGCard*> left;
            for (map<int, int>::iterator it = pool->cards.begin(); it != pool->cards.end(); ++it)
            {
                MTGCard* card = it->second > 0 ? pool->getCardById(it->first) : NULL;
                if (card && card->data && !card->data->isLand() && fits(card, one, two))
                    for (int copy = 0; copy < it->second; ++copy)
                        left.push_back(card);
            }
            vector<MTGCard*> deck;
            int worth = 0, nbCreatures = 0, total = 0, symbols[6] = { 0, 0, 0, 0, 0, 0 };
            int costs[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
            while ((int) deck.size() < spells && left.size())
            {
                size_t next = 0;
                int top = -1000000;
                for (size_t i = 0; i < left.size(); ++i)
                {
                    const int cost = lowest(7, costOf(left[i]));
                    int value = cardValue(left[i]) - 4 * highest(0, costs[cost] + 1 - kCurve[cost]);
                    if (isCreature(left[i]))
                        value += nbCreatures < kCreatures ? 6 : -4;
                    if (value > top)
                    {
                        top = value;
                        next = i;
                    }
                }
                MTGCard* card = left[next];
                left.erase(left.begin() + next);
                deck.push_back(card);
                worth += top;
                total += costOf(card);
                ++costs[lowest(7, costOf(card))];
                if (isCreature(card)) ++nbCreatures;
                ManaCost* cost = card->data->getManaCost();
                symbols[one] += 2 * cost->getCost(one);
                symbols[two] += 2 * cost->getCost(two);
                for (unsigned int i = 0; ManaCostHybrid* hybrid = cost->getHybridCost(i); ++i)
                {
                    if (hybrid->color1 == one || hybrid->color2 == one) ++symbols[one];
                    if (hybrid->color1 == two || hybrid->color2 == two) ++symbols[two];
                }
            }
            worth -= 40 * (spells - (int) deck.size());
            if (worth <= most)
                continue;
            most = worth;

            int count = deckSize - (int) deck.size();
            const int nb = highest(1, (int) deck.size());
            if (count == numLands && total * 10 < nb * 24 && left.size())
            {
                size_t next = 0;
                for (size_t i = 1; i < left.size(); ++i)
                    if (cardValue(left[i]) > cardValue(left[next])) next = i;
                deck.push_back(left[next]);
                --count;
            }
            else if (count == numLands && total * 10 > nb * 37 && deck.size())
            {
                deck.pop_back(); //the last one taken is the weakest
                ++count;
            }
            const int all = symbols[one] + symbols[two];
            int first = all ? (count * symbols[one] + all / 2) / all : (count + 1) / 2;
            const int least = lowest(6, count / 2);
            if (symbols[one] && first < least) first = least;
            if (symbols[two] && count - first < least) first = count - least;
            for (int i = 0; i < 6; ++i)
                bestLands[i] = 0;
            bestLands[one] = first;
            bestLands[two] = count - first;
            best = deck;
        }

    for (size_t i = 0; i < best.size(); ++i)
        result->add(best[i]);
    for (int color = Constants::MTG_COLOR_GREEN; color <= Constants::MTG_COLOR_WHITE; ++color)
    {
        MTGCard* basic = bestLands[color] ? getBasicLand(database, color) : NULL;
        for (int i = 0; basic && i < bestLands[color]; ++i)
            result->add(basic);
    }
    return result;
}

#ifdef TESTSUITE
//A built deck has 40 cards, 16 to 18 basic lands of at most two colours, and every spell can be cast with them
static bool draftDeckIsSound(MTGDeck* deck, int deckSize)
{
    int lands = 0, landColors[6] = { 0, 0, 0, 0, 0, 0 };
    for (map<int, int>::iterator it = deck->cards.begin(); it != deck->cards.end(); ++it)
    {
        MTGCard* card = deck->getCardById(it->first);
        if (card && card->data && card->data->isLand())
        {
            lands += it->second;
            for (int c = Constants::MTG_COLOR_GREEN; c <= Constants::MTG_COLOR_WHITE; ++c)
                if (card == DraftDeckBuilder::getBasicLand(MTGCollection(), c))
                    landColors[c] += it->second;
        }
    }
    int one = 0, two = 0, colors = 0;
    for (int c = Constants::MTG_COLOR_GREEN; c <= Constants::MTG_COLOR_WHITE; ++c)
        if (landColors[c])
        {
            ++colors;
            if (!one) one = c; else two = c;
        }
    if (deckSize != 40 || lands < 16 || lands > 18 || colors < 1 || colors > 2)
    {
        DebugTrace("[DraftSmokeTest] FAILED: deck of " << deckSize << " cards with " << lands << " lands in " << colors << " colours");
        return false;
    }
    for (map<int, int>::iterator it = deck->cards.begin(); it != deck->cards.end(); ++it)
    {
        MTGCard* card = deck->getCardById(it->first);
        if (card && card->data && !card->data->isLand() && !fits(card, one, two))
        {
            DebugTrace("[DraftSmokeTest] FAILED: " << card->data->getName() << " cannot be cast with the deck's lands");
            return false;
        }
    }
    return true;
}

//A bot that has picked nothing yet takes the removal spell over a rare wall (upstream #1211 scoring; the old
//rarity-first scoring took the wall)
bool runDraftScoringTest()
{
    MTGCard* blade = MTGCollection()->getCardByName("Doom Blade");
    MTGCard* wall = MTGCollection()->getCardByName("Wall of Reverence");
    if (!blade || !wall)
    {
        DebugTrace("[DraftScoringTest] FAILED: a test card is missing");
        return false;
    }
    DraftSeat seat(1, true, MTGCollection());
    const float bladeScore = BotDraftPicker::scoreCard(blade, seat), wallScore = BotDraftPicker::scoreCard(wall, seat);
    if (bladeScore <= wallScore)
    {
        DebugTrace("[DraftScoringTest] FAILED: Doom Blade " << bladeScore << " <= Wall of Reverence " << wallScore);
        return false;
    }

    //A pool of every colour (45 Magic 2010 spells, spread over the set) becomes a sound deck of two colours
    DraftSeat mixed(2, true, MTGCollection());
    vector<MTGCard*> spells;
    //the console harness names sets by their folder ("sets/M10/"), the game by their code
    const int m10 = setlist["M10"] >= 0 ? setlist["M10"] : setlist["sets/M10/"];
    for (map<int, MTGCard*>::iterator it = MTGCollection()->collection.begin(); it != MTGCollection()->collection.end(); ++it)
        if (it->second && it->second->data && it->second->setId == m10 && !it->second->data->isLand()
            && it->second->getRarity() != Constants::RARITY_T)
            spells.push_back(it->second);
    if (spells.size() < 90)
    {
        DebugTrace("[DraftScoringTest] FAILED: only " << spells.size() << " Magic 2010 spells");
        return false;
    }
    for (size_t i = 0; i < 45; ++i)
        mixed.recordPick(spells[i * spells.size() / 45]);
    MTGDeck* deck = DraftDeckBuilder::buildDeck(&mixed, MTGCollection());
    const bool sound = deck && draftDeckIsSound(deck, deck->totalCards());
    SAFE_DELETE(deck);
    return sound;
}

bool runDraftEngineSmokeTest()
{
    MTGPack pack;
    pack.load("packs/draft_booster.txt"); // MTGPack::load resolves it through JFileSystem
    if (!pack.isValid())
    {
        DebugTrace("[DraftSmokeTest] FAILED: draft_booster.txt did not load");
        return false;
    }

    const int kNumSeats = 8;
    const int kNumRounds = 3;
    const int kCardsPerPack = 14; // 1 rare/mythic + 3 uncommon + 10 common; basics are added at deck-build time, not drafted

    DraftSession session(kNumSeats, MTGCollection(), kNumRounds, kCardsPerPack);
    session.setPackTemplate(&pack);

    if (!session.runFullDraft())
    {
        DebugTrace("[DraftSmokeTest] FAILED: runFullDraft() returned false");
        return false;
    }

    bool ok = true;
    int expectedPicks = kNumRounds * kCardsPerPack;
    for (int i = 0; i < kNumSeats; i++)
    {
        DraftSeat* seat = session.getSeat(i);
        if (!seat || seat->getTotalPicks() != expectedPicks)
        {
            DebugTrace("[DraftSmokeTest] FAILED: seat " << i << " ended with " << (seat ? seat->getTotalPicks() : -1)
                    << " picks, expected " << expectedPicks);
            ok = false;
            continue;
        }
        if (seat->getPool()->totalCards() != expectedPicks)
        {
            DebugTrace("[DraftSmokeTest] FAILED: seat " << i << " pool has " << seat->getPool()->totalCards()
                    << " cards, expected " << expectedPicks);
            ok = false;
            continue;
        }
        int first, second;
        seat->getTopColors(first, second);
        DebugTrace(
                "[DraftSmokeTest] seat " << i << ": " << seat->getTotalPicks() << " picks, top colors " << first
                        << "(" << seat->getColorPickCount(first) << ") / " << second << "("
                        << seat->getColorPickCount(second) << ")");

        MTGDeck* deck = DraftDeckBuilder::buildDeck(seat, MTGCollection());
        int deckSize = deck ? deck->totalCards() : -1;
        if (!deck || deckSize < 30 || deckSize > 40)
        {
            DebugTrace("[DraftSmokeTest] FAILED: seat " << i << " built deck has " << deckSize << " cards, expected 30-40");
            ok = false;
        }
        else if (!draftDeckIsSound(deck, deckSize))
            ok = false;
        else
        {
            DebugTrace("[DraftSmokeTest] seat " << i << " built deck: " << deckSize << " cards");
        }
        SAFE_DELETE(deck);
    }

    // Materializing a built deck to disk (GameStateDraft::materializeDecks())
    // is UI-flow code that can't run headlessly, but the save()/reload it
    // relies on can be verified directly: does a deck DraftDeckBuilder built
    // survive a real save-to-file and reload with the same card counts?
    {
        JFileSystem::GetInstance()->MakeDir("ai/draft/");
        DraftSeat* seat0 = session.getSeat(0);
        MTGDeck* built = seat0 ? DraftDeckBuilder::buildDeck(seat0, MTGCollection()) : NULL;
        if (!built)
        {
            DebugTrace("[DraftSmokeTest] FAILED: could not build seat 0's deck for the save/reload check");
            ok = false;
        }
        else
        {
            const string path = "ai/draft/smoketest_deck.txt"; //not deck0.txt: that is a real draft deck
            built->save(path, false, "Draft Smoke Test Deck", "");
            MTGDeck reloaded(path, MTGCollection());
            if (reloaded.totalCards() != built->totalCards())
            {
                DebugTrace(
                        "[DraftSmokeTest] FAILED: reloaded deck has " << reloaded.totalCards() << " cards, expected "
                                << built->totalCards());
                ok = false;
            }
            else
            {
                DebugTrace("[DraftSmokeTest] save/reload round-trip OK: " << reloaded.totalCards() << " cards");
            }
            JFileSystem::GetInstance()->Remove(path);
            SAFE_DELETE(built);
        }
    }

    // Verify the in-memory option-set mechanism GameStateDraft::
    // materializeDecks() relies on to force simple mana / visible closed hand
    // in the draft profile. read() the same label strings and confirm the
    // resulting enum value round-trips -- if this fails the deployed draft
    // profile would silently keep GameOptions defaults (fancy mana, invisible
    // hand), which is exactly the bug this guards against.
    {
        int savedMana = options[Options::MANADISPLAY].number;
        int savedHand = options[Options::CLOSEDHAND].number;

        options[Options::MANADISPLAY].read("Simple");
        options[Options::CLOSEDHAND].read("visible");

        if (options[Options::MANADISPLAY].number != OptionManaDisplay::STATIC)
        {
            DebugTrace("[DraftSmokeTest] FAILED: MANADISPLAY read(\"Simple\") gave "
                    << options[Options::MANADISPLAY].number << ", expected " << OptionManaDisplay::STATIC);
            ok = false;
        }
        if (options[Options::CLOSEDHAND].number != OptionClosedHand::VISIBLE)
        {
            DebugTrace("[DraftSmokeTest] FAILED: CLOSEDHAND read(\"visible\") gave "
                    << options[Options::CLOSEDHAND].number << ", expected " << OptionClosedHand::VISIBLE);
            ok = false;
        }

        // restore so the test doesn't mutate the harness profile's live options
        options[Options::MANADISPLAY].number = savedMana;
        options[Options::CLOSEDHAND].number = savedHand;

        if (ok)
            DebugTrace("[DraftSmokeTest] option read() mechanism OK (Simple->" << OptionManaDisplay::STATIC
                    << ", visible->" << OptionClosedHand::VISIBLE << ")");
    }

    if (ok)
        DebugTrace("[DraftSmokeTest] PASSED: " << kNumSeats << " seats each drafted " << expectedPicks
                << " cards across " << kNumRounds << " rounds");

    return ok;
}
#endif
