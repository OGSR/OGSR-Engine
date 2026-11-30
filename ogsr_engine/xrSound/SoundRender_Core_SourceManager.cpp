#include "stdafx.h"

#include "SoundRender_Core.h"
#include "SoundRender_Source.h"

CSoundRender_Source* CSoundRender_Core::i_create_source(LPCSTR name)
{
    // Search
    string256 id;
    xr_strcpy(id, name);
    _strlwr(id);
    if (strext(id))
        *strext(id) = 0;
    if (const auto it = s_sources_index.find(std::string_view{id}); it != s_sources_index.end())
        return it->second;

    // Load a _new one
    CSoundRender_Source* S = xr_new<CSoundRender_Source>();
    S->load(id);
    s_sources.push_back(S);
    s_sources_index.emplace(shared_str{id}, S);
    return S;
}

void CSoundRender_Core::i_destroy_source(CSoundRender_Source* S)
{
    // No actual destroy at all
}
