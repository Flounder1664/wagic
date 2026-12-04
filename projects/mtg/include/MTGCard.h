#ifndef _MTGCARD_H_
#define _MTGCARD_H_


#define MTG_IMAGE_WIDTH 200
#define MTG_IMAGE_HEIGHT 285

#define MTG_MINIIMAGE_WIDTH 45
#define MTG_MINIIMAGE_HEIGHT 64

#include <string>
#include <vector>
#include <map>

#include "ObjectAnalytics.h"

class CardPrimitive;

using namespace std;

class MTGCard
#ifdef TRACK_OBJECT_USAGE
    : public InstanceCounter<MTGCard>
#endif
{
protected:
    friend class MTGSetInfo;
    int mtgid;
    char rarity;
    int init();

public:
    int setId;
    CardPrimitive * data;
    //The other face of THIS printing of a double-faced card (wagic#46), from backid= on a
    //front's _cards.dat entry and frontid= on a back's. 0 = not linked: a transform then finds
    //the other face by name within the set, which picks the set's first printing.
    int backId;
    int frontId;

    MTGCard();
    MTGCard(int set_id);
    MTGCard(MTGCard * source);
    virtual ~MTGCard();

    void setMTGId(int id);
    void setRarity(char _rarity);
    //void setImageName( char * value);
    void setPrimitive(CardPrimitive * cp);

    int getMTGId() const;
    int getId() const;
    char getRarity() const;
    const string getImageName();
};

#endif
