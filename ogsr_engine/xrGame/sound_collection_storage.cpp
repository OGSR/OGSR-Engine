////////////////////////////////////////////////////////////////////////////
//	Module 		: sound_collection_storage.cpp
//	Created 	: 13.10.2005
//  Modified 	: 13.10.2005
//	Author		: Dmitriy Iassenev
//	Description : sound collection storage
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "sound_collection_storage.h"
#include "object_broker.h"

CSoundCollectionStorage* g_sound_collection_storage = 0;

class collection_predicate
{
private:
    typedef CSoundCollectionStorage::CSoundCollectionParams CSoundCollectionParams;
    typedef CSoundCollectionStorage::SOUND_COLLECTION_PAIR SOUND_COLLECTION_PAIR;

private:
    const CSoundCollectionParams* m_params;

public:
    IC collection_predicate(const CSoundCollectionParams& params) { m_params = &params; }

    IC bool operator()(const SOUND_COLLECTION_PAIR& pair) const { return (*m_params == pair.first); }
};

CSoundCollectionStorage::~CSoundCollectionStorage() { delete_data(m_objects); }

const CSoundCollectionStorage::SOUND_COLLECTION_PAIR& CSoundCollectionStorage::object(const CSoundCollectionParams& params)
{
    const CSoundCollectionParams& key = params;
    const auto I = m_index.find(key);
    if (I != m_index.end())
        return m_objects[I->second];

    m_objects.push_back(std::make_pair(key, xr_new<CSoundCollection>(params)));
    m_index.emplace(key, u32(m_objects.size() - 1));
    return (m_objects.back());
}
