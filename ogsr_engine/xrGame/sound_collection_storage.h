////////////////////////////////////////////////////////////////////////////
//	Module 		: sound_collection_storage.h
//	Created 	: 13.10.2005
//  Modified 	: 13.10.2005
//	Author		: Dmitriy Iassenev
//	Description : sound collection storage
////////////////////////////////////////////////////////////////////////////

#pragma once

#include "sound_player.h"

class CSoundCollectionStorage
{
public:
    typedef CSoundPlayer::CSoundCollectionParams CSoundCollectionParams;
    typedef CSoundPlayer::CSoundCollection CSoundCollection;
    typedef std::pair<CSoundCollectionParams, CSoundCollection*> SOUND_COLLECTION_PAIR;
    typedef xr_vector<SOUND_COLLECTION_PAIR> OBJECTS;

private:
    OBJECTS m_objects;
    // 8=45:A 2 m_objects: @0=LH5 ?>8A: 1K; ;8=59=K< ?> 2A5< :>;;5:F8O< (BKAOG8 =0 :064K9 add_sound)
    xr_unordered_map<CSoundCollectionParams, u32, CSoundPlayer::CSoundCollectionParamsHash> m_index;

public:
    virtual ~CSoundCollectionStorage();
    const SOUND_COLLECTION_PAIR& object(const CSoundCollectionParams& params);
};

extern CSoundCollectionStorage* g_sound_collection_storage;

IC CSoundCollectionStorage& sound_collection_storage();

#include "sound_collection_storage_inline.h"