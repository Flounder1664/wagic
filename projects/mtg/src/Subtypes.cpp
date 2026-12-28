#include "PrecompiledHeader.h"

#include "Subtypes.h"

Subtypes::Subtypes()
{
    //Add the more common types, so that they can be accessed through ints
    //these should be added in the same order as the enum defined in subtypes.h!!!
    find("Creature");
    find("Enchantment");
    find("Sorcery");
    find("Instant");
    find("Land");
    find("Artifact");
    find("Legendary");
    find("Snow");
    find("Basic");
    find("World");
    find("Equipment");
    find("Aura");
    find("Planeswalker");
    find("Kindred");
    find("Plane");
    find("Scheme");
    find("Vanguard");
    find("Dungeon");
    find("Emblem");
    find("Conspiracy");
    find("Background");
    find("Battle");
}

int Subtypes::find(string value, bool forceAdd)
{
    if (!value.size())
        return 0;

    for (size_t i = 0; i < value.size(); i++) //Poor man's camelcase. We assume strings we get are either Camelcased or lowercase
        if ((!i || value[i - 1] == '-') && value[i] >= 97 && value[i] <= 122) value[i] -= 32; //also Assembly-Worker
    map<string, int>::iterator it = values.find(value);
    if (it != values.end()) return it->second;
    if (!forceAdd) return 0;
    int id = (int) (valuesById.size() + 1);
    values[value] = id;
    valuesById.push_back(value);
    return id;
}

bool Subtypes::isNamed(int id, const string& name) const
{
    if (id <= 0 || (size_t) id > valuesById.size() || name.empty())
        return false;
    const string& type = valuesById[id - 1];
    if (type.size() != name.size())
        return false;
    for (size_t i = 0; i < name.size(); i++) //the same capitals as find gives: the first letter and each one after a '-' (Ant-Man)
    {
        char c = name[i];
        if ((!i || name[i - 1] == '-') && c >= 97 && c <= 122)
            c = (char) (c - 32);
        if (type[i] != c)
            return false;
    }
    return true;
}

// Adds a subtype to the list, and files it under a parent type.
//A subtype's parent is the type most cards file it under; a tie keeps the earlier one. It used to
//be whichever card filed it LAST, so the parent depended on load order and on every card made
//later in the session: at load Angel ended up an Instant type (Sarah's Wings, a Tribal Instant),
//Horse, Samurai, Unicorn and Fish non-creature types too, so "loses all creature types" (Noggle the
//Mind) left them on the creature. Counting keeps Forest a land type although Dryad Arbor is a creature.
int Subtypes::add(string value, unsigned int parentType)
{
    unsigned int subtype = find(value);
    if (parentType && isSubType(subtype) && parentType < 64)
    {
        if ((unsigned int)(subtypesToType.size()) < subtype + 1)
        {
            subtypesToType.resize(1 + subtype * 2, 0); //multiplying by 2 to avoid resizing at every insertion
            parentVotes.resize(subtypesToType.size());
        }
        vector<int>& votes = parentVotes[subtype];
        if (votes.size() < parentType + 1)
            votes.resize(parentType + 1, 0);
        votes[parentType]++;
        unsigned int current = subtypesToType[subtype];
        int currentVotes = (current && current < votes.size()) ? votes[current] : 0;
        if (!current || votes[parentType] > currentVotes)
            subtypesToType[subtype] = parentType;
    }
    if (isSubType(subtype) && (parentType == TYPE_CREATURE))
    {
        if (value != "forest" && value != "Forest")
            //http://gatherer.wizards.com/Pages/Card/Details.aspx?multiverseid=136196
            //one creature with a land subtype exist, but the card has special ruling.
        {
            // Once is enough (the list was kept with a copy for every card, and sorted afterwards)
            const bool usualSpelling = subtype && value == valuesById[subtype - 1];
            if (inCreatureList.size() < subtype + 1)
                inCreatureList.resize(subtype * 2 + 1, 0);
            if (!usualSpelling || !inCreatureList[subtype])
                subtypesCreature.push_back(value);
            if (usualSpelling)
                inCreatureList[subtype] = 1;
        }
    }
    return subtype;
}

string Subtypes::find(unsigned int id)
{
    if (valuesById.size() < id || !id) return "";
    return valuesById[id - 1];
}

bool  Subtypes::isSubtypeOfType(unsigned int subtype, unsigned int type)
{
    if((size_t)subtype >= subtypesToType.size())
        return false;

    return (subtypesToType[subtype] == type);
}

bool Subtypes::isSuperType(unsigned int type)
{
    return (type == TYPE_BASIC || type == TYPE_WORLD || type == TYPE_SNOW || type == TYPE_LEGENDARY);
}

bool Subtypes::isType(unsigned int type)
{
    return (
        type == TYPE_CREATURE ||
        type == TYPE_ENCHANTMENT ||
        type == TYPE_SORCERY  ||
        type == TYPE_INSTANT ||
        type == TYPE_LAND  ||
        type == TYPE_ARTIFACT ||
        type == TYPE_PLANESWALKER  ||
        type == TYPE_KINDRED ||
        type == TYPE_PLANE ||
        type == TYPE_SCHEME ||
        type == TYPE_VANGUARD ||
        type == TYPE_DUNGEON ||
        type == TYPE_EMBLEM ||
        type == TYPE_CONSPIRACY ||
        type == TYPE_BACKGROUND ||
        type == TYPE_BATTLE
    );
}

bool Subtypes::isSubType(unsigned int type)
{
    return (!isSuperType(type) && !isType(type));
}

const vector<string>& Subtypes::getValuesById()
{
    return valuesById;
}

void Subtypes::sortSubTypes()
{
    sort(subtypesCreature.begin(),subtypesCreature.end());
    subtypesCreature.erase(unique(subtypesCreature.begin(),subtypesCreature.end()),subtypesCreature.end());
    return;
}

const vector<string>& Subtypes::getCreatureValuesById()
{
    sortSubTypes();
    return subtypesCreature;
}

